#ifndef ENEMY_H
#define ENEMY_H
/* Enemigos data-driven (data/enemies.cfg). El comportamiento se elige con
 * `ai=` entre las funciones registradas en enemy.c (melee, ranged). Para un
 * comportamiento nuevo: agrega un valor a AiKind y su funcion AI_Xxx. */
#include "util.h"
#include "map.h"
#include "config.h"
#include "weapon.h"

struct World;
struct Player;

typedef enum { AI_MELEE, AI_RANGED, AI_BOT } AiKind;

typedef struct BotState {
    const WeaponDef *wep;
    int money, slot, target, lastAttacker;     /* target: -1 jugador, -2 nadie, >=0 indice de enemigo */
    Vector3 goal, wp, lastSeen, jitterDir, prevPos;
    float repath, think, react, shotCd, strafeT, strafeDir, spotted, alert, seenT, jitter, stuckT;
    bool use, moving, hasPath, postPlant, wasAlive;
} BotState;

static inline Color TeamColor(int team) { return team == 1 ? (Color){230, 110, 60, 255} : (Color){70, 140, 230, 255}; }

typedef struct EnemyDef {
    char id[32], name[32];
    AiKind ai;
    float hp, speed, damage, attack_range, attack_rate, preferred_range, accuracy, scale, headshot_mult;
    Color shirt, pants, skin, band;
    bool armed;
} EnemyDef;

typedef struct Enemy {
    const EnemyDef *def;
    Vector3 pos, knock;
    float hp, yaw;
    bool alive;
    float respawn, atkCd, atkAnim, flash, walk, strafeT, strafeDir;
    int team; /* 0 = modo normal, 1 = atacantes, 2 = defensores */
    BotState bot;
} Enemy;

#define MAX_ENEMIES 24
typedef struct EnemySystem {
    Enemy list[MAX_ENEMIES];
    int count;
    struct { const EnemyDef *def; int weight; } mix[8];
    int mixCount, mixTotal;
    float respawnDelay;
} EnemySystem;

int  Enemies_LoadDefs(const char *path);
const EnemyDef *Enemies_FindDef(const char *id);
void Enemies_Reset(EnemySystem *es, const Map *map, const GameConfig *cfg, Vector3 playerPos);
void Enemies_Update(EnemySystem *es, struct World *w, struct Player *p, float dt);
void Enemies_Draw(const EnemySystem *es);
BoundingBox Enemy_BodyBox(const Enemy *e);
BoundingBox Enemy_HeadBox(const Enemy *e);
#endif
