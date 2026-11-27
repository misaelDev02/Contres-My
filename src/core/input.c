#include "input.h"
#include <ctype.h>

typedef struct { bool mouse; int code; } Binding;
typedef struct { const char *name; int code; bool mouse; } KeyName;

static Binding binds[ACT_COUNT];
static bool forced[ACT_COUNT];
static Vector2 mdelta;
static bool skipMouse;
static float wheel;

static const char *ACTION_NAMES[ACT_COUNT] = {
    "forward", "back", "left", "right", "jump", "walk", "fire", "alt_fire", "reload", "inspect", "shop",
    "slot1", "slot2", "slot3", "slot4", "next_weapon", "prev_weapon",
    "restart", "reload_data", "next_map", "pause", "use"};

static const KeyName NAMES[] = {
    {"SPACE", KEY_SPACE, false}, {"SHIFT", KEY_LEFT_SHIFT, false}, {"CTRL", KEY_LEFT_CONTROL, false},
    {"ALT", KEY_LEFT_ALT, false}, {"TAB", KEY_TAB, false}, {"ENTER", KEY_ENTER, false}, {"ESC", KEY_ESCAPE, false},
    {"BACKSPACE", KEY_BACKSPACE, false},
    {"UP", KEY_UP, false}, {"DOWN", KEY_DOWN, false}, {"LEFT", KEY_LEFT, false}, {"RIGHT", KEY_RIGHT, false},
    {"MOUSE_LEFT", MOUSE_BUTTON_LEFT, true}, {"MOUSE_RIGHT", MOUSE_BUTTON_RIGHT, true},
    {"MOUSE_MIDDLE", MOUSE_BUTTON_MIDDLE, true}, {"NONE", 0, false}};

static bool ParseBinding(const char *s, Binding *out) {
    char buf[24];
    size_t i = 0;
    for (; s[i] && i < sizeof buf - 1; i++) buf[i] = (char)toupper((unsigned char)s[i]);
    buf[i] = 0;
    for (size_t k = 0; k < sizeof NAMES / sizeof NAMES[0]; k++)
        if (!strcmp(buf, NAMES[k].name)) { out->mouse = NAMES[k].mouse; out->code = NAMES[k].code; return true; }
    if (i == 1 && isalnum((unsigned char)buf[0])) { out->mouse = false; out->code = buf[0]; return true; }
    if (buf[0] == 'F' && i >= 2 && i <= 3) {
        int n = atoi(buf + 1);
        if (n >= 1 && n <= 12) { out->mouse = false; out->code = KEY_F1 + n - 1; return true; }
    }
    return false;
}

void Input_Init(void) {
    memset(binds, 0, sizeof binds);
    memset(forced, 0, sizeof forced);
    binds[ACT_FORWARD] = (Binding){false, KEY_W};  binds[ACT_BACK] = (Binding){false, KEY_S};
    binds[ACT_LEFT] = (Binding){false, KEY_A};     binds[ACT_RIGHT] = (Binding){false, KEY_D};
    binds[ACT_JUMP] = (Binding){false, KEY_SPACE}; binds[ACT_WALK] = (Binding){false, KEY_LEFT_SHIFT};
    binds[ACT_FIRE] = (Binding){true, MOUSE_BUTTON_LEFT};
    binds[ACT_ALT_FIRE] = (Binding){true, MOUSE_BUTTON_RIGHT};
    binds[ACT_RELOAD] = (Binding){false, KEY_R};   binds[ACT_INSPECT] = (Binding){false, KEY_T};
    binds[ACT_SHOP] = (Binding){false, KEY_B};
    binds[ACT_SLOT1] = (Binding){false, KEY_ONE};  binds[ACT_SLOT2] = (Binding){false, KEY_TWO};
    binds[ACT_SLOT3] = (Binding){false, KEY_THREE}; binds[ACT_SLOT4] = (Binding){false, KEY_FOUR};
    binds[ACT_NEXT_WEAPON] = (Binding){false, KEY_E}; binds[ACT_PREV_WEAPON] = (Binding){false, KEY_Q};
    binds[ACT_RESTART] = (Binding){false, KEY_BACKSPACE};
    binds[ACT_RELOAD_DATA] = (Binding){false, KEY_F5};
    binds[ACT_NEXT_MAP] = (Binding){false, KEY_F6};
    binds[ACT_PAUSE] = (Binding){false, KEY_ESCAPE};
    binds[ACT_USE] = (Binding){false, KEY_F};
}
void Input_LoadBindings(const Ini *ini) {
    const IniSection *s = Ini_Find(ini, "keys");
    for (int a = 0; a < ACT_COUNT; a++) {
        const char *v = Ini_Str(s, ACTION_NAMES[a], NULL);
        if (!v) continue;
        Binding b;
        if (ParseBinding(v, &b)) binds[a] = b;
        else TraceLog(LOG_WARNING, "INPUT: tecla desconocida '%s' para %s", v, ACTION_NAMES[a]);
    }
}

void Input_Update(void) {
    mdelta = GetMouseDelta();
    if (skipMouse) { mdelta = (Vector2){0, 0}; skipMouse = false; }
    wheel = GetMouseWheelMove();
}

bool Input_Down(Action a) {
    if (forced[a]) return true;
    Binding b = binds[a];
    return b.mouse ? IsMouseButtonDown(b.code) : (b.code && IsKeyDown(b.code));
}

bool Input_Pressed(Action a) {
    Binding b = binds[a];
    if (a == ACT_NEXT_WEAPON && wheel < 0) return true;
    if (a == ACT_PREV_WEAPON && wheel > 0) return true;
    if (forced[a]) return false;   /* un "held" forzado no genera pulsaciones nuevas */
    return b.mouse ? IsMouseButtonPressed(b.code) : (b.code && IsKeyPressed(b.code));
}

Vector2 Input_MouseDelta(void) { return mdelta; }
void Input_SkipMouse(void) { skipMouse = true; }
void Input_ForceHeld(Action a, bool on) { forced[a] = on; }
