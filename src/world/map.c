#include "map.h"
#include "nav.h"
#include "renderer.h"
#include "rlgl.h"
#include <ctype.h>

typedef struct { char name[24]; Color col; } MapMat;

static void AddSolid(Map *m, BoundingBox b, Color c) {
    if (m->solidCount == m->solidCap) {
        m->solidCap = m->solidCap ? m->solidCap * 2 : 64;
        m->solids = (Solid *)realloc(m->solids, sizeof(Solid) * (size_t)m->solidCap);
    }
    m->solids[m->solidCount++] = (Solid){b, c};
}

static int Tokenize(char *line, char **tok, int max) {
    int n = 0;
    char *p = line;
    while (*p && n < max) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p || *p == '#') break;
        tok[n++] = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        if (*p) *p++ = 0;
    }
    return n;
}

static Color FindMat(const MapMat *mats, int n, const char *name) {
    for (int i = 0; i < n; i++) if (!strcmp(mats[i].name, name)) return mats[i].col;
    TraceLog(LOG_WARNING, "MAP: material desconocido '%s'", name);
    return (Color){200, 0, 200, 255};
}

/* Carga un .msh (formato CSM1): "CSM1", u32 nMats, nMats*24 bytes de nombre, u32 nTris,
 * y por triangulo 9 floats + u8 material + 3 de relleno (40 bytes). */
static bool LoadMesh(Map *m, const char *path) {
    int size = 0;
    unsigned char *d = LoadFileData(path, &size);
    if (!d) { TraceLog(LOG_ERROR, "MAP: no se pudo leer la malla '%s'", path); return false; }
    bool ok = false;
    unsigned nm = 0, nt = 0;
    if (size >= 12 && !memcmp(d, "CSM1", 4)) {
        memcpy(&nm, d + 4, 4);
        if (nm >= 1 && nm <= MESH_MAX_MATS && size >= (int)(12 + nm * 24)) {
            memcpy(&nt, d + 8 + nm * 24, 4);
            ok = (long long)size >= 12LL + nm * 24 + (long long)nt * 40;
        }
    }
    if (!ok) { TraceLog(LOG_ERROR, "MAP: malla invalida '%s'", path); UnloadFileData(d); return false; }
    for (unsigned i = 0; i < nm; i++) { memcpy(m->meshMatNames[i], d + 8 + i * 24, 23); m->meshMatNames[i][23] = 0; }
    m->meshMatCount = (int)nm;
    free(m->tris);
    m->tris = (MeshTri *)malloc(sizeof(MeshTri) * (nt ? nt : 1));
    const unsigned char *p = d + 12 + nm * 24;
    for (unsigned i = 0; i < nt; i++, p += 40) {
        float f[9]; memcpy(f, p, sizeof f);
        for (int k = 0; k < 3; k++) m->tris[i].v[k] = (Vector3){f[k * 3], f[k * 3 + 1], f[k * 3 + 2]};
        m->tris[i].mat = p[36] < nm ? p[36] : 0;
    }
    m->triCount = (int)nt;
    UnloadFileData(d);
    return true;
}

bool Map_Load(Map *m, const char *path) {
    Map_Free(m);
    memset(m, 0, sizeof *m);
    StrCopy(m->name, sizeof m->name, "Mapa");
    m->sky = (Color){135, 189, 235, 255}; m->floorCol = (Color){214, 190, 140, 255};
    m->fogNear = 30; m->fogFar = 80; m->bounds = 28;

    char *text = LoadFileText(path);
    if (!text) { TraceLog(LOG_ERROR, "MAP: no se pudo leer '%s'", path); return false; }

    MapMat mats[32]; int matCount = 0;
    char *p = text;
    while (*p) {
        char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        char line[256];
        size_t cp = len < sizeof line - 1 ? len : sizeof line - 1;
        memcpy(line, p, cp); line[cp] = 0;
        p = nl ? nl + 1 : p + len;

        char *t[16];
        int n = Tokenize(line, t, 16);
        if (n == 0) continue;

        if (!strcmp(t[0], "name") && n >= 2) {
            m->name[0] = 0;
            for (int i = 1; i < n; i++) {
                strncat(m->name, t[i], sizeof m->name - strlen(m->name) - 1);
                if (i + 1 < n) strncat(m->name, " ", sizeof m->name - strlen(m->name) - 1);
            }
        } else if (!strcmp(t[0], "sky") && n >= 4) {
            m->sky = (Color){(unsigned char)atoi(t[1]), (unsigned char)atoi(t[2]), (unsigned char)atoi(t[3]), 255};
        } else if (!strcmp(t[0], "floor") && n >= 4) {
            m->floorCol = (Color){(unsigned char)atoi(t[1]), (unsigned char)atoi(t[2]), (unsigned char)atoi(t[3]), 255};
        } else if (!strcmp(t[0], "fog") && n >= 3) {
            m->fogNear = (float)atof(t[1]); m->fogFar = (float)atof(t[2]);
        } else if (!strcmp(t[0], "bounds") && n >= 2) {
            m->bounds = (float)atof(t[1]);
        } else if (!strcmp(t[0], "player") && n >= 4) {
            m->playerSpawn = V3((float)atof(t[1]), 0, (float)atof(t[2]));
            m->playerYaw = (float)atof(t[3]) * DEG2RAD;
        } else if (!strcmp(t[0], "spawn") && n >= 3) {
            if (m->spawnCount < MAP_MAX_SPAWNS) m->spawns[m->spawnCount++] = V3((float)atof(t[1]), 0, (float)atof(t[2]));
        } else if (!strcmp(t[0], "tspawn") && n >= 3) {
            if (m->atkCount < MAP_MAX_TEAM) m->atkSpawns[m->atkCount++] = V3((float)atof(t[1]), 0, (float)atof(t[2]));
        } else if (!strcmp(t[0], "dspawn") && n >= 3) {
            if (m->defCount < MAP_MAX_TEAM) m->defSpawns[m->defCount++] = V3((float)atof(t[1]), 0, (float)atof(t[2]));
        } else if (!strcmp(t[0], "site") && n >= 5) {
            if (m->siteCount < MAP_MAX_SITES) {
                StrCopy(m->sites[m->siteCount].name, sizeof m->sites[0].name, t[1]);
                m->sites[m->siteCount].pos = V3((float)atof(t[2]), 0, (float)atof(t[3]));
                m->sites[m->siteCount].r = (float)atof(t[4]);
                m->siteCount++;
            }
        } else if (!strcmp(t[0], "mat") && n >= 5) {
            if (matCount < 32) {
                StrCopy(mats[matCount].name, sizeof mats[0].name, t[1]);
                mats[matCount].col = (Color){(unsigned char)atoi(t[2]), (unsigned char)atoi(t[3]), (unsigned char)atoi(t[4]), 255};
                matCount++;
            }
        } else if (!strcmp(t[0], "box") && n >= 8) {
            float cx = (float)atof(t[2]), by = (float)atof(t[3]), cz = (float)atof(t[4]);
            float sx = (float)atof(t[5]), sy = (float)atof(t[6]), sz = (float)atof(t[7]);
            BoundingBox b = {{cx - sx / 2, by, cz - sz / 2}, {cx + sx / 2, by + sy, cz + sz / 2}};
            AddSolid(m, b, FindMat(mats, matCount, t[1]));
        } else if (!strcmp(t[0], "cbox") && n >= 7) {   /* colision invisible: cbox cx baseY cz sx sy sz */
            float cx = (float)atof(t[1]), by = (float)atof(t[2]), cz = (float)atof(t[3]);
            float sx = (float)atof(t[4]), sy = (float)atof(t[5]), sz = (float)atof(t[6]);
            AddSolid(m, (BoundingBox){{cx - sx / 2, by, cz - sz / 2}, {cx + sx / 2, by + sy, cz + sz / 2}}, (Color){0, 0, 0, 0});
        } else if (!strcmp(t[0], "model") && n >= 2) {  /* model archivo.msh (relativo a la carpeta del .map) */
            char dir[256]; snprintf(dir, sizeof dir, "%s", GetDirectoryPath(path));
            LoadMesh(m, TextFormat("%s/%s", dir, t[1]));
        } else if (!strcmp(t[0], "row") && n >= 11) {
            float cx = (float)atof(t[2]), by = (float)atof(t[3]), cz = (float)atof(t[4]);
            float sx = (float)atof(t[5]), sy = (float)atof(t[6]), sz = (float)atof(t[7]);
            int count = atoi(t[8]); float dx = (float)atof(t[9]), dz = (float)atof(t[10]);
            Color c = FindMat(mats, matCount, t[1]);
            for (int i = 0; i < count; i++) {
                float x = cx + dx * i, z = cz + dz * i;
                AddSolid(m, (BoundingBox){{x - sx / 2, by, z - sz / 2}, {x + sx / 2, by + sy, z + sz / 2}}, c);
            }
        } else {
            TraceLog(LOG_WARNING, "MAP: comando desconocido '%s' en %s", t[0], path);
        }
    }
    UnloadFileText(text);
    for (int i = 0; i < m->meshMatCount; i++) m->meshMatCols[i] = FindMat(mats, matCount, m->meshMatNames[i]);
    TraceLog(LOG_INFO, "MAP: '%s' cargado (%d solidos, %d tris, %d spawns)", m->name, m->solidCount, m->triCount, m->spawnCount);
    return true;
}

void Map_Free(Map *m) {
    Nav_Free(m);
    free(m->solids); m->solids = NULL; m->solidCount = m->solidCap = 0;
    free(m->tris); m->tris = NULL; m->triCount = 0;
}

void Map_Draw(const Map *m) {
    DrawPlane((Vector3){0, 0, 0}, (Vector2){300, 300}, m->floorCol);

    for (int i = 0; i < m->solidCount; i++) {
        if (m->solids[i].col.a == 0) continue;           /* cbox: solo colision */
        BoundingBox b = m->solids[i].box;
        Vector3 c = {(b.min.x + b.max.x) / 2, (b.min.y + b.max.y) / 2, (b.min.z + b.max.z) / 2};
        DrawCube(c, b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z, m->solids[i].col);
    }

    if (m->siteCount > 0 && !Renderer_InkMode()) {            /* zonas de bomba: disco + haz de luz */
        for (int i = 0; i < m->siteCount; i++) {
            Color c = i == 0 ? (Color){255, 90, 60, 70} : (Color){60, 180, 255, 70};
            DrawCylinder(V3(m->sites[i].pos.x, 0.03f, m->sites[i].pos.z), m->sites[i].r, m->sites[i].r, 0.02f, 32, c);
            c.a = 28;
            DrawCylinder(V3(m->sites[i].pos.x, 0.0f, m->sites[i].pos.z), 0.35f, 0.35f, 9.0f, 10, c);
        }
    }

    if (m->triCount > 0) {
        /* sin culling: el shader orienta la normal hacia la camara, asi que da igual el winding del modelo */
        rlDrawRenderBatchActive();
        rlDisableBackfaceCulling();
        for (int i = 0; i < m->triCount; i++) {
            const MeshTri *t = &m->tris[i];
            DrawTriangle3D(t->v[0], t->v[1], t->v[2], m->meshMatCols[t->mat]);
        }
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
    }
}

bool Map_Blocked(const Map *m, Vector3 p, float r, float h) {
    for (int i = 0; i < m->solidCount; i++) {
        BoundingBox b = m->solids[i].box;
        if (p.y + h <= b.min.y) continue;
        if (p.y >= b.max.y - 0.05f) continue;
        if (p.x + r > b.min.x && p.x - r < b.max.x && p.z + r > b.min.z && p.z - r < b.max.z) return true;
    }
    return false;
}

float Map_GroundAt(const Map *m, Vector3 p, float r, float maxTop) {
    float g = 0.0f;
    for (int i = 0; i < m->solidCount; i++) {
        BoundingBox b = m->solids[i].box;
        if (p.x + r > b.min.x && p.x - r < b.max.x && p.z + r > b.min.z && p.z - r < b.max.z)
            if (b.max.y <= maxTop && b.max.y > g) g = b.max.y;
    }
    return g;
}

float Map_RayDist(const Map *m, Ray ray, float maxDist, Vector3 *normalOut) {
    float best = maxDist;
    Vector3 n = {0, 1, 0};
    for (int i = 0; i < m->solidCount; i++) {
        RayCollision rc = GetRayCollisionBox(ray, m->solids[i].box);
        if (rc.hit && rc.distance < best) { best = rc.distance; n = rc.normal; }
    }
    if (ray.direction.y < -1e-5f) {
        float t = -ray.position.y / ray.direction.y;
        if (t > 0 && t < best) { best = t; n = (Vector3){0, 1, 0}; }
    }
    if (normalOut) *normalOut = n;
    return best;
}