#ifndef COMBAT_H
#define COMBAT_H
/* Resolucion de impactos: balas (hitscan) y melee. Las armas no conocen a
 * los enemigos; solo piden a Combat que resuelva el golpe. */
#include "util.h"
#include "weapon.h"
#include "world.h"
#include "player.h"

typedef struct {
    bool hit, isEnemy, head;
    Enemy *enemy;
    float dist;
    Vector3 point, normal;
} TraceHit;

TraceHit Combat_Trace(World *w, Ray ray, float maxDist);
void Combat_FireBullet(World *w, Player *p, const WeaponDef *d, Vector3 origin, Vector3 dir);
bool Combat_Melee(World *w, Player *p, const WeaponDef *d, int mode);
void Combat_DamageEnemy(World *w, Player *p, Enemy *e, float dmg, bool head, Vector3 knockDir);
#endif
