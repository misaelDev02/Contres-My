#include "nav.h"

static const int DX[8] = {1, -1, 0, 0, 1, 1, -1, -1};
static const int DZ[8] = {0, 0, 1, -1, 1, -1, 1, -1};

static bool Ok(const Map *m, int x, int z) { return x >= 0 && z >= 0 && x < m->navW && z < m->navH; }
static bool Free(const Map *m, int x, int z) { return Ok(m, x, z) && !m->navBlock[z * m->navW + x]; }
static Vector3 Center(const Map *m, int x, int z) { return V3(m->navX0 + (x + 0.5f) * NAV_CELL, 0, m->navZ0 + (z + 0.5f) * NAV_CELL); }

void Nav_Build(Map *m) {
    if (m->navBlock) return;
    m->navW = (int)ceilf(2.0f * m->bounds / NAV_CELL) + 1;
    m->navH = m->navW;
    m->navX0 = m->navZ0 = -m->bounds;
    size_t n = (size_t)m->navW * (size_t)m->navH;
    m->navBlock = (unsigned char *)calloc(n, 1);
    m->navDist = (int *)malloc(n * sizeof(int));
    m->navQueue = (int *)malloc(n * sizeof(int));
    for (int z = 0; z < m->navH; z++)
        for (int x = 0; x < m->navW; x++)
            m->navBlock[z * m->navW + x] = Map_Blocked(m, Center(m, x, z), 0.45f, 1.8f) ? 1 : 0;
}

void Nav_Free(Map *m) {
    free(m->navBlock); free(m->navDist); free(m->navQueue);
    m->navBlock = NULL; m->navDist = m->navQueue = NULL; m->navW = m->navH = 0;
}

static bool CellOf(const Map *m, Vector3 p, int *cx, int *cz) {
    *cx = (int)floorf((p.x - m->navX0) / NAV_CELL);
    *cz = (int)floorf((p.z - m->navZ0) / NAV_CELL);
    *cx = (int)Clamp((float)*cx, 0, (float)(m->navW - 1));
    *cz = (int)Clamp((float)*cz, 0, (float)(m->navH - 1));
    if (Free(m, *cx, *cz)) return true;
    for (int r = 1; r <= 8; r++) {                       /* celda libre mas cercana */
        float best = 1e9f; int bx = -1, bz = -1;
        for (int dz = -r; dz <= r; dz++)
            for (int dx = -r; dx <= r; dx++) {
                if (abs(dx) != r && abs(dz) != r) continue;
                if (!Free(m, *cx + dx, *cz + dz)) continue;
                float d = (float)(dx * dx + dz * dz);
                if (d < best) { best = d; bx = *cx + dx; bz = *cz + dz; }
            }
        if (bx >= 0) { *cx = bx; *cz = bz; return true; }
    }
    return false;
}

Vector3 Nav_Snap(Map *m, Vector3 p) {
    Nav_Build(m);
    int cx, cz;
    return CellOf(m, p, &cx, &cz) ? Center(m, cx, cz) : p;
}

static bool CanStep(const Map *m, int x, int z, int k) {
    int nx = x + DX[k], nz = z + DZ[k];
    if (!Free(m, nx, nz)) return false;
    if (k >= 4 && (!Free(m, x + DX[k], z) || !Free(m, x, z + DZ[k]))) return false;   /* sin cortar esquinas */
    return true;
}

bool Nav_Next(Map *m, Vector3 from, Vector3 to, Vector3 *out) {
    Nav_Build(m);
    int sx, sz, gx, gz;
    if (!CellOf(m, from, &sx, &sz) || !CellOf(m, to, &gx, &gz)) return false;
    if (Vector3Distance(from, to) < 1.5f || (sx == gx && sz == gz)) { *out = to; return true; }
    int W = m->navW, s = sz * W + sx, g = gz * W + gx;
    memset(m->navDist, 0xFF, (size_t)W * (size_t)m->navH * sizeof(int));     /* -1 */
    int head = 0, tail = 0;
    m->navQueue[tail++] = g; m->navDist[g] = 0;
    while (head < tail && m->navDist[s] < 0) {
        int c = m->navQueue[head++], cx = c % W, cz = c / W;
        for (int k = 0; k < 8; k++) {
            if (!CanStep(m, cx, cz, k)) continue;
            int n = (cz + DZ[k]) * W + cx + DX[k];
            if (m->navDist[n] >= 0) continue;
            m->navDist[n] = m->navDist[c] + 1;
            m->navQueue[tail++] = n;
        }
    }
    if (m->navDist[s] < 0) return false;                 /* sin camino */
    int cx = sx, cz = sz;
    for (int step = 0; step < 3 && (cx != gx || cz != gz); step++) {
        int cur = cz * W + cx;
        for (int k = 0; k < 8; k++) {
            if (!CanStep(m, cx, cz, k)) continue;
            int n = (cz + DZ[k]) * W + cx + DX[k];
            if (m->navDist[n] == m->navDist[cur] - 1) { cx += DX[k]; cz += DZ[k]; break; }
        }
    }
    *out = Center(m, cx, cz);
    return true;
}
