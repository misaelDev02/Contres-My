#include "combat.h"
#include "audio.h"
#include "fx.h"
#include "hud.h"

static bool Friendly(const World *w, const Enemy *e) { return w->playerTeam && e->team == w->playerTeam; }

TraceHit Combat_Trace(World *w, Ray ray, float maxDist) {
    TraceHit h;
    memset(&h, 0, sizeof h);
    Vector3 n;
    h.dist = Map_RayDist(&w->map, ray, maxDist, &n);
    h.normal = n;
    h.hit = h.dist < maxDist;

    EnemySystem *es = &w->enemies;
    for (int i = 0; i < es->count; i++) {
        Enemy *e = &es->list[i];
        if (!e->alive || Friendly(w, e)) continue;
        RayCollision rh = GetRayCollisionBox(ray, Enemy_HeadBox(e));
        RayCollision rb = GetRayCollisionBox(ray, Enemy_BodyBox(e));
        bool head = rh.hit && (!rb.hit || rh.distance <= rb.distance + 0.3f);
        RayCollision rc = head ? rh : rb;
        if (!(head || rb.hit)) continue;
        if (rc.distance < h.dist) {
            h.dist = rc.distance; h.hit = true; h.isEnemy = true; h.enemy = e; h.head = head; h.normal = rc.normal;
        }
    }
    h.point = Vector3Add(ray.position, Vector3Scale(ray.direction, h.dist));
    return h;
}

void Combat_DamageEnemy(World *w, Player *p, Enemy *e, float dmg, bool head, Vector3 knockDir) {
    e->hp -= dmg;
    e->flash = 0.18f;
    e->bot.lastAttacker = -1;
    e->bot.alert = 2.0f;
    p->hitmarker = head ? 0.30f : 0.22f;
    p->hitHead = head;
    e->knock = Vector3Scale(knockDir, head ? 2.0f : 4.0f);
    Audio_Play("tick", 0.5f, head ? 1.4f : 1.0f);
    if (e->hp <= 0) {
        e->alive = false;
        e->respawn = w->enemies.respawnDelay;
        p->kills++;
        Hud_Push(TextFormat("Eliminaste a %s%s", e->def->name, head ? "  [HEADSHOT]" : ""));
        Fx_Burst(V3(e->pos.x, e->pos.y + 1.0f, e->pos.z), V3(0, 1, 0), (Color){170, 20, 20, 255}, 22, 4.0f, 0.07f);
    }
}

void Combat_FireBullet(World *w, Player *p, const WeaponDef *d, Vector3 origin, Vector3 dir) {
    TraceHit h = Combat_Trace(w, (Ray){origin, dir}, d->range);
    Vector3 end = h.hit ? h.point : Vector3Add(origin, Vector3Scale(dir, d->range));
    if (d->tracer) {
        Vector3 right = {cosf(p->yaw), 0, sinf(p->yaw)};
        Vector3 from = Vector3Add(origin, Vector3Add(Vector3Scale(dir, 0.9f), Vector3Add(Vector3Scale(right, 0.16f), V3(0, -0.14f, 0))));
        Fx_Tracer(from, end, (Color){255, 225, 140, 255});
    }
    if (!h.hit) return;
    if (h.isEnemy) {
        float dmg = d->damage * (h.head ? d->headshot_mult : 1.0f);
        Vector3 away = Vector3Normalize(V3(dir.x, 0, dir.z));
        Fx_Burst(h.point, h.normal, (Color){170, 20, 20, 255}, h.head ? 10 : 6, 3.0f, 0.05f);
        Combat_DamageEnemy(w, p, h.enemy, dmg, h.head, away);
    } else {
        Fx_Burst(h.point, h.normal, (Color){210, 190, 150, 255}, 6, 2.5f, 0.045f);
    }
}

bool Combat_Melee(World *w, Player *p, const WeaponDef *d, int mode) {
    float reach = mode == 1 ? d->range : d->range_alt;
    float cone = mode == 1 ? d->cone : d->cone_alt;
    float dmg = mode == 1 ? d->damage : d->damage_alt;
    Vector3 eye = Player_Eye(p), fwd = Player_Look(p);

    Enemy *best = NULL; float bestD = 1e9f;
    for (int i = 0; i < w->enemies.count; i++) {
        Enemy *e = &w->enemies.list[i];
        if (!e->alive || Friendly(w, e)) continue;
        Vector3 c = V3(e->pos.x, e->pos.y + 1.0f * e->def->scale, e->pos.z);
        Vector3 to = Vector3Subtract(c, eye);
        float dist = Vector3Length(to);
        if (dist > reach + 0.4f * e->def->scale || dist < 0.001f) continue;
        Vector3 dir = Vector3Scale(to, 1.0f / dist);
        if (Vector3DotProduct(dir, fwd) < cone) continue;
        if (Map_RayDist(&w->map, (Ray){eye, dir}, dist, NULL) < dist - 0.05f) continue;   /* pared en medio */
        if (dist < bestD) { bestD = dist; best = e; }
    }
    if (!best) return false;

    Vector3 away = Vector3Normalize(V3(best->pos.x - p->pos.x, 0, best->pos.z - p->pos.z));
    /* puñalada por la espalda: el enemigo mira en la misma direccion que nosotros */
    Vector3 ef = {sinf(best->yaw), 0, -cosf(best->yaw)};
    bool back = mode == 2 && Vector3DotProduct(ef, away) > 0.5f;
    if (back) { dmg *= 3.0f; Hud_Push("BACKSTAB!"); }
    Audio_Play(d->sfx_hit, 0.8f, 1.0f);
    Fx_Burst(V3(best->pos.x, best->pos.y + 1.1f, best->pos.z), V3(-away.x, 0.3f, -away.z), (Color){170, 20, 20, 255}, 8, 3.0f, 0.05f);
    Combat_DamageEnemy(w, p, best, dmg, false, Vector3Scale(away, mode == 1 ? 1.5f : 1.0f));
    return true;
}
