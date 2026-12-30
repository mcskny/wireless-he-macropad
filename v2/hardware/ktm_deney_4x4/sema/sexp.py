import re
def blok(text, start):
    d=0; i=start
    while True:
        c=text[i]
        if c=='"':
            i+=1
            while text[i]!='"':
                if text[i]=='\\': i+=1
                i+=1
        elif c=='(': d+=1
        elif c==')':
            d-=1
            if d==0: return text[start:i+1]
        i+=1
def sembol(libfile, name):
    t=open(libfile,encoding='utf-8').read()
    m=re.search(r'\n\t\(symbol "%s"\n'%re.escape(name), t)
    if not m: raise KeyError(name)
    return blok(t, m.start()+2)
def pinler(sym):
    out=[]
    for m in re.finditer(r'\(pin (\w+) \w+\s*\(at ([-\d.]+) ([-\d.]+) ([-\d.]+)\)\s*\(length ([-\d.]+)\)', sym):
        rest=sym[m.end():m.end()+400]
        nm=re.search(r'\(name "([^"]*)"',rest).group(1); nu=re.search(r'\(number "([^"]*)"',rest).group(1)
        out.append(dict(tip=m.group(1),x=float(m.group(2)),y=float(m.group(3)),a=float(m.group(4)),ad=nm,no=nu))
    return out
