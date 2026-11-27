#ifndef MAP_H
#define MAP_H
/* Mapas data-driven: data/maps/<nombre>.map. Ver README para el formato. */
#include "util.h"

#define MAP_MAX_SPAWNS 32
#define MAP_MAX_TEAM 8
#define MAP_MAX_SITES 4

typedef struct { BoundingBox box; Color col; } Solid;   /* col.a == 0 -> colision invisible (cbox) */

#define MESH_MAX_MATS 8
typedef struct { Vector3 v[3]; unsigned char mat; } MeshTri;

typedef struct Map {
    char name[48];
    Solid *solids; int solidCount, solidCap;
    Vector3 playerSpawn; float playerYaw;            /* yaw en radianes */
    Vector3 spawns[MAP_MAX_SPAWNS]; int spawnCount;  /* spawns de enemigos */
    Vector3 atkSpawns[MAP_MAX_TEAM], defSpawns[MAP_MAX_TEAM]; int atkCount, defCount;
    struct { char name[8]; Vector3 pos; float r; } sites[MAP_MAX_SITES]; int siteCount;
    unsigned char *navBlock; int *navDist, *navQueue; int navW, navH; float navX0, navZ0;   /* nav.c */
    Color sky, floorCol;
    float fogNear, fogFar, bounds;
    /* malla visual horneada (.msh, ver tools/glb2map.py) */
    MeshTri *tris; int triCount;
    char meshMatNames[MESH_MAX_MATS][24]; Color meshMatCols[MESH_MAX_MATS]; int meshMatCount;
} Map;

bool  Map_Load(Map *m, const char *path);
void  Map_Free(Map *m);
void  Map_Draw(const Map *m);

/* Colision (AABB vs cilindro simplificado) */
bool  Map_Blocked(const Map *m, Vector3 p, float r, float h);
float Map_GroundAt(const Map *m, Vector3 p, float r, float maxTop);
/* Distancia al primer impacto con mapa (solidos + suelo); maxDist si no hay. */
float Map_RayDist(const Map *m, Ray ray, float maxDist, Vector3 *normalOut);
#endif