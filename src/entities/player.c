#include "player.h"
#include "input.h"
#include "audio.h"
#include "world.h"

void Player_Reset(Player *p, const Map *map, const GameConfig *cfg) {
    int kills = 0, deaths = 0;
    (void)kills; (void)deaths;
    memset(p, 0, sizeof *p);
    p->pos = map->playerSpawn;
    p->yaw = map->playerYaw;
    p->maxHp = p->hp = cfg->player.hp;
    p->eyeH = cfg->player.eye_height; p->radius = cfg->player.radius; p->height = cfg->player.height;
    p->runSpeed = cfg->player.speed_run;
    p->onGround = true;
    p->punchRecover = 8.0f;

    Arsenal_Init(&p->arsenal);
    char list[96];
    StrCopy(list, sizeof list, cfg->game.loadout);
    for (char *tok = strtok(list, ", "); tok; tok = strtok(NULL, ", ")) {
        const WeaponDef *d = Weapons_Find(tok);
        if (d) Arsenal_Give(&p->arsenal, d);
        else TraceLog(LOG_WARNING, "PLAYER: arma desconocida '%s' en loadout", tok);
    }
    for (int i = 0; i < p->arsenal.count; i++)
        if (!strcmp(p->arsenal.items[i].def->id, cfg->game.start_weapon)) p->arsenal.current = i;
    if (p->arsenal.count) {
        p->arsenal.phase = PH_EQUIP; p->arsenal.t = 0;
        p->arsenal.dur = p->arsenal.items[p->arsenal.current].def->equip_time;
    }
}

Vector3 Player_Eye(const Player *p) { return V3(p->pos.x, p->pos.y + p->eyeH, p->pos.z); }

Vector3 Player_Look(const Player *p) {
    float pit = p->pitch + p->punch.x, yaw = p->yaw + p->punch.y;
    float cp = cosf(pit);
    return V3(cp * sinf(yaw), sinf(pit), -cp * cosf(yaw));
}

void Player_Damage(Player *p, float dmg) {
    if (p->dead) return;
    p->hp -= dmg;
    p->hurt = 0.55f;
    Audio_Play("hurt", 0.8f, RandRange(0.9f, 1.1f));
    if (p->hp <= 0) { p->hp = 0; p->dead = true; p->deadT = 0; p->deaths++; }
}

void Player_Update(Player *p, World *w, const GameConfig *cfg, float dt) {
    p->time += dt;
    if (p->hurt > 0) p->hurt -= dt;
    if (p->hitmarker > 0) p->hitmarker -= dt;
    if (p->dead) { p->deadT += dt; return; }

    const Map *map = &w->map;
    const WeaponDef *wd = Arsenal_Current(&p->arsenal);
    float fov = Player_Fov(p, cfg);
    float sensScale = (p->arsenal.scopeZoom > 0 && cfg->video.fov > 1.0f)
                          ? tanf(fov * 0.5f * DEG2RAD) / tanf(cfg->video.fov * 0.5f * DEG2RAD)
                          : 1.0f;

    /* mirar */
    Vector2 md = Input_MouseDelta();
    p->yaw += md.x * cfg->input.sensitivity * sensScale;
    p->pitch -= md.y * cfg->input.sensitivity * sensScale * (cfg->input.invert_y ? -1.0f : 1.0f);
    p->pitch = Clamp(p->pitch, -1.5f, 1.5f);
    float decay = expf(-p->punchRecover * dt);
    p->punch.x *= decay; p->punch.y *= decay;

    /* movimiento */
    Vector3 fwdP = {sinf(p->yaw), 0, -cosf(p->yaw)}, rightP = {cosf(p->yaw), 0, sinf(p->yaw)};
    float mx = (float)Input_Down(ACT_RIGHT) - (float)Input_Down(ACT_LEFT);
    float mz = (float)Input_Down(ACT_FORWARD) - (float)Input_Down(ACT_BACK);
    Vector3 wish = Vector3Add(Vector3Scale(fwdP, mz), Vector3Scale(rightP, mx));
    if (p->frozen) wish = V3(0, 0, 0);
    float wl = Vector3Length(wish);
    if (wl > 0.001f) wish = Vector3Scale(wish, 1.0f / wl);

    float moveMult = (wd ? wd->move_mult : 1.0f) * (p->arsenal.scopeZoom > 0 ? 0.65f : 1.0f);
    float speed = (Input_Down(ACT_WALK) ? cfg->player.speed_walk : cfg->player.speed_run) * moveMult;
    float ctrl = p->onGround ? cfg->player.accel_ground : cfg->player.accel_air;
    float k = fminf(1.0f, ctrl * dt);
    p->vel.x += (wish.x * speed - p->vel.x) * k;
    p->vel.z += (wish.z * speed - p->vel.z) * k;

    if (!p->frozen && Input_Pressed(ACT_JUMP) && p->onGround) { p->vel.y = cfg->player.jump; p->onGround = false; }
    p->vel.y -= cfg->player.gravity * dt;

    Vector3 np = p->pos; np.x += p->vel.x * dt;
    if (!Map_Blocked(map, np, p->radius, p->height)) p->pos.x = np.x; else p->vel.x = 0;
    np = p->pos; np.z += p->vel.z * dt;
    if (!Map_Blocked(map, np, p->radius, p->height)) p->pos.z = np.z; else p->vel.z = 0;
    p->pos.x = Clamp(p->pos.x, -map->bounds, map->bounds);
    p->pos.z = Clamp(p->pos.z, -map->bounds, map->bounds);

    float prevY = p->pos.y;
    p->pos.y += p->vel.y * dt;
    float ground = Map_GroundAt(map, p->pos, p->radius, prevY + 0.05f);
    if (p->pos.y <= ground) { p->pos.y = ground; if (p->vel.y < 0) p->vel.y = 0; p->onGround = true; }
    else p->onGround = false;

    /* bob / sway */
    float hs = sqrtf(p->vel.x * p->vel.x + p->vel.z * p->vel.z);
    float target = p->onGround ? Clamp(hs / cfg->player.speed_run, 0, 1) : 0;
    p->moveAmt += (target - p->moveAmt) * fminf(1.0f, 10.0f * dt);
    if (p->onGround) p->bob += hs * dt * 1.25f;
    float tgx = Clamp(-md.x * 0.0005f, -0.06f, 0.06f), tgy = Clamp(md.y * 0.0005f, -0.06f, 0.06f);
    p->swayX += (tgx - p->swayX) * fminf(1.0f, 9.0f * dt);
    p->swayY += (tgy - p->swayY) * fminf(1.0f, 9.0f * dt);

    Arsenal_Update(&p->arsenal, p, w, dt);
}

float Player_Fov(const Player *p, const GameConfig *cfg) {
    const WeaponDef *wd = Arsenal_Current(&p->arsenal);
    if (wd && wd->scope && p->arsenal.scopeZoom > 0)
        return (p->arsenal.scopeZoom == 2) ? wd->zoom_fov2 : wd->zoom_fov1;
    return cfg->video.fov;
}

void Player_Camera(const Player *p, const GameConfig *cfg, Camera3D *cam) {
    float bobAmp = (p->arsenal.scopeZoom > 0) ? 0.008f : 0.035f;
    float h = p->eyeH + sinf(p->bob * 2.0f) * bobAmp * p->moveAmt;
    if (p->dead) h = Lerp(p->eyeH, 0.35f, fminf(p->deadT * 2.5f, 1.0f));
    Vector3 eye = V3(p->pos.x, p->pos.y + h, p->pos.z);
    cam->position = eye;
    cam->target = Vector3Add(eye, Player_Look(p));
    cam->up = V3(0, 1, 0);
    cam->fovy = Player_Fov(p, cfg);
    cam->projection = CAMERA_PERSPECTIVE;
}
