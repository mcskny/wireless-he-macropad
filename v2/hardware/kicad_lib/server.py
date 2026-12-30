#!/usr/bin/env python3
"""LCSC numarasından KiCad parçası ekleyen yerel arayüz.
Çalıştır:  python3 v2/hardware/kicad_lib/server.py   ->  http://127.0.0.1:8765
Sadece bu bilgisayardan erişilir (127.0.0.1)."""
import html, json, re, subprocess, sys
from datetime import date
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

DIR = Path(__file__).resolve().parent
TOOL = DIR / ".venv" / "bin" / "easyeda2kicad"
LIB = DIR / "macropad"
LOG = DIR / "parcalar.md"
PORT = 8765
ID_RE = re.compile(r"^C?\d{1,10}$", re.I)


def read_parts():
    rows = []
    if LOG.exists():
        for line in LOG.read_text(encoding="utf-8").splitlines():
            cells = [c.strip() for c in line.strip().strip("|").split("|")]
            if len(cells) == 3 and cells[0].upper().startswith("C") and cells[0] != "LCSC":
                rows.append(cells)
    return rows


def log_part(lcsc, fp):
    if not LOG.exists():
        LOG.write_text("# Eklenen parçalar\n\n| LCSC | Footprint | Eklenme |\n|---|---|---|\n", encoding="utf-8")
    text = LOG.read_text(encoding="utf-8")
    if re.search(rf"^\|\s*{lcsc}\b", text, re.M):
        return
    lines = text.splitlines()
    # tablonun son satırından sonra ekle
    idx = max(i for i, l in enumerate(lines) if l.startswith("|"))
    lines.insert(idx + 1, f"| {lcsc} | {fp} | {date.today().isoformat()} |")
    LOG.write_text("\n".join(lines) + "\n", encoding="utf-8")


def add_part(raw):
    raw = raw.strip().upper()
    if not ID_RE.match(raw):
        return False, f"Geçersiz numara: {raw!r}. Örnek: C42381469"
    lcsc = raw if raw.startswith("C") else "C" + raw
    if not TOOL.exists():
        return False, "easyeda2kicad kurulu değil (v2/hardware/kicad_lib/.venv)."
    try:
        p = subprocess.run([str(TOOL), "--full", f"--lcsc_id={lcsc}", "--output", str(LIB), "--overwrite"],
                           capture_output=True, text=True, timeout=120)
    except subprocess.TimeoutExpired:
        return False, f"{lcsc}: zaman aşımı (EasyEDA cevap vermedi)."
    out = (p.stdout or "") + (p.stderr or "")
    m = re.search(r"Footprint name:\s*(\S+)", out)
    if m:
        log_part(lcsc, m.group(1))
        return True, f"{lcsc} eklendi → macropad:{m.group(1)}"
    if "Failed to fetch" in out:
        return False, (f"{lcsc} EasyEDA kütüphanesinde yok. Aynı kılıflı başka bir LCSC numarası dene "
                       "ya da KiCad'in stok footprint'ini kullan.")
    return False, f"{lcsc} eklenemedi:\n" + "\n".join(out.strip().splitlines()[-6:])


PAGE = """<!doctype html><html lang="tr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>KiCad Parça Ekle</title>
<style>
:root{--bg:#0e1614;--panel:#1c2b27;--line:#2a3b36;--text:#e6eeeb;--muted:#a7bdb6;--acc:#6fe3b4;--warn:#e8b45a;--err:#f08a7a}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:16px/1.5 -apple-system,Inter,Segoe UI,sans-serif}
main{max-width:760px;margin:0 auto;padding:40px 16px}
h1{font-size:28px;margin:0 0 4px}p.sub{color:var(--muted);margin:0 0 28px}
form{display:flex;gap:10px}input{flex:1;min-width:0;background:var(--panel);border:1px solid var(--line);color:var(--text);border-radius:10px;padding:12px 14px;font-size:18px}
input:focus{outline:2px solid var(--acc);border-color:transparent}
button{background:var(--acc);color:#0e1614;border:0;border-radius:10px;padding:12px 22px;font-weight:700;font-size:16px;cursor:pointer}
button:disabled{opacity:.5;cursor:wait}
#msg{white-space:pre-wrap;margin:16px 0 0;padding:12px 14px;border-radius:10px;display:none}
#msg.ok{display:block;background:#173a2e;border:1px solid var(--acc)}#msg.err{display:block;background:#3a1f1b;border:1px solid var(--err)}
table{width:100%;border-collapse:collapse;margin-top:32px;font-size:14px}th,td{text-align:left;padding:8px 6px;border-bottom:1px solid var(--line)}
th{color:var(--muted);font-weight:600}td code{color:var(--acc);word-break:break-all}
.hint{color:var(--muted);font-size:14px;margin-top:28px;border-top:1px solid var(--line);padding-top:16px}
.hint code{color:var(--text)}
</style></head><body><main>
<h1>KiCad Parça Ekle</h1>
<p class="sub">LCSC numarasını yaz (Robotistan Pro sayfasında "LCSC PART #"), Ekle'ye bas.</p>
<form id="f"><input id="id" placeholder="C42381469" autocomplete="off" autofocus><button id="b">Ekle</button></form>
<div id="msg"></div>
<table><thead><tr><th>LCSC</th><th>KiCad footprint (macropad kütüphanesi)</th><th>Eklenme</th></tr></thead><tbody id="rows">ROWS</tbody></table>
<div class="hint">KiCad'e bir kez ekle: <code>LIBSYM</code> (sembol) ve <code>LIBFP</code> (footprint). Sonraki parçalar otomatik görünür.</div>
</main><script>
const f=document.getElementById('f'),i=document.getElementById('id'),b=document.getElementById('b'),m=document.getElementById('msg');
f.onsubmit=async e=>{e.preventDefault();const v=i.value.trim();if(!v)return;b.disabled=true;b.textContent='Ekleniyor…';m.className='';
try{const r=await fetch('/ekle',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({id:v})});const j=await r.json();
m.textContent=j.message;m.className=j.ok?'ok':'err';if(j.ok){document.getElementById('rows').innerHTML=j.rows;i.value='';}}
catch(err){m.textContent='Sunucuya ulaşılamadı.';m.className='err'}finally{b.disabled=false;b.textContent='Ekle';i.focus()}};
</script></body></html>"""


def rows_html():
    rs = read_parts()
    if not rs:
        return '<tr><td colspan="3" style="color:#a7bdb6">Henüz parça yok</td></tr>'
    return "".join(f"<tr><td>{html.escape(a)}</td><td><code>{html.escape(b)}</code></td><td>{html.escape(c)}</td></tr>"
                   for a, b, c in rs)


class H(BaseHTTPRequestHandler):
    def _send(self, code, body, ctype):
        data = body.encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path not in ("/", "/index.html"):
            return self._send(404, "bulunamadı", "text/plain; charset=utf-8")
        page = (PAGE.replace("ROWS", rows_html())
                    .replace("LIBSYM", html.escape(str(LIB) + ".kicad_sym"))
                    .replace("LIBFP", html.escape(str(LIB) + ".pretty")))
        self._send(200, page, "text/html; charset=utf-8")

    def do_POST(self):
        if self.path != "/ekle":
            return self._send(404, "{}", "application/json")
        try:
            n = int(self.headers.get("Content-Length", "0"))
            data = json.loads(self.rfile.read(min(n, 4096)) or b"{}")
            ok, msg = add_part(str(data.get("id", "")))
        except Exception as e:  # noqa
            ok, msg = False, f"Hata: {e}"
        self._send(200, json.dumps({"ok": ok, "message": msg, "rows": rows_html()}), "application/json")

    def log_message(self, fmt, *args):
        sys.stderr.write("%s\n" % (fmt % args))


if __name__ == "__main__":
    print(f"KiCad parça ekleme arayüzü: http://127.0.0.1:{PORT}")
    ThreadingHTTPServer(("127.0.0.1", PORT), H).serve_forever()
