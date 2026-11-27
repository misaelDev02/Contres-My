#ifndef WEAPON_H
#define WEAPON_H
/* Sistema de armas.
 *  - WeaponDef : estadisticas (cargadas de data/weapons.cfg). Agregar un arma = agregar una seccion.
 *  - Arsenal   : inventario + maquina de estados (equipar, disparar, recargar, inspeccionar).
 *  - El modelo 3D se elige por nombre (campo `model`) en viewmodels.c. */
#include "util.h"

struct Player;
struct World;

typedef enum { WK_MELEE, WK_HITSCAN } WeaponKind;

typedef struct WeaponDef {
    char id[32], name[32], model[32];
    char sfx_fire[32], sfx_alt[32], sfx_reload[32], sfx_hit[32];
    int slot, price;
    WeaponKind kind;
    bool automatic, tracer, muzzle, scope, pump;
    /* dano / alcance (melee usa *_alt para el stab) */
    float damage, damage_alt, range, range_alt, cone, cone_alt;
    float rate, rate_alt, hit_delay;          /* seg entre disparos / duracion del ataque */
    int mag, reserve;
    float reload_time, equip_time;
    /* punteria (en radianes, convertidas al cargar) */
    float spread, spread_unscoped, spread_move, spread_air, spread_shot, spread_max;
    /* retroceso (radianes) */
    float recoil_pitch, recoil_yaw, recoil_recover;
    int pellets;
    float headshot_mult, move_mult;
    float zoom_fov1, zoom_fov2;
} WeaponDef;

/* ---- registro ---- */
int Weapons_Load(const char *path);
int Weapons_Count(void);
const WeaponDef *Weapons_At(int index);
const WeaponDef *Weapons_Find(const char *id);

/* ---- arsenal ---- */
#define ARSENAL_MAX 8
typedef enum { PH_READY, PH_ATTACK, PH_RELOAD, PH_EQUIP, PH_INSPECT } WeaponPhase;
typedef struct { const WeaponDef *def; int mag, reserve; } WeaponItem;

typedef struct Arsenal {
    WeaponItem items[ARSENAL_MAX];
    int count, current;
    WeaponPhase phase;
    float t, dur;           /* progreso de la fase actual */
    int mode;               /* melee: 1 slash, 2 stab */
    bool hitDone;
    float cooldown, heat, kick;
    int shots;
    int scopeZoom, rezoom;  /* mira telescopica: 0=normal, 1=zoom1, 2=zoom2 */
} Arsenal;

void Arsenal_Init(Arsenal *a);
bool Arsenal_Give(Arsenal *a, const WeaponDef *def);
bool Arsenal_EquipOrReplace(Arsenal *a, const WeaponDef *def);
void Arsenal_Select(Arsenal *a, int index);
void Arsenal_ClearScope(Arsenal *a);
void Arsenal_Update(Arsenal *a, struct Player *p, struct World *w, float dt);
void Arsenal_DrawView(const Arsenal *a, const struct Player *p);
const WeaponDef *Arsenal_Current(const Arsenal *a);
WeaponItem *Arsenal_CurrentItem(Arsenal *a);
float Arsenal_Inaccuracy(const Arsenal *a, const struct Player *p);  /* radianes */
#endif