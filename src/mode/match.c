#include "match.h"
#include "nav.h"
#include "input.h"
#include "audio.h"
#include "fx.h"
#include "hud.h"

/* ---------------- utilidades ---------------- */
static float Flat(Vector3 a, Vector3 b) { float dx = a.x - b.x, dz = a.z - b.z; return sqrtf(dx * dx + dz * dz); }

static int SiteAt(const Map *map, Vector3 pos) {
    for (int i = 0; i < map->siteCount; i++) if (Flat(pos, map->sites[i].pos) < map->sites[i].r) return i;
    return -1;
}

static int AliveCount(const Match *m, const World *w, const Player *p, int team) {
    int n = (m->playerTeam == team && !p->dead) ? 1 : 0;
    for (int i = 0; i < w->enemies.count; i++) if (w->enemies.list[i].alive && w->enemies.list[i].team == team) n++;
    return n;
}

static int ActorTeam(const Match *m, const World *w, int a) { return a == ACTOR_PLAYER ? m->playerTeam : w->enemies.list[a].team; }

static bool ActorUse(const Match *m, const World *w, const Player *p, int a, Vector3 *pos) {
    (void)m;
    if (a == ACTOR_PLAYER) {
        *pos = p->pos;
        return !p->dead && p->onGround && Input_Down(ACT_USE) && (p->vel.x * p->vel.x + p->vel.z * p->vel.z) < 1.0f;
    }
    const Enemy *e = &w->enemies.list[a];
    *pos = e->pos;
    return e->alive && e->bot.use;
}

static void AddMoney(Match *m, World *w, const GameConfig *cfg, int actor, int amount) {
    int *pm = actor == ACTOR_PLAYER ? &m->money : &w->enemies.list[actor].bot.money;
    *pm = (int)Clamp((float)(*pm + amount), 0, (float)cfg->match.max_money);
}

static Vector3 SpawnFor(const Map *map, int team, int slot) {
    return team == TEAM_ATK ? map->atkSpawns[slot % map->atkCount] : map->defSpawns[slot % map->defCount];
}
static float FaceCenter(Vector3 p) { return atan2f(-p.x, p.z); }       /* mirar al centro del mapa */

static const WeaponDef *DefaultPistol(void) {
    const WeaponDef *d = Weapons_Find("usp");
    for (int i = 0; !d && i < Weapons_Count(); i++) if (Weapons_At(i)->kind == WK_HITSCAN) d = Weapons_At(i);
    return d;
}

/* ---------------- flujo de rondas ---------------- */
static void NewRound(Match *m, World *w, Player *p, const GameConfig *cfg) {
    const Map *map = &w->map;
    m->round++;
    m->phase = MP_BUY; m->t = cfg->match.buy_time;
    m->planted = false; m->planter = m->defuser = ACTOR_NONE; m->plantT = m->defuseT = m->bombT = 0;
    m->plantNeed = cfg->match.plant_time; m->defuseNeed = cfg->match.defuse_time;
    m->atkSite = GetRandomValue(0, map->siteCount - 1);
    m->endMsg[0] = 0;
    Fx_Reset();

    /* jugador: si sobrevivio conserva sus armas; si murio vuelve a pistola + cuchillo */
    const WeaponDef *keep[2] = {NULL, NULL};
    if (m->round > 1 && !p->dead)
        for (int i = 0; i < p->arsenal.count; i++) {
            const WeaponDef *d = p->arsenal.items[i].def;
            if (d->slot == 1) keep[0] = d; else if (d->slot == 2) keep[1] = d;
        }
    GameConfig c = *cfg;
    StrCopy(c.game.loadout, sizeof c.game.loadout, "usp,knife");
    StrCopy(c.game.start_weapon, sizeof c.game.start_weapon, "usp");
    int kills = p->kills, deaths = p->deaths;
    Player_Reset(p, map, &c);
    p->kills = kills; p->deaths = deaths;
    if (keep[1]) Arsenal_EquipOrReplace(&p->arsenal, keep[1]);
    if (keep[0]) Arsenal_EquipOrReplace(&p->arsenal, keep[0]);
    p->pos = SpawnFor(map, m->playerTeam, 0);
    p->yaw = FaceCenter(p->pos);
    p->frozen = true;

    /* bots: reviven; si sobrevivieron conservan arma */
    for (int i = 0; i < w->enemies.count; i++) {
        Enemy *e = &w->enemies.list[i];
        bool survived = e->alive && m->round > 1;
        int slot = e->team == m->playerTeam ? i + 1 : i - 4;
        const WeaponDef *wep = e->bot.wep; int money = e->bot.money;
        e->alive = true; e->hp = e->def->hp; e->flash = e->atkAnim = e->walk = 0; e->knock = V3(0, 0, 0);
        e->pos = SpawnFor(map, e->team, slot);
        e->yaw = FaceCenter(e->pos);
        memset(&e->bot, 0, sizeof e->bot);
        e->bot.money = money; e->bot.slot = slot;
        e->bot.wep = (survived && wep) ? wep : DefaultPistol();
        e->bot.target = e->bot.lastAttacker = ACTOR_NONE;
        e->bot.wasAlive = true; e->bot.strafeDir = 1.0f; e->bot.prevPos = e->pos;
    }
    Bots_NewRound(m, w);
    Hud_Push(TextFormat("RONDA %d  -  %d : %d", m->round, m->score[m->playerTeam], m->score[m->playerTeam == TEAM_ATK ? TEAM_DEF : TEAM_ATK]));
}

bool Match_CanStart(const Map *map) { return map->siteCount >= 2 && map->atkCount > 0 && map->defCount > 0; }

void Match_Start(Match *m, World *w, Player *p, const GameConfig *cfg) {
    memset(m, 0, sizeof *m);
    const EnemyDef *def = Enemies_FindDef("bot");
    if (!def || !Match_CanStart(&w->map)) { Hud_Push("Modo competitivo no disponible (falta [bot] o el mapa)"); w->playerTeam = 0; return; }
    Nav_Build(&w->map);
    m->active = true;
    m->playerTeam = cfg->match.player_team == TEAM_DEF ? TEAM_DEF : TEAM_ATK;
    m->money = cfg->match.start_money;
    m->planter = m->defuser = ACTOR_NONE;
    w->playerTeam = m->playerTeam;

    EnemySystem *es = &w->enemies;
    memset(es, 0, sizeof *es);
    es->count = 9;                                    /* 4 aliados + 5 rivales */
    int other = m->playerTeam == TEAM_ATK ? TEAM_DEF : TEAM_ATK;
    for (int i = 0; i < es->count; i++) {
        es->list[i].def = def;
        es->list[i].team = i < 4 ? m->playerTeam : other;
        es->list[i].bot.money = cfg->match.start_money;
    }
    p->kills = p->deaths = 0; p->dead = false;
    NewRound(m, w, p, cfg);
}

static void EndRound(Match *m, World *w, const GameConfig *cfg, int win, const char *msg) {
    int lose = win == TEAM_ATK ? TEAM_DEF : TEAM_ATK;
    m->phase = MP_END; m->t = cfg->match.end_time; m->winner = win;
    m->score[win]++;
    m->lossStreak[win] = 0; m->lossStreak[lose]++;
    int lossPay = (int)fminf((float)cfg->match.loss_max, (float)(cfg->match.loss_money + cfg->match.loss_bonus * (m->lossStreak[lose] - 1)));
    AddMoney(m, w, cfg, ACTOR_PLAYER, m->playerTeam == win ? cfg->match.win_money : lossPay);
    for (int i = 0; i < w->enemies.count; i++)
        AddMoney(m, w, cfg, i, w->enemies.list[i].team == win ? cfg->match.win_money : lossPay);
    StrCopy(m->endMsg, sizeof m->endMsg, msg);
    TraceLog(LOG_INFO, "MATCH: ronda %d -> %s gana (%s)  [%d-%d]", m->round, win == TEAM_ATK ? "ATK" : "DEF", msg, m->score[TEAM_ATK], m->score[TEAM_DEF]);
    Hud_Push(TextFormat(win == m->playerTeam ? "RONDA GANADA - %s" : "RONDA PERDIDA - %s", msg));
}

static void UpdateBomb(Match *m, World *w, Player *p, const GameConfig *cfg, float dt) {
    const Map *map = &w->map;
    int n = w->enemies.count;
    Vector3 pos;
    if (!m->planted) {
        if (m->planter != ACTOR_NONE) {
            if (!ActorUse(m, w, p, m->planter, &pos) || SiteAt(map, pos) < 0) { m->planter = ACTOR_NONE; m->plantT = 0; }
            else if ((m->plantT += dt) >= m->plantNeed) {
                m->planted = true; m->bombPos = V3(pos.x, 0, pos.z); m->bombSite = SiteAt(map, pos);
                m->bombT = cfg->match.bomb_time; m->beep = 0;
                AddMoney(m, w, cfg, m->planter, cfg->match.plant_money);
                m->planter = ACTOR_NONE; m->plantT = 0;
                Hud_Push(TextFormat("BOMBA PLANTADA - SITIO %s", map->sites[m->bombSite].name));
                Audio_Play("buy", 0.8f, 0.6f);
                return;
            }
        }
        if (m->planter == ACTOR_NONE)
            for (int a = ACTOR_PLAYER; a < n; a++)
                if (ActorTeam(m, w, a) == TEAM_ATK && ActorUse(m, w, p, a, &pos) && SiteAt(map, pos) >= 0) { m->planter = a; m->plantT = 0; break; }
        return;
    }

    /* bomba plantada: cuenta atras, pitidos y desactivacion */
    m->beep -= dt;
    if (m->beep <= 0) { Audio_Play("tick", 0.45f, 0.5f); m->beep = fmaxf(0.12f, m->bombT / 40.0f); }
    if (m->defuser != ACTOR_NONE) {
        if (!ActorUse(m, w, p, m->defuser, &pos) || Flat(pos, m->bombPos) > 2.5f) { m->defuser = ACTOR_NONE; m->defuseT = 0; }
        else if ((m->defuseT += dt) >= m->defuseNeed) { EndRound(m, w, cfg, TEAM_DEF, "Bomba desactivada"); return; }
    }
    if (m->defuser == ACTOR_NONE)
        for (int a = ACTOR_PLAYER; a < n; a++)
            if (ActorTeam(m, w, a) == TEAM_DEF && ActorUse(m, w, p, a, &pos) && Flat(pos, m->bombPos) < 2.5f) { m->defuser = a; m->defuseT = 0; break; }
    if ((m->bombT -= dt) <= 0) {
        Fx_Burst(V3(m->bombPos.x, 1.0f, m->bombPos.z), V3(0, 1, 0), (Color){255, 170, 60, 255}, 60, 9.0f, 0.18f);
        EndRound(m, w, cfg, TEAM_ATK, "La bomba exploto");
    }
}

void Match_Update(Match *m, World *w, Player *p, const GameConfig *cfg, float dt) {
    if (!m->active) return;
    p->frozen = m->phase == MP_BUY;

    /* recompensa por las bajas del jugador (las de los bots se pagan en bots.c) */
    for (int i = 0; i < w->enemies.count; i++) {
        Enemy *e = &w->enemies.list[i];
        if (e->bot.wasAlive && !e->alive && e->bot.lastAttacker == ACTOR_PLAYER) AddMoney(m, w, cfg, ACTOR_PLAYER, cfg->match.kill_money);
        e->bot.wasAlive = e->alive;
    }

    switch (m->phase) {
    case MP_BUY:
        if ((m->t -= dt) <= 0) { m->phase = MP_LIVE; m->t = cfg->match.round_time; p->frozen = false; Hud_Push("RONDA EN CURSO"); }
        break;
    case MP_LIVE: {
        Bots_Update(m, w, p, cfg, dt);
        UpdateBomb(m, w, p, cfg, dt);
        if (m->phase != MP_LIVE) break;
        int ak = AliveCount(m, w, p, TEAM_ATK), dk = AliveCount(m, w, p, TEAM_DEF);
        if (dk == 0) EndRound(m, w, cfg, TEAM_ATK, "Defensores eliminados");
        else if (!m->planted && ak == 0) EndRound(m, w, cfg, TEAM_DEF, "Atacantes eliminados");
        else if (!m->planted && (m->t -= dt) <= 0) EndRound(m, w, cfg, TEAM_DEF, "Se acabo el tiempo");
        break;
    }
    case MP_END:
        if ((m->t -= dt) <= 0) {
            if (m->score[TEAM_ATK] >= cfg->match.rounds_to_win || m->score[TEAM_DEF] >= cfg->match.rounds_to_win) m->phase = MP_OVER;
            else NewRound(m, w, p, cfg);
        }
        break;
    case MP_OVER:
        if (IsKeyPressed(KEY_ENTER) || Input_Pressed(ACT_RESTART)) Match_Start(m, w, p, cfg);
        break;
    }
}

bool Match_Buy(Match *m, Player *p, const WeaponDef *wd) {
    if (!m->active || m->phase != MP_BUY || !wd) return false;
    for (int i = 0; i < p->arsenal.count; i++) if (p->arsenal.items[i].def == wd) { Hud_Push("Ya tienes esa arma"); return false; }
    if (wd->price > m->money) { Hud_Push("Dinero insuficiente"); return false; }
    Arsenal_EquipOrReplace(&p->arsenal, wd);
    m->money -= wd->price;
    Audio_Play("buy", 0.7f, 1.0f);
    Hud_Push(TextFormat("Compraste %s  (-$%d)", wd->name, wd->price));
    return true;
}

/* ---------------- dibujo ---------------- */
void Match_DrawWorld(const Match *m) {
    if (!m->active || !m->planted) return;
    Vector3 b = m->bombPos;
    float period = fmaxf(0.12f, m->bombT / 40.0f);
    bool on = fmodf(m->bombT, period * 2.0f) < period;
    DrawCube(V3(b.x, 0.14f, b.z), 0.55f, 0.28f, 0.40f, (Color){40, 40, 46, 255});
    DrawSphere(V3(b.x, 0.34f, b.z), 0.07f, on ? (Color){255, 40, 30, 255} : (Color){90, 10, 10, 255});
}

static void Centered(const char *t, int y, int fs, Color c) {
    int x = GetScreenWidth() / 2 - MeasureText(t, fs) / 2;
    DrawText(t, x + 2, y + 2, fs, (Color){0, 0, 0, 200});
    DrawText(t, x, y, fs, c);
}

void Match_DrawHud(const Match *m, const Player *p, const World *w) {
    if (!m->active) return;
    int W = GetScreenWidth(), H = GetScreenHeight(), cx = W / 2;
    int mine = m->playerTeam, foe = mine == TEAM_ATK ? TEAM_DEF : TEAM_ATK;

    /* marcador, reloj y jugadores vivos */
    DrawRectangle(cx - 150, 8, 300, 46, (Color){0, 0, 0, 150});
    DrawText(TextFormat("%d", m->score[mine]), cx - 132, 12, 38, TeamColor(mine));
    DrawText(TextFormat("%d", m->score[foe]), cx + 112, 12, 38, TeamColor(foe));
    float t = fmaxf(0.0f, m->planted ? m->bombT : m->t);
    bool blink = m->planted && fmodf(m->bombT, 1.0f) > 0.5f;
    const char *ts = TextFormat("%d:%02d", (int)t / 60, (int)t % 60);
    DrawText(ts, cx - MeasureText(ts, 34) / 2, 14, 34, m->planted ? (blink ? (Color){255, 60, 50, 255} : (Color){200, 60, 50, 255}) : WHITE);
    int am = AliveCount(m, w, p, mine), af = AliveCount(m, w, p, foe);
    for (int i = 0; i < 5; i++) {
        DrawRectangle(cx - 148 + i * 18, 58, 14, 8, i < am ? TeamColor(mine) : (Color){60, 60, 60, 160});
        DrawRectangle(cx + 148 - 14 - i * 18, 58, 14, 8, i < af ? TeamColor(foe) : (Color){60, 60, 60, 160});
    }

    if (m->phase == MP_BUY)
        Centered(TextFormat("FASE DE COMPRAS  -  [B] tienda  -  %d s", (int)ceilf(m->t)), 76, 22, (Color){255, 220, 90, 255});
    else if (m->planted && m->phase == MP_LIVE)
        Centered(TextFormat("BOMBA PLANTADA - SITIO %s", w->map.sites[m->bombSite].name), 76, 22, (Color){255, 90, 70, 255});
    DrawText(TextFormat("$ %d", m->money), 24, H - 112, 30, (Color){120, 225, 120, 255});

    /* plantar / desactivar */
    if (m->phase == MP_LIVE && !p->dead) {
        const char *prompt = NULL;
        if (mine == TEAM_ATK && !m->planted && SiteAt(&w->map, p->pos) >= 0) prompt = "MANTEN [F] PARA PLANTAR";
        if (mine == TEAM_DEF && m->planted && Flat(p->pos, m->bombPos) < 2.5f) prompt = "MANTEN [F] PARA DESACTIVAR";
        if (prompt) Centered(prompt, H / 2 + 110, 22, WHITE);
        bool pl = m->planter == ACTOR_PLAYER, df = m->defuser == ACTOR_PLAYER;
        if (pl || df) {
            float u = Clamp(pl ? m->plantT / m->plantNeed : m->defuseT / m->defuseNeed, 0, 1);
            DrawRectangle(cx - 112, H / 2 + 60, 224, 18, (Color){0, 0, 0, 180});
            DrawRectangle(cx - 108, H / 2 + 64, (int)(216 * u), 10, pl ? (Color){255, 200, 80, 255} : (Color){90, 200, 255, 255});
            Centered(pl ? "PLANTANDO..." : "DESACTIVANDO...", H / 2 + 36, 20, WHITE);
        }
    }
    if (p->dead && m->phase == MP_LIVE) Centered("Espectando - reviviras la proxima ronda", H - 150, 22, (Color){255, 255, 255, 220});

    if (m->phase == MP_END) {
        Centered(m->winner == mine ? "RONDA GANADA" : "RONDA PERDIDA", H / 2 - 150, 52, m->winner == mine ? (Color){120, 225, 120, 255} : (Color){235, 70, 55, 255});
        Centered(m->endMsg, H / 2 - 92, 24, WHITE);
    }
    if (m->phase == MP_OVER) {
        DrawRectangle(0, 0, W, H, (Color){0, 0, 0, 150});
        bool win = m->score[mine] > m->score[foe];
        Centered(win ? "VICTORIA" : "DERROTA", H / 2 - 90, 90, win ? (Color){120, 225, 120, 255} : (Color){235, 70, 55, 255});
        Centered(TextFormat("%d  -  %d", m->score[mine], m->score[foe]), H / 2 + 10, 40, WHITE);
        Centered("ENTER: nueva partida   |   ESC: menu", H / 2 + 70, 22, (Color){255, 255, 255, 200});
    }
}

bool Match_SpectateCam(const Match *m, const World *w, const GameConfig *cfg, Camera3D *cam) {
    for (int i = 0; i < w->enemies.count; i++) {
        const Enemy *e = &w->enemies.list[i];
        if (!e->alive || e->team != m->playerTeam) continue;
        Vector3 eye = V3(e->pos.x, e->pos.y + 1.62f, e->pos.z);
        cam->position = eye;
        cam->target = Vector3Add(eye, V3(sinf(e->yaw), 0, -cosf(e->yaw)));
        cam->up = V3(0, 1, 0); cam->fovy = cfg->video.fov; cam->projection = CAMERA_PERSPECTIVE;
        return true;
    }
    return false;
}
