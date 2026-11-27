#!/usr/bin/env python3
"""Minimapa (gris = camino, oscuro = pared) -> data/maps/<nombre>.map de CS Proto.
Uso:  python tools/img2map.py tools/ascent.png data/maps/ascent.map [metros_por_pixel]
Requiere: pip install pillow"""
import sys
from collections import deque
from PIL import Image, ImageDraw

SRC = sys.argv[1] if len(sys.argv) > 1 else "tools/ascent.png"
DST = sys.argv[2] if len(sys.argv) > 2 else "data/maps/ascent.map"
S = float(sys.argv[3]) if len(sys.argv) > 3 else 0.13      # metros por pixel de la imagen
CELL = 6                                                    # pixeles por celda de pared
WALL_H = 5.5
SITES = {"A": (718, 380), "B": (199, 422)}                  # pixeles del minimapa (punto rojo)
ATK, DEF = (509, 772), (473, 140)                           # inicio atacante / defensor
SITE_R_PX = 50                                              # radio de plantado en pixeles

im = Image.open(SRC).convert("RGB")
W, H = im.size
px = im.load()

def classify(r, g, b):          # 1 camino, 0 pared, None = etiqueta/marcador/borde (se ignora)
    mx, mn = max(r, g, b), min(r, g, b)
    sat = mx - mn
    if (mx > 200 and sat < 40) or (r > 200 and g < 130): return None
    if mx < 100: return 0
    if 105 <= mx <= 200 and sat <= 20: return 1
    if r > 140 and g > 130 and 100 < b < 165 and 18 < r - b < 60: return 1
    return None

GW, GH = W // CELL, H // CELL
walk = [[None] * GW for _ in range(GH)]
for j in range(GH):
    for i in range(GW):
        w = d = 0
        for y in range(j * CELL, (j + 1) * CELL):
            for x in range(i * CELL, (i + 1) * CELL):
                c = classify(*px[x, y])
                if c == 1: w += 1
                elif c == 0: d += 1
        if w + d: walk[j][i] = w >= d

# celdas tapadas por etiquetas: se rellenan con la mayoria de sus vecinas
while any(v is None for row in walk for v in row):
    new, changed = [r[:] for r in walk], False
    for j in range(GH):
        for i in range(GW):
            if walk[j][i] is not None: continue
            nb = [walk[b][a] for b in range(max(0, j-1), min(GH, j+2)) for a in range(max(0, i-1), min(GW, i+2)) if walk[b][a] is not None]
            if nb: new[j][i] = sum(nb) * 2 >= len(nb); changed = True
    walk = new
    if not changed:
        walk = [[bool(v) for v in row] for row in walk]; break

# descarta manchas sueltas (adornos de la imagen): se queda solo con la region de camino mas grande
comp, best = {}, []
for j in range(GH):
    for i in range(GW):
        if not walk[j][i] or (i, j) in comp: continue
        q, cur = deque([(i, j)]), [(i, j)]
        comp[(i, j)] = 1
        while q:
            a, b = q.popleft()
            for da, db in ((1,0),(-1,0),(0,1),(0,-1)):
                n = (a + da, b + db)
                if 0 <= n[0] < GW and 0 <= n[1] < GH and walk[n[1]][n[0]] and n not in comp:
                    comp[n] = 1; q.append(n); cur.append(n)
        if len(cur) > len(best): best = cur
keep = set(best)
walk = [[(i, j) in keep for i in range(GW)] for j in range(GH)]

# solo el borde de pared (2 celdas) alrededor del camino; el resto no hace falta
def near_walk(i, j, r=2):
    return any(walk[b][a] for b in range(max(0, j-r), min(GH, j+r+1)) for a in range(max(0, i-r), min(GW, i+r+1)))
shell = [[(not walk[j][i]) and near_walk(i, j) for i in range(GW)] for j in range(GH)]

xs = [i for j in range(GH) for i in range(GW) if walk[j][i]]
ys = [j for j in range(GH) for i in range(GW) if walk[j][i]]
cx, cy = (min(xs) + max(xs) + 1) * CELL / 2.0, (min(ys) + max(ys) + 1) * CELL / 2.0
def wx(p): return (p - cx) * S
def wz(p): return (p - cy) * S

# fusiona celdas de pared en rectangulos
seen = [[False] * GW for _ in range(GH)]
boxes = []
for j in range(GH):
    for i in range(GW):
        if not shell[j][i] or seen[j][i]: continue
        w = 1
        while i + w < GW and shell[j][i + w] and not seen[j][i + w]: w += 1
        h = 1
        while j + h < GH and all(shell[j + h][a] and not seen[j + h][a] for a in range(i, i + w)): h += 1
        for b in range(j, j + h):
            for a in range(i, i + w): seen[b][a] = True
        boxes.append((i, j, w, h))

def spawns(c, n=5):
    ci, cj = int(c[0] // CELL), int(c[1] // CELL)
    out, q, vis = [], deque([(ci, cj)]), {(ci, cj)}
    while q and len(out) < n:
        i, j = q.popleft()
        if all(walk[b][a] for b in range(j-1, j+2) for a in range(i-1, i+2)) and all((i-a)**2 + (j-b)**2 >= 5 for a, b in out):
            out.append((i, j))
        for a, b in ((1,0),(-1,0),(0,1),(0,-1)):
            if 0 <= i+a < GW and 0 <= j+b < GH and (i+a, j+b) not in vis and walk[j+b][i+a]:
                vis.add((i+a, j+b)); q.append((i+a, j+b))
    return [((i + .5) * CELL, (j + .5) * CELL) for i, j in out]

atk, dfn = spawns(ATK), spawns(DEF)
half = max(abs(wx(min(xs) * CELL)), abs(wx((max(xs) + 1) * CELL)), abs(wz(min(ys) * CELL)), abs(wz((max(ys) + 1) * CELL))) + 1.0
mats = [(212, 176, 126), (196, 158, 112), (222, 190, 142)]

L = ["# Generado por tools/img2map.py desde %s (%.2f m/px, celda %d px)" % (SRC, S, CELL),
     "name Ascent", "sky 196 210 228", "floor 190 164 124", "fog 55 140", "bounds %.1f" % half,
     "player %.2f %.2f 0" % (wx(atk[0][0]), wz(atk[0][1])), ""]
for n, m in enumerate(mats): L.append("mat wall%d %d %d %d" % ((n,) + m))
L.append("")
L += ["tspawn %.2f %.2f" % (wx(a), wz(b)) for a, b in atk]
L += ["dspawn %.2f %.2f" % (wx(a), wz(b)) for a, b in dfn]
for k, (a, b) in SITES.items(): L.append("site %s %.2f %.2f %.1f" % (k, wx(a), wz(b), SITE_R_PX * S))
L.append("")
for i, j, w, h in boxes:
    L.append("box wall%d %.2f 0 %.2f %.2f %.1f %.2f" % ((i * 7 + j * 13) % 3, wx((i + w / 2.0) * CELL), wz((j + h / 2.0) * CELL), w * CELL * S, WALL_H, h * CELL * S))
open(DST, "w").write("\n".join(L) + "\n")

pv = Image.new("RGB", (GW * 4, GH * 4), (20, 20, 20)); d = ImageDraw.Draw(pv)
for i, j, w, h in boxes: d.rectangle([i*4, j*4, (i+w)*4-1, (j+h)*4-1], fill=(120, 100, 80))
for a, b in atk: d.ellipse([a/CELL*4-3, b/CELL*4-3, a/CELL*4+3, b/CELL*4+3], fill=(230, 110, 60))
for a, b in dfn: d.ellipse([a/CELL*4-3, b/CELL*4-3, a/CELL*4+3, b/CELL*4+3], fill=(70, 140, 230))
for k, (a, b) in SITES.items(): d.ellipse([a/CELL*4-12, b/CELL*4-12, a/CELL*4+12, b/CELL*4+12], outline=(255, 255, 0))
pv.save(DST + ".preview.png")
print("OK: %d paredes, %d spawns atk, %d spawns def, bounds %.1f -> %s" % (len(boxes), len(atk), len(dfn), half, DST))
