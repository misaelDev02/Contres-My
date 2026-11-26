#!/usr/bin/env python3
"""glb2map.py - convierte un nivel .glb en un mapa de CS Proto.

  python3 tools/glb2map.py NIVEL.glb --name arena [--scale 10] [--cell 0.25]

Genera en data/maps/:
  <name>.msh   malla visual horneada (sin texturas: el color sale de la paleta del .map)
  <name>.map   colision (cbox invisibles), spawns y paleta. Editalo a mano despues.

Que hace:
  - aplica TODAS las transformaciones del glb (nodos), recentra en X/Z y baja el piso a y=0
  - escala (--scale): el glb de ejemplo viene a 1/10 de escala humana (su maniqui mide 0.18)
  - descarta nodos cuyo nombre contenga --skip (por defecto 'human': maniqui de referencia)
  - quita las caras del piso (el motor dibuja su propio piso con baldosas) y las duplicadas
  - colision: rasteriza las alturas en celdas de --cell metros y las fusiona en cajas
  - spawns: elige celdas libres automaticamente
Dependencias: python3 + numpy.
"""
import argparse, json, math, os, struct, sys
import numpy as np

ap = argparse.ArgumentParser()
ap.add_argument('glb'); ap.add_argument('--name', default=None)
ap.add_argument('--out', default='data/maps')
ap.add_argument('--scale', type=float, default=10.0)
ap.add_argument('--cell', type=float, default=0.25)
ap.add_argument('--skip', default='human')
ap.add_argument('--min-h', type=float, default=0.15, help='altura minima para ser solido')
ap.add_argument('--enemy-spawns', type=int, default=8)
ap.add_argument('--title', default=None)
ap.add_argument('--head', type=float, default=1.9, help='altura libre minima (m) para pasar por debajo de un dintel')
a = ap.parse_args()
name = a.name or os.path.splitext(os.path.basename(a.glb))[0][:20]
skips = [s.strip().lower() for s in a.skip.split(',') if s.strip()]

# ---------------- leer glb ----------------
raw = open(a.glb, 'rb').read()
off, J, B = 12, None, None
while off < len(raw):
    cl, ct = struct.unpack('<II', raw[off:off + 8])
    if ct == 0x4E4F534A: J = json.loads(raw[off + 8:off + 8 + cl])
    elif ct == 0x004E4942: B = raw[off + 8:off + 8 + cl]
    off += 8 + cl
CT = {5120: 'i1', 5121: 'u1', 5122: '<i2', 5123: '<u2', 5125: '<u4', 5126: '<f4'}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}
def accessor(i):
    A = J['accessors'][i]; bv = J['bufferViews'][A['bufferView']]
    o = bv.get('byteOffset', 0) + A.get('byteOffset', 0); n = NC[A['type']]
    stride = bv.get('byteStride')
    dt = np.dtype(CT[A['componentType']])
    if stride and stride != dt.itemsize * n:
        arr = np.frombuffer(B, dtype='u1', count=stride * A['count'], offset=o).reshape(A['count'], stride)
        arr = arr[:, :dt.itemsize * n].copy().view(dt)
    else:
        arr = np.frombuffer(B, dtype=dt, count=A['count'] * n, offset=o)
    return arr.reshape(A['count'], n) if n > 1 else arr

def local(n):
    if 'matrix' in n: return np.array(n['matrix'], float).reshape(4, 4).T
    t = np.array(n.get('translation', [0, 0, 0]), float)
    q = n.get('rotation', [0, 0, 0, 1]); s = n.get('scale', [1, 1, 1])
    x, y, z, w = q
    R = np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
                  [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
                  [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])
    m = np.eye(4); m[:3, :3] = R * np.array(s); m[:3, 3] = t
    return m

mats = [m.get('name', f'mat{i}') for i, m in enumerate(J.get('materials', []))] or ['default']
tris, tmat, skipped = [], [], []
def walk(i, W, hidden):
    n = J['nodes'][i]; W = W @ local(n)
    nm = n.get('name', '')
    hid = hidden or any(s in nm.lower() for s in skips)
    if 'mesh' in n:
        if hid: skipped.append(nm)
        else:
            for p in J['meshes'][n['mesh']]['primitives']:
                if p.get('mode', 4) != 4: continue
                v = accessor(p['attributes']['POSITION']).astype(float)
                v = (np.c_[v, np.ones(len(v))] @ W.T)[:, :3] * a.scale
                idx = accessor(p['indices']).astype(int).reshape(-1, 3) if 'indices' in p else np.arange(len(v)).reshape(-1, 3)
                for t in idx: tris.append(v[t])
                tmat.extend([p.get('material', 0)] * len(idx))
    for c in n.get('children', []): walk(c, W, hid)
for r in J['scenes'][J.get('scene', 0)]['nodes']: walk(r, np.eye(4), False)
T = np.array(tris); tmat = np.array(tmat)
if len(T) == 0: sys.exit('No hay triangulos (revisa --skip)')

# ---------------- recentrar / piso ----------------
nrm = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); ar = np.linalg.norm(nrm, axis=1); ok = ar > 1e-9
nrm[ok] /= ar[ok][:, None]
hor = np.abs(nrm[:, 1]) > 0.9
# piso = nivel horizontal de mayor area; si hay una losa (dos niveles grandes y cercanos) el piso es su cara superior.
# (no se confia en el winding: muchos glb son doubleSided y traen caras duplicadas/invertidas)
lv = np.round(T[hor][:, :, 1].max(1), 2); la = ar[hor] / 2
levels = {l: la[lv == l].sum() for l in np.unique(lv)}
top = max(levels.values())
floor_y = max(l for l, v in levels.items() if v >= 0.6 * top)
mn, mx = T.reshape(-1, 3).min(0), T.reshape(-1, 3).max(0)
cx, cz = (mn[0] + mx[0]) / 2, (mn[2] + mx[2]) / 2
T = T - np.array([cx, floor_y, cz])
mx = mx - np.array([cx, floor_y, cz]); mn = mn - np.array([cx, floor_y, cz])
print(f'piso en y={floor_y:.3f}; mapa {mx[0]-mn[0]:.1f} x {mx[2]-mn[2]:.1f} m; skip={len(skipped)} nodos')

# ---------------- visual: quitar piso, bajo-piso y duplicados ----------------
eps = 0.03
keep = T[:, :, 1].max(1) > eps                      # todo lo que tenga algo sobre el piso
seen, sel = set(), []
for i in np.nonzero(keep)[0]:
    k = tuple(sorted(map(tuple, np.round(T[i], 3))))
    if k in seen: continue
    seen.add(k); sel.append(i)
sel = np.array(sel)
V, VM = T[sel], tmat[sel]
used = sorted(set(VM.tolist())); remap = {m: i for i, m in enumerate(used)}
names = [mats[m].replace(' ', '_')[:23] for m in used]
os.makedirs(a.out, exist_ok=True)
with open(os.path.join(a.out, name + '.msh'), 'wb') as f:
    f.write(b'CSM1'); f.write(struct.pack('<I', len(names)))
    for n_ in names: f.write(n_.encode().ljust(24, b'\0'))
    f.write(struct.pack('<I', len(V)))
    for t, m in zip(V, VM):
        f.write(struct.pack('<9f', *t.reshape(-1).astype(np.float32))); f.write(struct.pack('<B3x', remap[int(m)]))
print(f'{name}.msh: {len(V)} triangulos (de {len(T)}), materiales {names}')

# ---------------- colision: mapa de alturas -> cajas ----------------
cell = a.cell
nx = int(math.ceil((mx[0] - mn[0]) / cell)) + 1; nz = int(math.ceil((mx[2] - mn[2]) / cell)) + 1
x0, z0 = -(nx * cell) / 2, -(nz * cell) / 2
H = np.zeros((nz, nx)); COV = np.zeros((nz, nx)); LO = np.full((nz, nx), np.inf)
Vn = np.cross(V[:, 1] - V[:, 0], V[:, 2] - V[:, 0]); Vn /= np.maximum(np.linalg.norm(Vn, axis=1), 1e-12)[:, None]
HORIZ = np.abs(Vn[:, 1]) > 0.9
SUB = 4
for ti, t in enumerate(V):
    p0, p1, p2 = t
    d = (p1[2] - p2[2]) * (p0[0] - p2[0]) + (p2[0] - p1[0]) * (p0[2] - p2[2])
    if abs(d) < 1e-9: continue                       # cara vertical: su tapa horizontal la cubre
    ix0 = int(max(0, (t[:, 0].min() - x0) / cell)); ix1 = int(min(nx - 1, (t[:, 0].max() - x0) / cell))
    iz0 = int(max(0, (t[:, 2].min() - z0) / cell)); iz1 = int(min(nz - 1, (t[:, 2].max() - z0) / cell))
    xs = x0 + (np.arange(ix0 * SUB, (ix1 + 1) * SUB) + 0.5) * cell / SUB
    zs = z0 + (np.arange(iz0 * SUB, (iz1 + 1) * SUB) + 0.5) * cell / SUB
    X, Z = np.meshgrid(xs, zs)
    l1 = ((p1[2] - p2[2]) * (X - p2[0]) + (p2[0] - p1[0]) * (Z - p2[2])) / d
    l2 = ((p2[2] - p0[2]) * (X - p2[0]) + (p0[0] - p2[0]) * (Z - p2[2])) / d
    l3 = 1 - l1 - l2
    ins = (l1 >= -1e-6) & (l2 >= -1e-6) & (l3 >= -1e-6)
    if not ins.any(): continue
    Y = l1 * p0[1] + l2 * p1[1] + l3 * p2[1]
    Ylo = np.where(ins, Y, np.inf)
    Y = np.where(ins, Y, 0)
    # reducir sub-muestras a celdas
    h, w = Y.shape
    Yc = Y.reshape(h // SUB, SUB, w // SUB, SUB); Ic = ins.reshape(h // SUB, SUB, w // SUB, SUB)
    ymax = Yc.max((1, 3)); cov = Ic.sum((1, 3)) / SUB ** 2
    sl = (slice(iz0, iz0 + h // SUB), slice(ix0, ix0 + w // SUB))
    H[sl] = np.maximum(H[sl], np.where(cov > 0, ymax, 0)); COV[sl] = np.maximum(COV[sl], cov)
    if HORIZ[ti]:
        ymin = Ylo.reshape(h // SUB, SUB, w // SUB, SUB).min((1, 3))
        LO[sl] = np.minimum(LO[sl], np.where(cov > 0, ymin, np.inf))

Hq = np.where((H >= a.min_h) & (COV >= 0.12), np.round(H / 0.05) * 0.05, 0.0)
solid = Hq > 0
Bq = np.where(solid & (LO >= a.head) & (Hq > LO + 0.05), np.round(LO / 0.05) * 0.05, 0.0)
boxes, done = [], np.zeros_like(solid)
for iz in range(nz):
    for ix in range(nx):
        if not solid[iz, ix] or done[iz, ix]: continue
        h = Hq[iz, ix]; b = Bq[iz, ix]; w = 1
        while ix + w < nx and solid[iz, ix + w] and not done[iz, ix + w] and Hq[iz, ix + w] == h and Bq[iz, ix + w] == b: w += 1
        d_ = 1
        while iz + d_ < nz and all(solid[iz + d_, ix + k] and not done[iz + d_, ix + k] and Hq[iz + d_, ix + k] == h and Bq[iz + d_, ix + k] == b for k in range(w)): d_ += 1
        done[iz:iz + d_, ix:ix + w] = True
        boxes.append((x0 + (ix + w / 2) * cell, b, z0 + (iz + d_ / 2) * cell, w * cell, h - b, d_ * cell))
print(f'colision: {len(boxes)} cajas ({solid.sum()} celdas solidas de {solid.size})')
solid = solid & (Bq == 0)

# ---------------- spawns ----------------
def clearance(r):
    k = int(math.ceil(r / cell)); P = np.pad(solid, k, constant_values=False); out = np.zeros_like(solid)
    for dz in range(-k, k + 1):
        for dx in range(-k, k + 1):
            out |= P[k + dz:k + dz + nz, k + dx:k + dx + nx]
    return ~out
free_p = clearance(1.6); free_e = clearance(1.0)
ci = lambda ix, iz: (x0 + (ix + 0.5) * cell, z0 + (iz + 0.5) * cell)
zs_, xs_ = np.nonzero(free_p)
if len(zs_) == 0: sys.exit('No hay espacio libre para el jugador')
best = max(range(len(zs_)), key=lambda k: ci(xs_[k], zs_[k])[1] - 0.15 * abs(ci(xs_[k], zs_[k])[0]))
px, pz = ci(xs_[best], zs_[best]); pyaw = math.degrees(math.atan2(0 - px, -(0 - pz)))
ez, ex = np.nonzero(free_e)
cand = [ci(x, z) for x, z in zip(ex, ez) if math.hypot(ci(x, z)[0] - px, ci(x, z)[1] - pz) > 9]
sp = []
if cand:
    sp.append(max(cand, key=lambda c: math.hypot(c[0] - px, c[1] - pz)))
    while len(sp) < a.enemy_spawns:
        sp.append(max(cand, key=lambda c: min(math.hypot(c[0] - s[0], c[1] - s[1]) for s in sp + [(px, pz)])))

# ---------------- escribir .map ----------------
half = max((mx[0] - mn[0]), (mx[2] - mn[2])) / 2
title = a.title or name.replace('_', ' ').title()
pal = {'Grid_Grey': (150, 156, 168), 'Grid': (214, 140, 80)}
L = [f'# Generado por tools/glb2map.py desde {os.path.basename(a.glb)} (scale {a.scale}, celda {cell} m)',
     '# La malla visual esta en el .msh; las "cbox" son colision INVISIBLE (editables).',
     '# Los colores salen de las lineas "mat" de abajo: cambialas para recolorear sin regenerar nada.',
     f'name {title}', 'sky 222 198 172', 'floor 200 190 170', 'fog 28 90', f'bounds {math.ceil(half * 2) / 2:.1f}',
     f'player {px:.2f} {pz:.2f} {pyaw:.0f}', '']
L += [f'spawn {x:.2f} {z:.2f}' for x, z in sp] + ['']
for n_ in names:
    r, g, b = pal.get(n_, (180, 180, 190)); L.append(f'mat {n_} {r} {g} {b}')
L += ['', f'model {name}.msh', '']
L += [f'cbox {x:.2f} {b:.2f} {z:.2f} {sx:.2f} {h:.2f} {sz:.2f}' for x, b, z, sx, h, sz in boxes]
open(os.path.join(a.out, name + '.map'), 'w').write('\n'.join(L) + '\n')
print(f'{name}.map listo. jugador en ({px:.1f},{pz:.1f}), {len(sp)} spawns de enemigos')