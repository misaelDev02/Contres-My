/* IA de los bots del modo competitivo. Cada bot (Enemy con team != 0) decide cada frame:
 *   1) ve a un rival?  -> lo encara, dispara (con precision/reaccion limitadas) y se mueve de lado
 *   2) vio uno hace poco -> va a donde lo vio
 *   3) si no -> objetivo de equipo: atacantes plantan, defensores guardan el sitio / retoman la bomba */
#include "match.h"
#include "nav.h"
#include "audio.h"
#include "fx.h"
#include "hud.h"

#define NOBODY (-2)

static float WrapAng(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }
static float Turn(float cur, float want, float step) { return cur + Clamp(WrapAng(want - cur), -step, step); }
static float Flat(Vector3 a, Vector3 b) { float dx = a.x - b.x, dz = a.z - b.z; return sqrtf(dx * dx + dz * dz); }
static Vector3 Eye(const Enemy *e) { return V3(e->pos.x, e->pos.y + 1.5f, e->pos.z); }
static Vector3 Chest(Vector3 p) { return V3(p.x, p.y + 1.1f, p.z); }

static bool LOS(const Map *map, Vector3 a, Vector3 b) {
    Vector3 d = Vector3Subtract(b, a);
    float L = Vector3Length(d);
    if (L < 0.01f) return true;
    return Map_RayDist(map, (Ray){a, Vector3Scale(d, 1.0f / L)}, L, NULL) >= L - 0.05f;
}

/* "target": -1 = jugador, >= 0 = indice de bot */
static bool TPos(const World *w, const Player *p, int t, Vector3 *pos) {
    if (t == ACTOR_PLAYER) { *pos = p->pos; return !p->dead; }
    if (t >= 0 && t < w->enemies.count) { *pos = w->enemies.list[t].pos; return w->enemies.list[t].alive; }
    return false;
}
static int TTeam(const Match *m, const World *w, int t) { return t == ACTOR_PLAYER ? m->playerTeam : w->enemies.list[t].team; }

static Vector3 Around(Map *map, Vector3 c, float rmin, float rmax) {
    float a = RandRange(0, 2 * PI), r = RandRange(rmin, rmax);
    return Nav_Snap(map, V3(c.x + cosf(a) * r, 0, c.z + sinf(a) * r));
}

/* ---------------- compras ---------------- */
static void Buy(Enemy *e) {
    BotState *b = &e->bot;
    if (b->wep && b->wep->slot == 1) return;                      /* ya trae arma larga */
    bool allowScope = Rand01() < 0.25f;
    const WeaponDef *cand[8]; int n = 0;
    for (int i = 0; i < Weapons_Count() && n < 8; i++) {
        const WeaponDef *d = Weapons_At(i);
        if (d->kind != WK_HITSCAN || d->price <= 0 || d->price > b->money) continue;
        if (d->scope && !allowScope) continue;
        if (b->wep && d->price <= b->wep->price) continue;
        cand[n++] = d;
    }
    if (!n) return;
    const WeaponDef *pick = cand[GetRandomValue(0, n - 1)];
    if (Rand01() < 0.65f) for (int k = 0; k < n; k++) if (cand[k]->price > pick->price) pick = cand[k];
    b->wep = pick; b->money -= pick->price;
}

void Bots_NewRound(Match *m, World *w) {
    Map *map = &w->map;
    for (int i = 0; i < w->enemies.count; i++) {
        Enemy *e = &w->enemies.list[i];
        BotState *b = &e->bot;
        Buy(e);
        if (e->team == TEAM_ATK) {
            int site = (b->slot == 4 && Rand01() < 0.4f) ? (m->atkSite + 1) % map->siteCount : m->atkSite;   /* el 5o a veces va al otro sitio */
            b->goal = Around(map, map->sites[site].pos, 0.0f, map->sites[site].r * 0.6f);
        } else {
            int site = b->slot < 2 ? 0 : (b->slot < 4 ? 1 : -1);                                             /* 2 en A, 2 en B, 1 en mid */
            b->goal = site >= 0 ? Around(map, map->sites[site].pos, 0.0f, map->sites[site].r * 0.8f) : Nav_Snap(map, V3(0, 0, 0));
        }
    }
}

/* ---------------- movimiento ---------------- */
static bool MoveDir(Enemy *e, const Map *map, Vector3 dir, float step) {
    bool moved = false;
    Vector3 np = e->pos; np.x += dir.x * step;
    if (!Map_Blocked(map, np, 0.4f, 1.8f)) { e->pos.x = np.x; moved = true; }
    np = e->pos; np.z += dir.z * step;
    if (!Map_Blocked(map, np, 0.4f, 1.8f)) { e->pos.z = np.z; moved = true; }
    return moved;
}

static void Follow(Enemy *e, Map *map, Vector3 goal, float speed, float dt) {
    BotState *b = &e->bot;
    if ((b->repath -= dt) <= 0) { b->repath = RandRange(0.25f, 0.45f); b->hasPath = Nav_Next(map, e->pos, goal, &b->wp); }
    if (!b->hasPath) return;
    Vector3 d = V3(b->wp.x - e->pos.x, 0, b->wp.z - e->pos.z);
    float L = sqrtf(d.x * d.x + d.z * d.z);
    if (L < 0.08f) return;
    d = V3(d.x / L, 0, d.z / L);
    if ((b->stuckT += dt) >= 0.6f) {                              /* anti-atasco: un empujon al azar */
        b->stuckT = 0;
        if (Flat(e->pos, b->prevPos) < 0.35f) { float a = RandRange(0, 2 * PI); b->jitter = 0.5f; b->jitterDir = V3(cosf(a), 0, sinf(a)); b->repath = 0; }
        b->prevPos = e->pos;
    }
    if (b->jitter > 0) { b->jitter -= dt; d = b->jitterDir; }
    b->moving = MoveDir(e, map, d, speed * dt);
    e->yaw = Turn(e->yaw, atan2f(d.x, -d.z), 8.0f * dt);
}

/* ---------------- combate ---------------- */
static void Acquire(Match *m, World *w, Player *p, int self, const GameConfig *cfg) {
    Enemy *e = &w->enemies.list[self];
    BotState *b = &e->bot;
    int best = NOBODY; float bd = 1e9f; Vector3 bp = V3(0, 0, 0);
    for (int t = ACTOR_PLAYER; t < w->enemies.count; t++) {
        if (t == self || TTeam(m, w, t) == e->team) continue;
        Vector3 tp;
        if (!TPos(w, p, t, &tp)) continue;
        float d = Flat(e->pos, tp);
        if (d > 45.0f || d >= bd) continue;
        float ang = fabsf(WrapAng(atan2f(tp.x - e->pos.x, -(tp.z - e->pos.z)) - e->yaw));
        if (ang > 1.35f && d > 4.0f && b->alert <= 0) continue;   /* campo de vision ~155 grados (360 si lo acaban de herir) */
        if (!LOS(&w->map, Eye(e), Chest(tp))) continue;
        best = t; bd = d; bp = tp;
    }
    if (best != b->target && best != NOBODY) b->react = RandRange(0.7f, 1.0f) * cfg->match.bot_react;
    b->target = best;
    if (best != NOBODY) {
        b->lastSeen = bp; b->seenT = 4.0f;
        if (best >= 0) w->enemies.list[best].bot.spotted = 1.5f;  /* el radar del equipo lo ve un rato */
    }
}

static void Hurt(World *w, Player *p, int self, int t, float dmg, const GameConfig *cfg) {
    BotState *a = &w->enemies.list[self].bot;
    if (t == ACTOR_PLAYER) {
        bool was = !p->dead;
        Player_Damage(p, dmg);
        if (was && p->dead) { a->money += cfg->match.kill_money; Hud_Push("Un bot te elimino"); }
    } else {
        Enemy *v = &w->enemies.list[t];
        if (!v->alive) return;
        v->hp -= dmg; v->flash = 0.18f; v->bot.alert = 2.0f; v->bot.lastAttacker = self;
        if (v->hp <= 0) {
            v->alive = false; a->money += cfg->match.kill_money;
            Fx_Burst(V3(v->pos.x, v->pos.y + 1.0f, v->pos.z), V3(0, 1, 0), (Color){170, 20, 20, 255}, 22, 4.0f, 0.07f);
        }
    }
}

static void Shoot(World *w, Player *p, int self, int t, Vector3 tp, float dist, const GameConfig *cfg) {
    Enemy *e = &w->enemies.list[self];
    BotState *b = &e->bot;
    const WeaponDef *wd = b->wep;
    b->shotCd = fmaxf(wd->rate, 0.12f) * (wd->scope ? RandRange(1.0f, 1.3f) : RandRange(1.3f, 2.6f));   /* rafagas "humanas" */
    e->atkAnim = 0.15f;
    float rng = fminf(wd->range, 60.0f);
    float acc = cfg->match.bot_accuracy * (1.0f - 0.55f * dist / rng) * (b->moving ? 0.8f : 1.0f) * (wd->scope ? 1.4f : 1.0f);
    bool hit = Rand01() < acc;
    Vector3 fwd = {sinf(e->yaw), 0, -cosf(e->yaw)};
    Vector3 muzzle = {e->pos.x + fwd.x * 0.7f, e->pos.y + 1.3f, e->pos.z + fwd.z * 0.7f};
    Vector3 aim = Chest(tp);
    Vector3 end = hit ? aim : Vector3Add(aim, V3(RandRange(-1.5f, 1.5f), RandRange(-1.0f, 0.5f), RandRange(-1.5f, 1.5f)));
    Fx_Tracer(muzzle, end, (Color){255, 140, 70, 255});
    Audio_Play(wd->sfx_fire[0] ? wd->sfx_fire : "shot_pistol", Clamp(1.0f - Flat(e->pos, p->pos) / 45.0f, 0.05f, 0.6f), 1.0f);
    if (!hit) return;
    float dmg = wd->damage * (Rand01() < 0.12f ? wd->headshot_mult : 1.0f);
    if (wd->pellets > 1) dmg = wd->damage * wd->pellets * 0.5f * Clamp(1.0f - dist / 20.0f, 0.2f, 1.0f);
    Hurt(w, p, self, t, dmg, cfg);
}

/* ---------------- objetivo de equipo ---------------- */
static void Objective(Match *m, World *w, int self, float dt) {
    Enemy *e = &w->enemies.list[self];
    BotState *b = &e->bot;
    Map *map = &w->map;
    float speed = e->def->speed;
    Vector3 goal = b->goal;
    float arrive = 1.8f;
    bool plantSpot = false;

    if (e->team == TEAM_ATK) {
        if (m->planted) {
            if (!b->postPlant) { b->postPlant = true; b->goal = Around(map, m->bombPos, 3.0f, 8.0f); }
            goal = b->goal;
        } else plantSpot = true;
    } else if (m->planted) { goal = m->bombPos; arrive = 1.6f; }

    if (Flat(e->pos, goal) > arrive) { Follow(e, map, goal, speed, dt); return; }
    if (plantSpot) {
        for (int i = 0; i < map->siteCount; i++)
            if (Flat(e->pos, map->sites[i].pos) < map->sites[i].r) { b->use = true; break; }   /* Match elige quien planta */
    } else if (e->team == TEAM_DEF && m->planted) b->use = true;                                /* desactivar */
    e->yaw = Turn(e->yaw, atan2f(-e->pos.x, e->pos.z), 2.0f * dt);                              /* en el punto: vigila hacia el centro */
}

static void UpdateBot(Match *m, World *w, Player *p, int self, const GameConfig *cfg, float dt) {
    Enemy *e = &w->enemies.list[self];
    BotState *b = &e->bot;
    Map *map = &w->map;
    float speed = e->def->speed;
    b->use = b->moving = false;
    b->react -= dt; b->shotCd -= dt; b->alert -= dt; b->seenT -= dt; b->spotted -= dt; b->think -= dt;
    if (e->flash > 0) e->flash -= dt;
    if (e->atkAnim > 0) e->atkAnim -= dt;

    if (b->think <= 0) { b->think = 0.2f; Acquire(m, w, p, self, cfg); }
    Vector3 tp = V3(0, 0, 0);
    if (b->target != NOBODY && !TPos(w, p, b->target, &tp)) b->target = NOBODY;

    if (b->target != NOBODY) {
        float dx = tp.x - e->pos.x, dz = tp.z - e->pos.z, dist = fmaxf(sqrtf(dx * dx + dz * dz), 0.01f);
        const WeaponDef *wd = b->wep;
        float rng = wd ? fminf(wd->range, 60.0f) : 30.0f;
        Vector3 n = V3(dx / dist, 0, dz / dist);
        if ((b->strafeT -= dt) <= 0) { b->strafeT = RandRange(0.5f, 1.4f); b->strafeDir = Rand01() < 0.5f ? -1.0f : 1.0f; }
        if (dist > 14.0f && (e->team == TEAM_ATK || m->planted)) Objective(m, w, self, dt);          /* siguen avanzando mientras disparan */
        else if (dist > rng * 0.7f) Follow(e, map, tp, speed * 0.85f, dt);
        else if (dist < 5.0f) b->moving = MoveDir(e, map, Vector3Negate(n), speed * 0.6f * dt);
        else b->moving = MoveDir(e, map, V3(n.z * b->strafeDir, 0, -n.x * b->strafeDir), speed * 0.45f * dt);
        e->yaw = Turn(e->yaw, atan2f(dx, -dz), 9.0f * dt);
        if (wd && wd->kind == WK_HITSCAN && b->react <= 0 && b->shotCd <= 0 && dist < rng && LOS(map, Eye(e), Chest(tp)))
            Shoot(w, p, self, b->target, tp, dist, cfg);
    } else if (b->seenT > 0 && Flat(e->pos, b->lastSeen) > 2.0f) {
        Follow(e, map, b->lastSeen, speed, dt);                                                      /* investiga donde lo vio */
    } else Objective(m, w, self, dt);

    if (b->moving) e->walk += dt * 8.0f; else e->walk *= 0.9f;
}

void Bots_Update(Match *m, World *w, Player *p, const GameConfig *cfg, float dt) {
    for (int i = 0; i < w->enemies.count; i++)
        if (w->enemies.list[i].alive) UpdateBot(m, w, p, i, cfg, dt);
}
