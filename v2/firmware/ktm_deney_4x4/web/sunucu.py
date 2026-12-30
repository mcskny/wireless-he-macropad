"""4x4 ölçüm sunucusu: python sunucu.py --sahte veya --port /dev/ttyACM0."""
import argparse
import collections
import datetime
import json
import math
import pathlib
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = pathlib.Path(__file__).resolve().parents[1]
PROJECT = ROOT.parents[1]
PARAM = PROJECT / 'hardware/ktm_deney_4x4/model/kaynak/birlesik_sonuc.json'  # PROJECT = v2 kökü


def lut_uret():
    # Alan.js silindirinin eksendeki analitik karşılığı; rho=0, a=1.4, L=3.37 mm.
    p = json.loads(PARAM.read_text())['param']
    lut = []
    for i in range(392):
        d = 3.91 * i / 391
        gap = p['c'] - p['e'] - d
        a, length = 1.4, 3.37
        field = p['Br']/2 * ((gap+length)/math.hypot(gap+length,a)-gap/math.hypot(gap,a))
        lut.append((field, d))
    return lut

LUT = lut_uret()
def derinlik(mt):
    b = abs(mt)
    if b < LUT[0][0] or b > LUT[-1][0]: return None
    for (b0,d0),(b1,d1) in zip(LUT,LUT[1:]):
        if b <= b1: return d0+(d1-d0)*(b-b0)/(b1-b0)
    return None

class State:
    def __init__(self, directory=None):
        self.lock=threading.RLock(); self.samples=[None]*16; self.history=[collections.deque(maxlen=1200) for _ in range(16)]
        self.events=[[] for _ in range(16)]; self.start=time.monotonic(); self.last_data=0; self.vcc=None
        self.directory=pathlib.Path(directory or ROOT/'olcumler'); self.directory.mkdir(parents=True,exist_ok=True)
        self.path=self.directory/(datetime.datetime.now().strftime('%Y%m%d_%H%M%S_%f')+'.jsonl')
        self.transport=None; self.fake=False
    def write(self, command):
        if self.transport: self.transport.write((command+'\n').encode())
    def ingest(self,line):
        p=line.strip().split(',')
        try:
            with self.lock:
                if p[0]=='A' and len(p)==50:
                    rows=[(int(p[2+i*3]),i,float(p[3+i*3]),int(p[4+i*3])) for i in range(16)]
                elif p[0]=='H' and len(p)==5: rows=[(int(p[1]),int(p[2]),float(p[3]),int(p[4]))]
                elif p[0]=='E' and len(p)==5:
                    t,ch,direction,mt=int(p[1]),int(p[2]),int(p[3]),float(p[4]); assert 0<=ch<16 and direction in (0,1)
                    event={'tip':'kenar','t':t,'ch':ch,'yon':direction,'mt':mt,'mm':derinlik(mt)}
                    self.events[ch].append(event); self.events[ch]=self.events[ch][-200:]; self.save(event); return
                elif p[0]=='V' and len(p)==3:
                    self.vcc={'t':int(p[1]),'ch1':int(p[2])}; return
                else: return
                for t,ch,mt,digital in rows:
                    if not 0<=ch<16 or digital not in (0,1) or not math.isfinite(mt): continue
                    item={'t':t,'ch':ch,'mt':mt,'ktm':digital}; self.samples[ch]=item; self.history[ch].append(item); self.save(dict(item,tip='ornek'))
                self.last_data=time.monotonic()
        except (ValueError,IndexError,AssertionError): return
    def save(self,obj):
        with self.path.open('a',encoding='utf8') as f: f.write(json.dumps(obj,ensure_ascii=False,allow_nan=False)+'\n')
    def snapshot(self):
        with self.lock:
            fresh=time.monotonic()-self.last_data < 2
            return {'samples':self.samples,'history':[list(x) for x in self.history], 'events':self.events,'vcc':self.vcc,'fresh':fresh,'file':self.path.name,'fake':self.fake}

def fake_loop(s):
    s.fake=True; prev=[None]*16; t0=time.monotonic(); seq=0
    while True:
        now=time.monotonic()-t0; t=int(now*1e6); row=['A',str(seq)]
        for ch in range(16):
            wave=(1+math.sin(now*3+ch*.4))/2; mt=15+55*wave; d=int(wave>.6)
            if prev[ch] is not None and prev[ch]!=d: s.ingest(f'E,{t},{ch},{d},{mt:.3f}')
            prev[ch]=d; row += [str(t+ch*100),f'{mt:.3f}',str(d)]
        s.ingest(','.join(row)); seq+=1; time.sleep(.02)

def serial_loop(s,port):
    import serial
    while True:
        try:
            with serial.Serial(port,115200,timeout=1) as ser:
                s.transport=ser
                while True:
                    line=ser.readline().decode('ascii','replace')
                    if line:s.ingest(line)
        except (OSError,serial.SerialException) as e:
            s.transport=None; print('Seri bağlantı:',e,flush=True);time.sleep(1)

def server(s,port):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self,*args): pass
        def do_GET(self):
            if self.path=='/': body=(ROOT/'web/index.html').read_bytes(); kind='text/html; charset=utf-8'
            elif self.path=='/state': body=json.dumps(s.snapshot(),ensure_ascii=False).encode();kind='application/json'
            else: self.send_error(404);return
            self.send_response(200); self.send_header('Content-Type',kind);self.send_header('Cache-Control','no-store');self.end_headers();self.wfile.write(body)
        def do_POST(self):
            try:
                d=json.loads(self.rfile.read(min(int(self.headers.get('Content-Length',0)),1024)))
                cmd=d['cmd']; parts=cmd.split(); valid=cmd in ('A','ZERO') or (len(parts)==2 and ((parts[0]=='H' and 0<=int(parts[1])<16) or (parts[0]=='N' and 1<=int(parts[1])<=16) or (parts[0] in ('ANA','DIG') and int(parts[1]) in (0,1))))
                if not valid: raise ValueError()
                if not s.transport and not s.fake: self.send_error(503,'Seri bağlantı yok');return
                s.write(cmd); self.send_response(204);self.end_headers()
            except (KeyError,ValueError,TypeError): self.send_error(400)
    ThreadingHTTPServer(('127.0.0.1',port),Handler).serve_forever()

def main():
    parser=argparse.ArgumentParser();parser.add_argument('--sahte',action='store_true');parser.add_argument('--port');parser.add_argument('--http',type=int,default=8781);a=parser.parse_args()
    if not a.sahte and not a.port: parser.error('--port veya --sahte gerekli')
    s=State(); threading.Thread(target=fake_loop if a.sahte else serial_loop,args=(s,) if a.sahte else (s,a.port),daemon=True).start()
    print(f'http://127.0.0.1:{a.http} · kayıt {s.path}',flush=True);server(s,a.http)
if __name__=='__main__': main()
