#include "weapon.h"
#include "ini.h"
#include "input.h"
#include "audio.h"
#include "player.h"
#include "world.h"
#include "combat.h"
#include "viewmodels.h"

/* ================= registro ================= */
#define MAX_DEFS 32
static WeaponDef defs[MAX_DEFS];
static int defCount = 0;

int Weapons_Load(const char *path) {
    Ini ini;
    defCount = 0;
    if (!Ini_Load(&ini, path)) return 0;
    for (int i = 0; i < ini.count && defCount < MAX_DEFS; i++) {
        const IniSection *s = &ini.sections[i];
        WeaponDef *d = &defs[defCount++];
        memset(d, 0, sizeof *d);
        StrCopy(d->id, sizeof d->id, s->name);
        Ini_CopyStr(s, "name", d->name, sizeof d->name, s->name);
        Ini_CopyStr(s, "model", d->model, sizeof d->model, s->name);
        Ini_CopyStr(s, "sfx_fire", d->sfx_fire, sizeof d->sfx_fire, "");
        Ini_CopyStr(s, "sfx_alt", d->sfx_alt, sizeof d->sfx_alt, "");
        Ini_CopyStr(s, "sfx_reload", d->sfx_reload, sizeof d->sfx_reload, "reload");
        Ini_CopyStr(s, "sfx_hit", d->sfx_hit, sizeof d->sfx_hit, "");
        d->slot = Ini_Int(s, "slot", 1);
        d->price = Ini_Int(s, "price", 0);
        d->kind = !strcmp(Ini_Str(s, "kind", "hitscan"), "melee") ? WK_MELEE : WK_HITSCAN;
        d->automatic = Ini_Bool(s, "automatic", false);
        d->tracer = Ini_Bool(s, "tracer", true);
        d->muzzle = Ini_Bool(s, "muzzle", true);
        d->scope = Ini_Bool(s, "scope", false);
        d->pump = Ini_Bool(s, "pump", false);
        d->damage = Ini_Float(s, "damage", 20);
        d->damage_alt = Ini_Float(s, "damage_alt", d->damage);
        d->range = Ini_Float(s, "range", 60);
        d->range_alt = Ini_Float(s, "range_alt", d->range);
        d->cone = Ini_Float(s, "cone", 0.7f);
        d->cone_alt = Ini_Float(s, "cone_alt", d->cone);
        d->rate = Ini_Float(s, "rate", 0.15f);
        d->rate_alt = Ini_Float(s, "rate_alt", d->rate);
        d->hit_delay = Ini_Float(s, "hit_delay", 0.4f);
        d->mag = Ini_Int(s, "mag", 0);
        d->reserve = Ini_Int(s, "reserve", 0);
        d->reload_time = Ini_Float(s, "reload_time", 2.0f);
        d->equip_time = Ini_Float(s, "equip_time", 0.45f);
        d->spread = Ini_Float(s, "spread", 0.3f) * DEG2RAD;
        d->spread_unscoped = Ini_Float(s, "spread_unscoped", Ini_Float(s, "spread", 0.3f)) * DEG2RAD;
        d->spread_move = Ini_Float(s, "spread_move", 2.0f) * DEG2RAD;
        d->spread_air = Ini_Float(s, "spread_air", 3.0f) * DEG2RAD;
        d->spread_shot = Ini_Float(s, "spread_shot", 0.4f) * DEG2RAD;
        d->spread_max = Ini_Float(s, "spread_max", 3.0f) * DEG2RAD;
        d->recoil_pitch = Ini_Float(s, "recoil_pitch", 1.0f) * DEG2RAD;
        d->recoil_yaw = Ini_Float(s, "recoil_yaw", 0.3f) * DEG2RAD;
        d->recoil_recover = Ini_Float(s, "recoil_recover", 8.0f);
        d->pellets = Ini_Int(s, "pellets", 1);
        d->headshot_mult = Ini_Float(s, "headshot_mult", 4.0f);
        d->move_mult = Ini_Float(s, "move_mult", 1.0f);
        d->zoom_fov1 = Ini_Float(s, "zoom_fov1", 36.0f);
        d->zoom_fov2 = Ini_Float(s, "zoom_fov2", 14.0f);
    }
    Ini_Free(&ini);
    TraceLog(LOG_INFO, "WEAPONS: %d armas cargadas", defCount);
    return defCount;
}

int Weapons_Count(void) { return defCount; }
const WeaponDef *Weapons_At(int index) { return (index >= 0 && index < defCount) ? &defs[index] : NULL; }

const WeaponDef *Weapons_Find(const char *id) {
    for (int i = 0; i < defCount; i++) if (!strcmp(defs[i].id, id)) return &defs[i];
    return NULL;
}

/* ================= arsenal ================= */
void Arsenal_Init(Arsenal *a) { memset(a, 0, sizeof *a); a->phase = PH_READY; }

void Arsenal_ClearScope(Arsenal *a) { a->scopeZoom = 0; a->rezoom = 0; }

bool Arsenal_Give(Arsenal *a, const WeaponDef *def) {
    if (!def || a->count >= ARSENAL_MAX) return false;
    for (int i = 0; i < a->count; i++) if (a->items[i].def == def) return false;
    a->items[a->count++] = (WeaponItem){def, def->mag, def->reserve};
    return true;
}

static void EquipIndex(Arsenal *a, int index) {
    a->current = index;
    a->phase = PH_EQUIP; a->t = 0; a->dur = a->items[index].def->equip_time;
    a->cooldown = 0.1f; a->kick = 0; a->heat = 0;
    Arsenal_ClearScope(a);
}

bool Arsenal_EquipOrReplace(Arsenal *a, const WeaponDef *def) {
    if (!def) return false;
    for (int i = 0; i < a->count; i++) {
        if (a->items[i].def == def) {
            a->items[i].mag = def->mag;
            a->items[i].reserve = def->reserve;
            EquipIndex(a, i);
            return true;
        }
    }
    for (int i = 0; i < a->count; i++) {
        if (a->items[i].def->slot == def->slot) {
            a->items[i] = (WeaponItem){def, def->mag, def->reserve};
            EquipIndex(a, i);
            return true;
        }
    }
    if (!Arsenal_Give(a, def)) return false;
    EquipIndex(a, a->count - 1);
    return true;
}

const WeaponDef *Arsenal_Current(const Arsenal *a) { return a->count ? a->items[a->current].def : NULL; }
WeaponItem *Arsenal_CurrentItem(Arsenal *a) { return a->count ? &a->items[a->current] : NULL; }

void Arsenal_Select(Arsenal *a, int index) {
    if (index < 0 || index >= a->count || index == a->current) return;
    EquipIndex(a, index);
}

static void SelectSlot(Arsenal *a, int slot) {
    for (int k = 1; k <= a->count; k++) {
        int idx = (a->current + k) % a->count;
        if (a->items[idx].def->slot == slot) { Arsenal_Select(a, idx); return; }
    }
}

float Arsenal_Inaccuracy(const Arsenal *a, const Player *p) {
    const WeaponDef *d = Arsenal_Current(a);
    if (!d || d->kind == WK_MELEE) return 0;
    float hs = sqrtf(p->vel.x * p->vel.x + p->vel.z * p->vel.z) / (p->runSpeed > 0 ? p->runSpeed : 1);
    float base = (d->scope && a->scopeZoom == 0) ? d->spread_unscoped : d->spread;
    float v = base + Clamp(hs, 0, 1) * d->spread_move + a->heat;
    if (!p->onGround) v += d->spread_air;
    return v;
}

static void StartReload(Arsenal *a, const WeaponDef *d) {
    Arsenal_ClearScope(a);
    a->phase = PH_RELOAD; a->t = 0; a->dur = d->reload_time;
    Audio_Play(d->sfx_reload, 0.7f, 1.0f);
}

static void FireHitscan(Arsenal *a, WeaponItem *it, const WeaponDef *d, Player *p, World *w) {
    it->mag--;
    a->shots++;
    a->cooldown = d->rate;
    a->kick = 1.0f;
    float inacc = Arsenal_Inaccuracy(a, p);
    if (d->scope && a->scopeZoom > 0) {
        a->rezoom = a->scopeZoom;
        a->scopeZoom = 0;
    }
    Vector3 eye = Player_Eye(p), fwd = Player_Look(p);
    Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, (Vector3){0, 1, 0}));
    Vector3 up = Vector3CrossProduct(right, fwd);
    for (int i = 0; i < d->pellets; i++) {
        float r = inacc * sqrtf(Rand01()), th = Rand01() * 2.0f * PI;
        Vector3 dir = Vector3Add(fwd, Vector3Add(Vector3Scale(right, r * cosf(th)), Vector3Scale(up, r * sinf(th))));
        Combat_FireBullet(w, p, d, eye, Vector3Normalize(dir));
    }
    a->heat = fminf(a->heat + d->spread_shot, d->spread_max);
    p->pitch += d->recoil_pitch * 0.4f;
    p->punch.x += d->recoil_pitch * 0.6f;
    p->punch.y += RandRange(-1.0f, 1.0f) * d->recoil_yaw;
    p->punchRecover = d->recoil_recover;
    Audio_Play(d->sfx_fire, 0.9f, RandRange(0.96f, 1.04f));
}

static void BeginMelee(Arsenal *a, const WeaponDef *d, int mode) {
    a->phase = PH_ATTACK; a->mode = mode; a->t = 0; a->hitDone = false;
    a->dur = (mode == 1) ? d->rate : d->rate_alt;
    Audio_Play(mode == 1 ? d->sfx_fire : (d->sfx_alt[0] ? d->sfx_alt : d->sfx_fire), 0.7f, mode == 1 ? 1.0f : 1.2f);
}

void Arsenal_Update(Arsenal *a, Player *p, World *w, float dt) {
    if (!a->count) return;
    bool wasCooling = a->cooldown > 0;
    a->cooldown = fmaxf(0, a->cooldown - dt);
    a->kick = fmaxf(0, a->kick - dt * 9.0f);
    {
        const WeaponDef *cd = Arsenal_Current(a);
        a->heat = fmaxf(0, a->heat - dt * (cd->spread_max * 2.0f + 0.01f));
    }

    /* cambio de arma */
    for (int s = 0; s < 4; s++) if (Input_Pressed((Action)(ACT_SLOT1 + s))) SelectSlot(a, s + 1);
    if (Input_Pressed(ACT_NEXT_WEAPON)) Arsenal_Select(a, (a->current + 1) % a->count);
    if (Input_Pressed(ACT_PREV_WEAPON)) Arsenal_Select(a, (a->current + a->count - 1) % a->count);

    const WeaponDef *d = Arsenal_Current(a);
    WeaponItem *it = Arsenal_CurrentItem(a);

    if (wasCooling && a->cooldown <= 0 && a->phase == PH_READY && d->scope && a->rezoom > 0 && it->mag > 0) {
        a->scopeZoom = a->rezoom;
        a->rezoom = 0;
        Audio_Play("zoom", 0.55f, a->scopeZoom == 2 ? 1.15f : 1.0f);
    }

    switch (a->phase) {
    case PH_EQUIP:
        a->t += dt;
        if (a->t >= a->dur) a->phase = PH_READY;
        break;
    case PH_RELOAD:
        a->t += dt;
        if (a->t >= a->dur) {
            int take = d->mag - it->mag;
            if (take > it->reserve) take = it->reserve;
            it->mag += take; it->reserve -= take;
            a->phase = PH_READY;
        }
        break;
    case PH_ATTACK:
        a->t += dt;
        if (!a->hitDone && a->t >= a->dur * d->hit_delay) { a->hitDone = true; Combat_Melee(w, p, d, a->mode); }
        if (a->t >= a->dur) a->phase = PH_READY;
        break;
    case PH_INSPECT:
        a->t += dt;
        if (a->t >= a->dur || Input_Pressed(ACT_FIRE) || Input_Pressed(ACT_ALT_FIRE) || Input_Pressed(ACT_RELOAD))
            a->phase = PH_READY;
        break;
    case PH_READY:
        if (p->frozen) break; /* fase de compra: no se dispara */
        if (d->kind == WK_MELEE) {
            if (Input_Down(ACT_FIRE)) BeginMelee(a, d, 1);
            else if (Input_Down(ACT_ALT_FIRE)) BeginMelee(a, d, 2);
        } else {
            if (d->scope && Input_Pressed(ACT_ALT_FIRE)) {
                if (a->cooldown > 0) {
                    a->rezoom = a->rezoom ? 0 : 1;
                } else {
                    a->scopeZoom = (a->scopeZoom + 1) % 3;
                    Audio_Play("zoom", 0.55f, a->scopeZoom == 2 ? 1.15f : (a->scopeZoom == 1 ? 1.0f : 0.85f));
                }
            }
            bool want = d->automatic ? Input_Down(ACT_FIRE) : Input_Pressed(ACT_FIRE);
            if (want && a->cooldown <= 0) {
                if (it->mag > 0) FireHitscan(a, it, d, p, w);
                else if (it->reserve > 0) StartReload(a, d);
                else { Arsenal_ClearScope(a); a->cooldown = 0.3f; Audio_Play("dry_fire", 0.6f, 1.0f); }
            }
            if (a->phase == PH_READY && Input_Pressed(ACT_RELOAD) && it->mag < d->mag && it->reserve > 0)
                StartReload(a, d);
        }
        if (a->phase == PH_READY && Input_Pressed(ACT_INSPECT)) {
            Arsenal_ClearScope(a);
            a->phase = PH_INSPECT;
            a->t = 0;
            a->dur = (d->kind == WK_MELEE) ? 2.4f : 2.8f;
        }
        break;
    }
}

/* "A dos": acciones a 18 fps; caminar y mouse siguen suaves */
#define VM_STEP_HZ 18.0f
static float Held(float t) { return floorf(t * VM_STEP_HZ) / VM_STEP_HZ; }
static float HeldKick(float k) {
    if (k <= 0) return 0;
    float e = floorf(((1.0f - k) / 9.0f) * 24.0f) / 24.0f;
    return 1.0f - e * 9.0f;
}

void Arsenal_DrawView(const Arsenal *a, const Player *p) {
    const WeaponDef *d = Arsenal_Current(a);
    if (!d) return;
    ViewModelFn fn = ViewModels_Find(d->model);
    if (!fn) return;
    ViewAnim v;
    memset(&v, 0, sizeof v);
    float th = Held(a->t);
    v.equip = a->phase == PH_EQUIP ? Clamp(th / a->dur, 0, 1) : 1.0f;
    v.kick = HeldKick(a->kick);
    v.shot = a->shots;
    v.reload = a->phase == PH_RELOAD ? Clamp(th / a->dur, 0, 1) : -1.0f;
    v.attackMode = a->phase == PH_ATTACK ? a->mode : 0;
    v.attackU = a->phase == PH_ATTACK ? Clamp(th / a->dur, 0, 1) : 0;
    v.inspectU = a->phase == PH_INSPECT ? Clamp(th / a->dur, 0, 1) : -1.0f;
    v.boltU = ((d->scope || d->pump) && a->phase == PH_READY && a->cooldown > 0 && d->rate > 0.2f)
                  ? Clamp(Held(d->rate - a->cooldown) / d->rate, 0, 1) : -1.0f;
    v.bob = p->bob; v.moveAmt = p->moveAmt; v.swayX = p->swayX; v.swayY = p->swayY; v.time = p->time;
    v.muzzle = d->muzzle;
    ViewModels_Draw(fn, &v);
}