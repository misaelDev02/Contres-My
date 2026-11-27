#include "menu.h"
#include "input.h"
#include "audio.h"

static const Color ACC = {255, 200, 80, 255};

/* estado del frame (el menu es de un solo hilo, un solo uso a la vez) */
static Menu *M;
static int cid;
static float baseY, colX, colW, rowH;
static bool mouseMoved;
static MenuEvent ev;
static bool wantGo;
static MenuScreen goTo;

static void Go(MenuScreen s) { wantGo = true; goTo = s; }

static Rectangle Row(int id) { return (Rectangle){colX, baseY + id * rowH, colW, rowH - 6}; }

static bool Hot(Rectangle r, int id) {
    if (mouseMoved && CheckCollisionPointRec(GetMousePosition(), r)) M->sel = id;
    return M->sel == id;
}
static bool KeyStep(int key) { return IsKeyPressed(key) || IsKeyPressedRepeat(key); }
static int  Dir(void) { return (KeyStep(KEY_RIGHT) || KeyStep(KEY_D)) - (KeyStep(KEY_LEFT) || KeyStep(KEY_A)); }

static void RowBg(Rectangle r, bool sel) {
    DrawRectangleRec(r, sel ? (Color){255, 200, 80, 235} : (Color){255, 255, 255, 26});
}

static bool Button(const char *label) {
    int id = cid++;
    Rectangle r = Row(id);
    bool sel = Hot(r, id);
    RowBg(r, sel);
    int fs = 24;
    DrawText(label, (int)(r.x + r.width / 2 - MeasureText(label, fs) / 2), (int)(r.y + (r.height - fs) / 2), fs,
             sel ? BLACK : WHITE);
    bool hover = CheckCollisionPointRec(GetMousePosition(), r);
    return sel && ((hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ENTER));
}

static bool Toggle(const char *label, bool *v) {
    int id = cid++;
    Rectangle r = Row(id);
    bool sel = Hot(r, id);
    RowBg(r, sel);
    Color c = sel ? BLACK : WHITE;
    int fs = 22, ty = (int)(r.y + (r.height - fs) / 2);
    DrawText(label, (int)r.x + 16, ty, fs, c);
    const char *val = *v ? "SI" : "NO";
    DrawText(val, (int)(r.x + r.width - 20 - MeasureText(val, fs)), ty, fs, c);
    bool hover = CheckCollisionPointRec(GetMousePosition(), r);
    bool hit = sel && ((hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ENTER) || Dir() != 0);
    if (hit) *v = !*v;
    return hit;
}

/* fmt recibe el valor ya escalado (ej. porcentaje). */
static bool Slider(const char *label, float *v, float lo, float hi, float step, const char *fmt) {
    int id = cid++;
    Rectangle r = Row(id);
    bool sel = Hot(r, id);
    RowBg(r, sel);
    Color c = sel ? BLACK : WHITE;
    int fs = 22, ty = (int)(r.y + (r.height - fs) / 2);
    DrawText(label, (int)r.x + 16, ty, fs, c);

    Rectangle bar = {r.x + r.width * 0.46f, r.y + r.height / 2 - 4, r.width * 0.38f, 8};
    Rectangle grab = {bar.x - 8, r.y, bar.width + 16, r.height};
    float old = *v;

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(), grab)) M->drag = id + 1;
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) M->drag = 0;
    if (M->drag == id + 1) {
        float t = Clamp((GetMouseX() - bar.x) / bar.width, 0, 1);
        *v = lo + roundf(t * (hi - lo) / step) * step;
        M->sel = id;
    }
    if (sel && M->drag == 0) *v += (float)Dir() * step;
    *v = Clamp(*v, lo, hi);

    float t = (*v - lo) / (hi - lo);
    DrawRectangleRec(bar, sel ? (Color){0, 0, 0, 90} : (Color){255, 255, 255, 60});
    DrawRectangle((int)bar.x, (int)bar.y, (int)(bar.width * t), 8, sel ? BLACK : ACC);
    DrawCircle((int)(bar.x + bar.width * t), (int)(bar.y + 4), 9, sel ? BLACK : WHITE);
    const char *txt = TextFormat(fmt, *v);
    DrawText(txt, (int)(r.x + r.width - 20 - MeasureText(txt, fs)), ty, fs, c);
    return fabsf(*v - old) > 1e-6f;
}

static void Header(const char *title, const char *sub) {
    int W = GetScreenWidth();
    bool big = M->screen == MENU_MAIN;
    int fs = big ? 96 : 56;
    DrawText(title, W / 2 - MeasureText(title, fs) / 2 + 3, 53 + 3, fs, (Color){0, 0, 0, 160});
    DrawText(title, W / 2 - MeasureText(title, fs) / 2, 53, fs, ACC);
    if (sub) DrawText(sub, W / 2 - MeasureText(sub, 22) / 2, 53 + fs + 6, 22, (Color){255, 255, 255, 200});
}

void Menu_Open(Menu *m, MenuScreen root) {
    m->root = root; m->screen = root;
    m->sel = 0; m->drag = 0; m->justOpened = true;
}

MenuEvent Menu_Draw(Menu *m, GameConfig *cfg, char (*mapNames)[64], int mapCount, int curMap, const Arsenal *arsenal) {
    M = m; ev = MEV_NONE; wantGo = false; cid = 0;
    int W = GetScreenWidth(), H = GetScreenHeight();
    bool allowBack = !m->justOpened;
    m->justOpened = false;

    Vector2 md = GetMouseDelta();
    mouseMoved = fabsf(md.x) + fabsf(md.y) > 0.5f;

    /* navegacion por teclado (usa el numero de items del frame anterior) */
    if (m->itemCount > 0 && m->drag == 0) {
        if (KeyStep(KEY_DOWN) || KeyStep(KEY_S)) m->sel = (m->sel + 1) % m->itemCount;
        if (KeyStep(KEY_UP) || KeyStep(KEY_W)) m->sel = (m->sel + m->itemCount - 1) % m->itemCount;
    }
    if (m->sel >= m->itemCount && m->itemCount > 0) m->sel = m->itemCount - 1;

    /* fondo */
    DrawRectangle(0, 0, W, H, (Color){0, 0, 0, m->root == MENU_MAIN ? 120 : 170});

    /* volver con ESC (o cerrar tienda con B) */
    if (allowBack && Input_Pressed(ACT_PAUSE)) {
        if (m->screen == MENU_SETTINGS) { ev = MEV_SAVE_SETTINGS; Go(m->root); }
        else if (m->screen == MENU_MAPS) Go(m->root);
        else if (m->root == MENU_PAUSE || m->root == MENU_SHOP) ev = MEV_RESUME;
    }
    if (allowBack && m->screen == MENU_SHOP && Input_Pressed(ACT_SHOP)) ev = MEV_RESUME;

    colW = 420; rowH = 52; baseY = 230; colX = W / 2.0f - colW / 2;

    switch (m->screen) {
    case MENU_MAIN:
        Header("CS PROTO", mapCount > 0 ? TextFormat("Mapa: %s", mapNames[curMap]) : NULL);
        baseY = 280;
        if (Button("JUGAR")) ev = MEV_PLAY;
        if (Button("COMPETITIVO 5v5")) ev = MEV_PLAY_MATCH;
        if (Button("MAPAS")) Go(MENU_MAPS);
        if (Button("AJUSTES")) Go(MENU_SETTINGS);
        if (Button("SALIR")) ev = MEV_QUIT;
        break;

    case MENU_PAUSE:
        Header("PAUSA", NULL);
        if (Button("CONTINUAR")) ev = MEV_RESUME;
        if (Button("REINICIAR")) ev = MEV_RESTART;
        if (Button("MAPAS")) Go(MENU_MAPS);
        if (Button("AJUSTES")) Go(MENU_SETTINGS);
        if (Button("MENU PRINCIPAL")) ev = MEV_TO_MAIN;
        if (Button("SALIR")) ev = MEV_QUIT;
        break;

    case MENU_MAPS: {
        Header("MAPAS", "Pon un .map en data/maps y aparece aqui");
        baseY = 190;
        rowH = fminf(52, (H - baseY - 50) / (float)(mapCount + 1));
        for (int i = 0; i < mapCount; i++) {
            if (Button(TextFormat("%s%s", mapNames[i], i == curMap ? "   (actual)" : ""))) {
                m->arg = i; ev = MEV_LOAD_MAP;
                if (m->root == MENU_MAIN) Go(MENU_MAIN);
            }
        }
        if (Button("VOLVER")) Go(m->root);
        break;
    }

    case MENU_SETTINGS: {
        Header("AJUSTES", NULL);
        colW = 660; colX = W / 2.0f - colW / 2; baseY = 150; rowH = fminf(46, (H - baseY - 40) / 11.0f);
        float v;

        v = cfg->input.sensitivity * 1000.0f;
        if (Slider("Sensibilidad", &v, 0.2f, 6.0f, 0.1f, "%.1f")) cfg->input.sensitivity = v / 1000.0f;
        Toggle("Invertir eje Y", &cfg->input.invert_y);
        Slider("Campo de vision (FOV)", &cfg->video.fov, 50, 110, 1, "%.0f");
        Slider("FOV del arma", &cfg->video.vm_fov, 40, 90, 1, "%.0f");
        v = cfg->audio.master * 100.0f;
        if (Slider("Volumen", &v, 0, 100, 5, "%.0f%%")) { cfg->audio.master = v / 100.0f; Audio_SetMaster(cfg->audio.master); }
        Toggle("Mostrar FPS", &cfg->video.show_fps);
        if (Toggle("Pantalla completa", &cfg->window.fullscreen)) m->videoDirty = true;
        if (Toggle("VSync", &cfg->window.vsync)) m->videoDirty = true;
        v = (float)cfg->game.max_enemies;
        if (Slider("Enemigos maximos (al reiniciar)", &v, 0, 16, 1, "%.0f")) cfg->game.max_enemies = (int)v;
        Slider("Respawn enemigos (seg)", &cfg->game.respawn_delay, 0.5f, 10, 0.5f, "%.1f");
        if (Button("VOLVER")) { ev = MEV_SAVE_SETTINGS; Go(m->root); }
        break;
    }

    case MENU_SHOP: {
        Header("TIENDA DE ARMAS", m->money >= 0 ? TextFormat("Dinero: $%d - elige un arma (1-6 o clic)", m->money) : "Elige un arma para reemplazar su slot (1-6 o clic)");
        colW = 640; colX = W / 2.0f - colW / 2; rowH = 48;
        float y = 162;
        int total = Weapons_Count(), keyNum = 0;
        for (int slot = 1; slot <= 2; slot++) {
            DrawText(slot == 1 ? "ARMAS GRANDES (Slot 1 - reemplaza rifle)" : "SECUNDARIAS (Slot 2 - reemplaza pistola)",
                     (int)colX, (int)y, 18, ACC);
            y += 26;
            for (int i = 0; i < total; i++) {
                const WeaponDef *wd = Weapons_At(i);
                if (!wd || wd->slot != slot || wd->kind == WK_MELEE) continue;
                keyNum++;
                bool owned = false;
                if (arsenal) {
                    for (int k = 0; k < arsenal->count; k++)
                        if (arsenal->items[k].def == wd) owned = true;
                }
                int id = cid++;
                Rectangle r = {colX, y, colW, rowH - 6};
                y += rowH;
                bool sel = Hot(r, id);
                RowBg(r, sel);
                Color tc = sel ? BLACK : WHITE;
                Color sub = sel ? (Color){30, 30, 40, 255} : (Color){200, 200, 220, 220};
                int ty = (int)(r.y + (r.height - 22) / 2);
                const char *left = m->money >= 0
                    ? TextFormat("[%d]  %s   $%d%s", keyNum, wd->name, wd->price, owned ? "  (EQUIPADA)" : "")
                    : TextFormat("[%d]  %s%s", keyNum, wd->name, owned ? "   (EQUIPADA)" : "");
                const char *stats = wd->scope
                    ? TextFormat("DMG %.0f   %d/%d   MIRA 2X", wd->damage, wd->mag, wd->reserve)
                    : (wd->pellets > 1
                        ? TextFormat("DMG %.0fx%d   %d/%d", wd->damage, wd->pellets, wd->mag, wd->reserve)
                        : TextFormat("DMG %.0f   %d/%d%s", wd->damage, wd->mag, wd->reserve, wd->automatic ? "   AUTO" : ""));
                DrawText(left, (int)r.x + 16, ty, 22, owned && !sel ? ACC : (m->money >= 0 && wd->price > m->money ? (Color){235, 90, 80, 255} : tc));
                DrawText(stats, (int)(r.x + r.width - 18 - MeasureText(stats, 18)), ty + 2, 18, sub);
                bool hover = CheckCollisionPointRec(GetMousePosition(), r);
                bool quick = keyNum <= 9 && IsKeyPressed(KEY_ONE + keyNum - 1);
                if (quick || (sel && ((hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_ENTER)))) {
                    m->arg = i; ev = MEV_BUY_WEAPON;
                }
            }
            y += 12;
        }
        baseY = y - cid * rowH;
        if (Button("CERRAR  [B / ESC]")) ev = MEV_RESUME;
        break;
    }
    }

    const char *hint = m->screen == MENU_SHOP
        ? "Clic / ENTER / 1-6: equipar arma    W/S: navegar    B o ESC: cerrar"
        : "Raton o W/S: navegar    ENTER / clic: elegir    A/D: ajustar    ESC: volver";
    DrawText(hint, W / 2 - MeasureText(hint, 18) / 2, H - 34, 18, (Color){255, 255, 255, 140});

    m->itemCount = cid;
    if (wantGo) { m->screen = goTo; m->sel = 0; m->drag = 0; }
    return ev;
}