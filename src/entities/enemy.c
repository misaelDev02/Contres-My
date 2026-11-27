#include "enemy.h"
#include "ini.h"
#include "audio.h"
#include "fx.h"
#include "player.h"
#include "world.h"
#include "rlgl.h"
#include "renderer.h"

/* ================= registro de definiciones ================= */
#define MAX_DEFS 16
static EnemyDef defs[MAX_DEFS];
static int defCount = 0;

int Enemies_LoadDefs(const char *path) {
    Ini ini;
    defCount = 0;
    if (!Ini_Load(&ini, path)) return 0;
    for (int i = 0; i < ini.count && defCount < MAX_DEFS; i++) {
        const IniSection *s = &ini.sections[i];
        EnemyDef *d = &defs[defCount++];
        memset(d, 0, sizeof *d);
        StrCopy(d->id, sizeof d->id, s->name);
        Ini_CopyStr(s, "name", d->name, sizeof d->name, s->name);
        { const char *ai = Ini_Str(s, "ai", "melee");
          d->ai = !strcmp(ai, "ranged") ? AI_RANGED : !strcmp(ai, "bot") ? AI_BOT : AI_MELEE; }
        d->hp = Ini_Float(s, "hp", 100);
        d->speed = Ini_Float(s, "speed", 3.0f);
        d->damage = Ini_Float(s, "damage", 10);
        d->attack_range = Ini_Float(s, "attack_range", 1.7f);
        d->attack_rate = Ini_Float(s, "attack_rate", 0.9f);
        d->preferred_range = Ini_Float(s, "preferred_range", 8.0f);
        d->accuracy = Ini_Float(s, "accuracy", 0.4f);
        d->scale = Ini_Float(s, "scale", 1.0f);
        d->headshot_mult = Ini_Float(s, "headshot_mult", 1.0f);
        d->armed = Ini_Bool(s, "armed", false);
        d->shirt = Ini_Color(s, "shirt", (Color){150, 50, 40, 255});
        d->pants = Ini_Color(s, "pants", (Color){70, 60, 48, 255});
        d->skin = Ini_Color(s, "skin", (Color){214, 168, 130, 255});
        d->band = Ini_Color(s, "band", (Color){30, 30, 30, 255});
    }
    Ini_Free(&ini);
    TraceLog(LOG_INFO, "ENEMIES: %d tipos cargados", defCount);
    return defCount;
}

const EnemyDef *Enemies_FindDef(const char *id) {
    for (int i = 0; i < defCount; i++) if (!strcmp(defs[i].id, id)) return &defs[i];
    return NULL;
}

/* ================= hitboxes ================= */
BoundingBox Enemy_BodyBox(const Enemy *e) {
    float s = e->def->scale;
    return (BoundingBox){{e->pos.x - 0.40f * s, e->pos.y, e->pos.z - 0.24f * s},
                         {e->pos.x + 0.40f * s, e->pos.y + 1.52f * s, e->pos.z + 0.24f * s}};
}
BoundingBox Enemy_HeadBox(const Enemy *e) {
    float s = e->def->scale;
    return (BoundingBox){{e->pos.x - 0.17f * s, e->pos.y + 1.52f * s, e->pos.z - 0.17f * s},
                         {e->pos.x + 0.17f * s, e->pos.y + 1.88f * s, e->pos.z + 0.17f * s}};
}

/* ================= spawn / director ================= */
static const EnemyDef *PickDef(const EnemySystem *es) {
    if (es->mixTotal <= 0) return NULL;
    int r = GetRandomValue(1, es->mixTotal);
    for (int i = 0; i < es->mixCount; i++) { r -= es->mix[i].weight; if (r <= 0) return es->mix[i].def; }
    return es->mix[0].def;
}

static void Spawn(EnemySystem *es, Enemy *e, const Map *m, Vector3 pp) {
    memset(e, 0, sizeof *e);
    e->def = PickDef(es);
    if (!e->def) { e->alive = false; e->respawn = 999.0f; return; }
    Vector3 s = V3(0, 0, 0);
    for (int tries = 0; tries < 16; tries++) {
        s = m->spawnCount ? m->spawns[GetRandomValue(0, m->spawnCount - 1)]
                          : V3(RandRange(-m->bounds, m->bounds), 0, RandRange(-m->bounds, m->bounds));
        float dx = s.x - pp.x, dz = s.z - pp.z;
        if (sqrtf(dx * dx + dz * dz) > 14.0f && !Map_Blocked(m, s, 0.4f * e->def->scale, 1.8f)) break;
    }
    e->pos = s; e->hp = e->def->hp; e->alive = true; e->atkCd = 1.2f;
}

void Enemies_Reset(EnemySystem *es, const Map *map, const GameConfig *cfg, Vector3 playerPos) {
    memset(es, 0, sizeof *es);
    es->respawnDelay = cfg->game.respawn_delay;
    char buf[96];
    StrCopy(buf, sizeof buf, cfg->game.enemy_mix);
    for (char *tok = strtok(buf, ", "); tok && es->mixCount < 8; tok = strtok(NULL, ", ")) {
        char *colon = strchr(tok, ':');
        int weight = 1;
        if (colon) { *colon = 0; weight = atoi(colon + 1); }
        const EnemyDef *d = Enemies_FindDef(tok);
        if (!d || weight <= 0) { TraceLog(LOG_WARNING, "ENEMIES: tipo desconocido '%s' en enemy_mix", tok); continue; }
        es->mix[es->mixCount].def = d; es->mix[es->mixCount].weight = weight;
        es->mixTotal += weight; es->mixCount++;
    }
    es->count = cfg->game.max_enemies > MAX_ENEMIES ? MAX_ENEMIES : cfg->game.max_enemies;
    for (int i = 0; i < es->count; i++) Spawn(es, &es->list[i], map, playerPos);
}

/* ================= IA ================= */
static bool Step(Enemy *e, const Map *m, float dx, float dz, float step) {
    static const float angs[5] = {0.0f, 0.8f, -0.8f, 1.57f, -1.57f};
    float r = 0.4f * e->def->scale, h = 1.8f * e->def->scale;
    for (int i = 0; i < 5; i++) {
        float c = cosf(angs[i]), s = sinf(angs[i]);
        float rx = dx * c - dz * s, rz = dx * s + dz * c;
        Vector3 np = {e->pos.x + rx * step, 0, e->pos.z + rz * step};
        if (!Map_Blocked(m, np, r, h)) {
            np.x = Clamp(np.x, -m->bounds, m->bounds); np.z = Clamp(np.z, -m->bounds, m->bounds);
            e->pos = np; return true;
        }
    }
    return false;
}

typedef struct { World *w; Player *p; float dt; } AiCtx;

static void AI_Melee(Enemy *e, AiCtx *c) {
    const EnemyDef *d = e->def;
    float dx = c->p->pos.x - e->pos.x, dz = c->p->pos.z - e->pos.z;
    float dist = sqrtf(dx * dx + dz * dz);
    if (dist < 0.001f) dist = 0.001f;
    e->yaw = atan2f(dx, -dz);
    if (!c->p->dead && dist > d->attack_range * 0.82f) {
        Step(e, &c->w->map, dx / dist, dz / dist, d->speed * c->dt);
        e->walk += c->dt * 9.0f;
    } else e->walk *= 0.9f;
    if (!c->p->dead && dist < d->attack_range && fabsf(c->p->pos.y - e->pos.y) < 1.2f && e->atkCd <= 0) {
        e->atkCd = d->attack_rate; e->atkAnim = 0.3f;
        Player_Damage(c->p, d->damage);
    }
}

static void AI_Ranged(Enemy *e, AiCtx *c) {
    const EnemyDef *d = e->def;
    float s = d->scale;
    float dx = c->p->pos.x - e->pos.x, dz = c->p->pos.z - e->pos.z;
    float dist = sqrtf(dx * dx + dz * dz);
    if (dist < 0.001f) dist = 0.001f;
    float nx = dx / dist, nz = dz / dist;
    e->yaw = atan2f(dx, -dz);

    Vector3 eyeE = {e->pos.x, e->pos.y + 1.5f * s, e->pos.z}, eyeP = Player_Eye(c->p);
    Vector3 to = Vector3Subtract(eyeP, eyeE);
    float d3 = Vector3Length(to);
    Vector3 dir = Vector3Scale(to, 1.0f / (d3 > 0.001f ? d3 : 1.0f));
    bool los = Map_RayDist(&c->w->map, (Ray){eyeE, dir}, d3, NULL) >= d3 - 0.05f;

    if (c->p->dead) { e->walk *= 0.9f; return; }
    bool moved = true;
    float step = d->speed * c->dt;
    if (!los || dist > d->preferred_range * 1.15f) moved = Step(e, &c->w->map, nx, nz, step);
    else if (dist < d->preferred_range * 0.6f) moved = Step(e, &c->w->map, -nx, -nz, step);
    else {
        e->strafeT -= c->dt;
        if (e->strafeT <= 0) { e->strafeT = RandRange(0.8f, 2.0f); e->strafeDir = Rand01() < 0.5f ? -1.0f : 1.0f; }
        moved = Step(e, &c->w->map, nz * e->strafeDir, -nx * e->strafeDir, step * 0.7f);
    }
    if (moved) e->walk += c->dt * 8.0f; else e->walk *= 0.9f;

    if (los && dist < d->attack_range && e->atkCd <= 0) {
        e->atkCd = d->attack_rate * RandRange(0.8f, 1.3f);
        e->atkAnim = 0.15f;
        float acc = d->accuracy * (1.0f - 0.5f * dist / d->attack_range);
        bool hit = Rand01() < acc;
        Vector3 fwd = {sinf(e->yaw), 0, -cosf(e->yaw)};
        Vector3 muzzle = {e->pos.x + fwd.x * 0.7f * s, e->pos.y + 1.30f * s, e->pos.z + fwd.z * 0.7f * s};
        Vector3 end = hit ? eyeP : Vector3Add(eyeP, V3(RandRange(-1.5f, 1.5f), RandRange(-1.0f, 0.5f), RandRange(-1.5f, 1.5f)));
        Fx_Tracer(muzzle, end, (Color){255, 140, 70, 255});
        Audio_Play("shot_pistol", Clamp(1.0f - dist / 40.0f, 0.1f, 0.7f), 0.8f);
        if (hit) Player_Damage(c->p, d->damage);
    }
}

void Enemies_Update(EnemySystem *es, World *w, Player *p, float dt) {
    AiCtx ctx = {w, p, dt};
    for (int i = 0; i < es->count; i++) {
        Enemy *e = &es->list[i];
        if (!e->alive) {
            e->respawn -= dt;
            if (e->respawn <= 0) Spawn(es, e, &w->map, p->pos);
            continue;
        }
        if (e->flash > 0) e->flash -= dt;
        if (e->atkAnim > 0) e->atkAnim -= dt;
        e->atkCd -= dt;

        if (Vector3Length(e->knock) > 0.05f) {
            float r = 0.4f * e->def->scale, h = 1.8f * e->def->scale;
            Vector3 np = e->pos; np.x += e->knock.x * dt;
            if (!Map_Blocked(&w->map, np, r, h)) e->pos.x = np.x;
            np = e->pos; np.z += e->knock.z * dt;
            if (!Map_Blocked(&w->map, np, r, h)) e->pos.z = np.z;
            e->knock = Vector3Scale(e->knock, expf(-9.0f * dt));
        }
        switch (e->def->ai) {
        case AI_MELEE:  AI_Melee(e, &ctx); break;
        case AI_RANGED: AI_Ranged(e, &ctx); break;
        case AI_BOT:    break;   /* los bots los mueve src/mode/bots.c */
        }
    }
}

/* ================= dibujo ================= */
static void Limb(Vector3 a, Vector3 b, float r, Color c) { DrawCapsule(a, b, r, 8, 4, c); }

static void DrawEnemy(const Enemy *e) {
    const EnemyDef *d = e->def;
    float f = fminf(e->flash * 6.0f, 1.0f);
    Color pants = TintColor(d->pants, f), shirt = TintColor(e->team ? TeamColor(e->team) : d->shirt, f);
    Color skin = TintColor(d->skin, f), hair = TintColor(d->band, f), gun = {30, 30, 34, 255};
    Color boot = TintColor((Color){34, 30, 36, 255}, f);
    float ph = sinf(e->walk);
    float sw = ph * 0.60f;
    float step = fabsf(ph);                  /* 0 quieto .. 1 a mitad de paso */
    float bounce = step * 0.045f;
    float lean = step * 7.0f;
    float atkDur = d->ai == AI_RANGED ? 0.15f : 0.3f;
    float atk = e->atkAnim > 0 ? sinf((e->atkAnim / atkDur) * PI) : 0.0f;

    rlPushMatrix();
    rlTranslatef(e->pos.x, e->pos.y, e->pos.z);
    rlRotatef(-e->yaw * RAD2DEG, 0, 1, 0);
    rlScalef(d->scale, d->scale, d->scale);

    /* piernas largas + botas */
    for (int s = -1; s <= 1; s += 2) {
        rlPushMatrix();
        rlTranslatef(s * 0.11f, 0.92f, 0);
        rlRotatef(s * sw * 40.0f, 1, 0, 0);
        Limb((Vector3){0, 0, 0}, (Vector3){0, -0.80f, 0}, 0.075f, pants);
        DrawCube((Vector3){0, -0.80f, -0.04f}, 0.14f, 0.10f, 0.26f, boot);
        rlPopMatrix();
    }

    /* tronco: rebota e inclina al caminar */
    rlPushMatrix();
    rlTranslatef(0, 0.95f + bounce, 0);
    rlRotatef(-lean, 1, 0, 0);

    rlPushMatrix();
    rlScalef(1.15f, 1.0f, 0.75f);
    Limb((Vector3){0, 0.10f, 0}, (Vector3){0, 0.40f, 0}, 0.15f, shirt);
    rlPopMatrix();

    /* brazos: manga + mano */
    for (int s = -1; s <= 1; s += 2) {
        rlPushMatrix();
        rlTranslatef(s * 0.24f, 0.47f, 0);
        float ang = -s * sw * 35.0f;
        if (s > 0) ang = d->armed ? 85.0f : atk * 100.0f;
        rlRotatef(ang, 1, 0, 0);
        Limb((Vector3){0, 0, 0}, (Vector3){0, -0.52f, 0}, 0.055f, shirt);
        DrawSphereEx((Vector3){0, -0.58f, 0}, 0.062f, 6, 8, skin);
        if (s > 0 && d->armed) {
            DrawCube((Vector3){0, -0.78f, 0}, 0.07f, 0.34f, 0.09f, gun);
            if (atk > 0.5f) DrawCube((Vector3){0, -1.00f, 0}, 0.12f, 0.10f, 0.12f, (Color){255, 220, 120, 255});
        }
        rlPopMatrix();
    }

    /* cabeza grande + pelo + ojos */
    DrawSphereEx((Vector3){0, 0.74f, 0}, 0.19f, 10, 14, skin);
    DrawSphereEx((Vector3){0, 0.78f, 0.05f}, 0.185f, 8, 12, hair);
    DrawCube((Vector3){-0.075f, 0.73f, -0.17f}, 0.05f, 0.07f, 0.02f, BLACK);
    DrawCube((Vector3){0.075f, 0.73f, -0.17f}, 0.05f, 0.07f, 0.02f, BLACK);

    rlPopMatrix();   /* tronco */
    rlPopMatrix();
}

void Enemies_Draw(const EnemySystem *es) {
    /* sombras primero, sin rim */
    if (!Renderer_InkMode()) {
        for (int i = 0; i < es->count; i++) {
            const Enemy *e = &es->list[i];
            if (!e->alive) continue;
            DrawCylinder((Vector3){e->pos.x, 0.012f, e->pos.z}, 0.45f * e->def->scale, 0.45f * e->def->scale, 0.005f, 14, (Color){24, 18, 34, 90});
        }
    }
    Renderer_Rim(1.0f);
    for (int i = 0; i < es->count; i++) if (es->list[i].alive) DrawEnemy(&es->list[i]);
    Renderer_Rim(0.0f);
}