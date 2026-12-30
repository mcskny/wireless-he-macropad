"""Basit 2 katmanlı ızgara yönlendirici (A*, 45° yönler, via, dönüş cezası). Girdi: kart.json (dok.py). Çıktı: rota.json
Kurallar: iz 0,25 mm, boşluk 0,2 mm, via 0,6/0,3 mm, kenardan 0,6 mm. Halo'lar ızgara hatası için +0,1 mm paylı."""
import json, math, heapq, sys, time

K = json.load(open(sys.argv[1]))
H = 0.1                       # ızgara (mm)
W, CL, VD = 0.2, 0.15, 0.6
PAY = 0.08
HALO_PAD = CL + W / 2 + PAY            # pad kenarı → iz ekseni
HALO_IZ = CL + W + PAY                 # iz ekseni → iz ekseni
HALO_VIA = VD / 2 + CL + W / 2 + PAY   # via merkezi → iz ekseni
VIA_IC = 0.25                          # via için: bu yarıçaptaki hücrelerin de serbest olması
KENAR = 0.6
ex0, ey0, ex1, ey1 = K["edge"]
NX, NY = int((ex1 - ex0) / H) + 1, int((ey1 - ey0) / H) + 1
L = 2  # 0 = F.Cu, 1 = B.Cu
G = [[0] * (NX * NY) for _ in range(L)]        # 0 serbest, >0 ağ no, -1 yasak
X = lambda i: ex0 + i * H
Y = lambda j: ey0 + j * H
idx = lambda i, j: i + NX * j

agad = sorted({p["net"] for p in K["pads"] if p["net"]})
NETNO = {n: k + 1 for k, n in enumerate(agad)}

def isaretle(lay, i, j, net):
    k = idx(i, j); v = G[lay][k]
    if v == 0: G[lay][k] = net
    elif v != net: G[lay][k] = -1

def bolge(x0, y0, x1, y1):
    i0, i1 = max(0, int((x0 - ex0) / H) - 1), min(NX - 1, int((x1 - ex0) / H) + 2)
    j0, j1 = max(0, int((y0 - ey0) / H) - 1), min(NY - 1, int((y1 - ey0) / H) + 2)
    return range(i0, i1 + 1), range(j0, j1 + 1)

def katmanlar(p): return (0, 1) if p["lay"] == "TH" else ((0,) if p["lay"] == "F" else (1,))

def rect_mesafe(px, py, p):
    if p["circ"]:
        r = (p["x1"] - p["x0"]) / 2; return max(0.0, math.hypot(px - p["x"], py - p["y"]) - r)
    dx = max(p["x0"] - px, 0, px - p["x1"]); dy = max(p["y0"] - py, 0, py - p["y1"]); return math.hypot(dx, dy)

# kart kenarı
for j in range(NY):
    for i in range(NX):
        if X(i) < ex0 + KENAR or X(i) > ex1 - KENAR or Y(j) < ey0 + KENAR or Y(j) > ey1 - KENAR:
            for l in range(L): G[l][idx(i, j)] = -1
# pad haloları
PADIC = {}   # (ref,no) -> [(l,k)]
for p in K["pads"]:
    net = NETNO.get(p["net"], -1)
    hal = HALO_PAD + (0.15 if p["npth"] else 0)
    ir, jr = bolge(p["x0"] - hal, p["y0"] - hal, p["x1"] + hal, p["y1"] + hal)
    for l in katmanlar(p):
        for j in jr:
            for i in ir:
                if rect_mesafe(X(i), Y(j), p) <= hal:
                    if net < 0: G[l][idx(i, j)] = -1
                    else: isaretle(l, i, j, net)
# pad içleri (ağına ait, önceliklidir)
for p in K["pads"]:
    net = NETNO.get(p["net"], -1); hucre = []
    ir, jr = bolge(p["x0"], p["y0"], p["x1"], p["y1"])
    for l in katmanlar(p):
        for j in jr:
            for i in ir:
                ic = (math.hypot(X(i) - p["x"], Y(j) - p["y"]) <= (p["x1"] - p["x0"]) / 2 - 0.12) if p["circ"] else \
                     (p["x0"] + 0.12 <= X(i) <= p["x1"] - 0.12 and p["y0"] + 0.12 <= Y(j) <= p["y1"] - 0.12)
                if ic:
                    G[l][idx(i, j)] = net if net > 0 else -1
                    if net > 0: hucre.append((l, idx(i, j)))
    PADIC[(p["ref"], p["no"])] = hucre

def seg_halo(lay, x0, y0, x1, y1, net, r):
    ir, jr = bolge(min(x0, x1) - r, min(y0, y1) - r, max(x0, x1) + r, max(y0, y1) + r)
    dx, dy = x1 - x0, y1 - y0; LL = dx * dx + dy * dy
    for j in jr:
        for i in ir:
            px, py = X(i), Y(j)
            t = 0 if LL == 0 else max(0, min(1, ((px - x0) * dx + (py - y0) * dy) / LL))
            if math.hypot(px - x0 - t * dx, py - y0 - t * dy) <= r: isaretle(lay, i, j, net)

D8 = [(1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1), (0, -1), (1, -1)]
VIA_KOMSU = [(a, b) for a in range(-3, 4) for b in range(-3, 4) if math.hypot(a, b) * H <= VIA_IC]

def via_ok(i, j, net):
    for a, b in VIA_KOMSU:
        ii, jj = i + a, j + b
        if not (0 <= ii < NX and 0 <= jj < NY): return False
        for l in range(L):
            v = G[l][idx(ii, jj)]
            if v != 0 and v != net: return False
    return True

def astar(kaynak, hedef, net, hx, hy):
    """kaynak: {(l,k)}; hedef: set((l,k)). Durum: (l,k,yon)."""
    acik = []; g = {}; geri = {}
    hs = lambda k: (lambda i, j: (max(abs(i - hx), abs(j - hy)) + 0.414 * min(abs(i - hx), abs(j - hy))))(k % NX, k // NX)
    for (l, k) in kaynak:
        s = (l, k, -1); g[s] = 0; heapq.heappush(acik, (hs(k), 0, s))
    say = 0
    while acik:
        f, gc, s = heapq.heappop(acik)
        if gc > g.get(s, 1e18): continue
        l, k, yon = s
        if (l, k) in hedef:
            yol = [s]
            while s in geri: s = geri[s]; yol.append(s)
            return yol[::-1]
        say += 1
        if say > 2_500_000: return None
        i, j = k % NX, k // NX
        for d, (a, b) in enumerate(D8):
            ii, jj = i + a, j + b
            if not (0 <= ii < NX and 0 <= jj < NY): continue
            kk = idx(ii, jj); v = G[l][kk]
            if v != 0 and v != net: continue
            if a and b:   # çaprazda köşe kesme yok
                v1, v2 = G[l][idx(i + a, j)], G[l][idx(i, j + b)]
                if (v1 != 0 and v1 != net) or (v2 != 0 and v2 != net): continue
            c = 1.414 if (a and b) else 1.0
            if yon >= 0 and d != yon:
                fark = min((d - yon) % 8, (yon - d) % 8)
                if fark >= 3: continue
                c += 0.6 * fark
            # B katmanında küçük ceza (ön tercih), pad içinde ceza yok
            if l == 1: c *= 1.05
            ns = (l, kk, d); ng = gc + c
            if ng < g.get(ns, 1e18):
                g[ns] = ng; geri[ns] = s; heapq.heappush(acik, (ng + hs(kk), ng, ns))
        if via_ok(i, j, net):
            ns = (1 - l, k, -1); ng = gc + 12
            if ng < g.get(ns, 1e18):
                g[ns] = ng; geri[ns] = s; heapq.heappush(acik, (ng + hs(k), ng, ns))
    return None

IZ, VIA = [], []
def yolu_isle(yol, net):
    """Yolu segment + via'ya çevir, haloları işaretle; ağaca eklenecek hücreleri döndür."""
    hucreler = set(); nokta = [(s[0], s[1]) for s in yol]
    # ardışık aynı katman parçalarına böl
    parca = [[nokta[0]]]
    for a, b in zip(nokta, nokta[1:]):
        if a[0] != b[0]:
            VIA.append((X(a[1] % NX), Y(a[1] // NX), net)); parca.append([b])
            ii, jj = a[1] % NX, a[1] // NX
            for l in range(L): seg_halo(l, X(ii), Y(jj), X(ii), Y(jj), net, HALO_VIA)
        else: parca[-1].append(b)
    for pr in parca:
        l = pr[0][0]; ks = [k for _, k in pr]
        for k in ks: hucreler.add((l, k))
        # doğrusal parçaları birleştir
        tepe = [ks[0]]
        for a, b, c in zip(ks, ks[1:], ks[2:]):
            d1 = (b % NX - a % NX, b // NX - a // NX); d2 = (c % NX - b % NX, c // NX - b // NX)
            if d1 != d2: tepe.append(b)
        if len(ks) > 1: tepe.append(ks[-1])
        for a, b in zip(tepe, tepe[1:]):
            x0, y0, x1, y1 = X(a % NX), Y(a // NX), X(b % NX), Y(b // NX)
            IZ.append((x0, y0, x1, y1, l, net)); seg_halo(l, x0, y0, x1, y1, net, HALO_IZ)
    return hucreler

# ağlar ve pad'leri
PADLAR = {}
for p in K["pads"]:
    if p["net"]: PADLAR.setdefault(p["net"], []).append(p)
def yayilim(n): ps = PADLAR[n]; return (max(p["x"] for p in ps) - min(p["x"] for p in ps)) + (max(p["y"] for p in ps) - min(p["y"] for p in ps))
sira = sorted([n for n in PADLAR if n != "GND"], key=lambda n: (len(PADLAR[n]) > 4, yayilim(n))) + ["GND"]
if len(sys.argv) > 3: sira = json.loads(sys.argv[3]) + [n for n in sira if n not in json.loads(sys.argv[3])]
basarisiz = []
t0 = time.time()
for n in sira:
    net = NETNO[n]; ps = PADLAR[n][:]
    # en çok pad'i olan bölgenin ortasından başla: ilk pad = kütle merkezine en yakın
    mx, my = sum(p["x"] for p in ps) / len(ps), sum(p["y"] for p in ps) / len(ps)
    ps.sort(key=lambda p: math.hypot(p["x"] - mx, p["y"] - my))
    agac = set(PADIC[(ps[0]["ref"], ps[0]["no"])]); kalan = ps[1:]
    while kalan:
        # ağaca en yakın pad
        def uz(p):
            return min(math.hypot(p["x"] - X(k % NX), p["y"] - Y(k // NX)) for _, k in list(agac)[::max(1, len(agac) // 400)])
        kalan.sort(key=uz); p = kalan.pop(0)
        hedef = set(PADIC[(p["ref"], p["no"])])
        if not hedef: basarisiz.append((n, p["ref"], p["no"], "pad içi yok")); continue
        yol = astar(agac, hedef, net, int((p["x"] - ex0) / H), int((p["y"] - ey0) / H))
        if yol is None: basarisiz.append((n, p["ref"], p["no"])); continue
        agac |= yolu_isle(yol, net) | hedef
    print(f"{n}: {len(PADLAR[n])} pad, {time.time() - t0:.1f} s", flush=True)
json.dump({"iz": IZ, "via": VIA, "net": {v: k for k, v in NETNO.items()}, "basarisiz": basarisiz, "W": W}, open(sys.argv[2], "w"))
print("iz", len(IZ), "via", len(VIA), "başarısız", basarisiz)
