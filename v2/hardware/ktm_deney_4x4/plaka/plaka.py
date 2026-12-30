#!/usr/bin/env python3
"""4×4 switch plakası. Koordinatlar: sol üst (0,0), +X sağ, +Y aşağı, Z PCB'den yukarı."""
import argparse
from pathlib import Path
import numpy as np
import trimesh

P = argparse.ArgumentParser(description=__doc__)
P.add_argument('--genislik', type=float, default=88.2)
P.add_argument('--yukseklik', type=float, default=88.2)
P.add_argument('--adim', type=float, default=19.05)
P.add_argument('--kesik', type=float, default=14.0)
P.add_argument('--kalinlik', type=float, default=1.5)
P.add_argument('--g', type=float, nargs='+', default=[1.2, 1.6], help='PCB üstü–plaka altı (mm)')
P.add_argument('--ilk-x', type=float, help='İlk switch merkezi X; varsayılan matris ortalanır')
P.add_argument('--ilk-y', type=float, help='İlk switch merkezi Y; varsayılan matris ortalanır')
P.add_argument('--delik', type=float, nargs=2, action='append', metavar=('X','Y'), help='M3 merkezi; dört kez verin')
P.add_argument('--delik-cap', type=float, default=3.4)
P.add_argument('--ayak-cap', type=float, default=6.0)
P.add_argument('--cikti', type=Path, default=Path(__file__).resolve().parent)
a = P.parse_args()
w,h,p,k,t = a.genislik,a.yukseklik,a.adim,a.kesik,a.kalinlik
if min(w,h,p,k,t,a.delik_cap,a.ayak_cap,*a.g) <= 0 or k >= p or a.delik_cap >= a.ayak_cap:
    P.error('Pozitif ölçüler, kesik < adım ve delik çapı < ayak çapı gerekli.')
x0 = (w - 3*p)/2 if a.ilk_x is None else a.ilk_x
y0 = (h - 3*p)/2 if a.ilk_y is None else a.ilk_y
switches = [(x0+i*p,y0+j*p) for j in range(4) for i in range(4)]
holes = a.delik or [(3.5,3.5),(w-3.5,3.5),(3.5,h-3.5),(w-3.5,h-3.5)]
if len(holes) != 4: P.error('Tam dört --delik koordinatı gerekli.')
for x,y in switches:
    if not (k/2 < x < w-k/2 and k/2 < y < h-k/2): P.error('Switch kesiği plaka dışında veya kenarına değiyor.')
r = a.ayak_cap/2
for i,(x,y) in enumerate(holes):
    if not (r <= x <= w-r and r <= y <= h-r): P.error('Ayak plaka sınırlarının dışında.')
    if any(max(abs(x-sx)-k/2,0)**2+max(abs(y-sy)-k/2,0)**2 <= r*r for sx,sy in switches): P.error('Ayak switch kesiğiyle çakışıyor.')
    if any((x-x2)**2+(y-y2)**2 <= (2*r)**2 for x2,y2 in holes[:i]): P.error('Ayaklar çakışıyor.')
a.cikti.mkdir(parents=True, exist_ok=True)
def box(sizes, center):
    m = trimesh.creation.box(extents=sizes); m.apply_translation(center); return m
def cylinder(radius, height, x, y, z):
    m = trimesh.creation.cylinder(radius=radius, height=height, sections=64); m.apply_translation((x,y,z)); return m

def build(g):
    # Ayaklar plaka içine 0,1 mm girer; boolean işlemi ortak düzlem bırakmaz.
    parts = [box((w,h,t),(w/2,h/2,g+t/2))]
    parts += [cylinder(r,g+0.1,x,y,(g+0.1)/2) for x,y in holes]
    m = trimesh.boolean.union(parts, engine='manifold')
    cutters = [box((k,k,g+t+2),(x,y,(g+t)/2)) for x,y in switches]
    cutters += [cylinder(a.delik_cap/2,g+t+2,x,y,(g+t)/2) for x,y in holes]
    m = trimesh.boolean.difference([m,*cutters], engine='manifold')
    path = a.cikti / f'deney4x4_plaka_G{g:.2f}mm.stl'
    m.export(path)
    check = trimesh.load_mesh(path, process=True)
    _, counts = np.unique(check.edges_sorted, axis=0, return_counts=True)
    boundary = int(np.count_nonzero(counts == 1)); irregular = int(np.count_nonzero(counts != 2))
    if not check.is_watertight or not check.is_winding_consistent or irregular or len(check.split()) != 1 or check.volume <= 0:
        raise RuntimeError(f'{path}: mesh doğrulaması başarısız (açık={boundary}, düzensiz={irregular})')
    print(f'{path}: üçgen={len(check.faces)}, açık kenar={boundary}, iki yüzlü olmayan kenar={irregular}, hacim={check.volume:.2f} mm³, sınır={check.bounds.tolist()}')
for g in a.g: build(g)
# Üst görünüş ve yükseklik kavramı; geometri üretimini etkilemez.
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle, Circle
fig,(ax,side)=plt.subplots(1,2,figsize=(12,6),gridspec_kw={'width_ratios':[2,1]})
ax.add_patch(Rectangle((0,0),w,h,facecolor='#d9e4e8',edgecolor='#233b4a'))
for x,y in switches: ax.add_patch(Rectangle((x-k/2,y-k/2),k,k,facecolor='white',edgecolor='#233b4a'))
for x,y in holes:
    ax.add_patch(Circle((x,y),r,facecolor='none',edgecolor='#db7a35',linestyle='--'))
    ax.add_patch(Circle((x,y),a.delik_cap/2,facecolor='white',edgecolor='#233b4a'))
ax.set(xlim=(-3,w+3),ylim=(h+3,-3),aspect='equal',title=f'Üst görünüş · {w:g} × {h:g} mm',xlabel='X (mm)',ylabel='Y (mm)')
g=a.g[0]; side.add_patch(Rectangle((0,g),w,t,facecolor='#d9e4e8',edgecolor='#233b4a'))
for x,_ in holes[:2]: side.add_patch(Rectangle((x-r,0),2*r,g,facecolor='#e9b187',edgecolor='#233b4a'))
side.axhline(0,color='green'); side.annotate(f'G = {g:.2f} mm',xy=(w/2,g/2),xytext=(w/2,g+t+0.6),arrowprops={'arrowstyle':'->'},ha='center')
side.set(xlim=(-3,w+3),ylim=(-0.5,g+t+1.7),xlabel='X (mm)',ylabel='PCB üstünden Z (mm)',title='Şematik yan görünüş (ölçeksiz)')
fig.tight_layout(); fig.savefig(a.cikti/'onizleme.png',dpi=160); plt.close(fig)
