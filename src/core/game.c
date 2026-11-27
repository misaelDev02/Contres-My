#include "game.h"
#include "input.h"
#include "renderer.h"
#include "audio.h"
#include "fx.h"
#include "hud.h"
#include "combat.h"
#include "rlgl.h"
#include <stdlib.h>

/* ---------- datos ---------- */
static int CmpStr(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

static void ScanMaps(Game *g) {
    g->mapCount = 0;
    FilePathList files = LoadDirectoryFilesEx("data/maps", ".map", false);
    for (unsigned i = 0; i < files.count && g->mapCount < MAX_MAPS; i++)
        StrCopy(g->mapFiles[g->mapCount++], sizeof g->mapFiles[0], GetFileNameWithoutExt(files.paths[i]));
    UnloadDirectoryFiles(files);
    qsort(g->mapFiles, (size_t)g->mapCount, sizeof g->mapFiles[0], CmpStr);
    g->mapIndex = 0;
    for (int i = 0; i < g->mapCount; i++) if (!strcmp(g->mapFiles[i], g->cfg.game.map)) g->mapIndex = i;
}

static bool LoadMap(Game *g, const char *name) {
    return Map_Load(&g->world.map, TextFormat("data/maps/%s.map", name));
}

static void Restart(Game *g) {
    Fx_Reset();
    Hud_Reset();
    if (g->match.active) {
        Match_Start(&g->match, &g->world, &g->player, &g->cfg);
        if (g->match.active) { Renderer_SetFog(g->world.map.sky, g->world.map.fogNear, g->world.map.fogFar); return; }
    }
    g->world.playerTeam = 0;
    Player_Reset(&g->player, &g->world.map, &g->cfg);
    if (g->forceWeapon) {
        const WeaponDef *fw = Weapons_Find(g->forceWeapon);
        if (fw) Arsenal_EquipOrReplace(&g->player.arsenal, fw);
    }
    Enemies_Reset(&g->world.enemies, &g->world.map, &g->cfg, g->player.pos);
    Renderer_SetFog(g->world.map.sky, g->world.map.fogNear, g->world.map.fogFar);
}

/* game.cfg primero; encima settings.cfg (lo que guarda el menu de ajustes). */
static void LoadConfigFiles(Game *g) {
    Ini ini;
    Config_Defaults(&g->cfg);
    Input_Init();
    if (Ini_Load(&ini, "data/game.cfg")) { Config_Apply(&g->cfg, &ini); Input_LoadBindings(&ini); Ini_Free(&ini); }
    if (FileExists("data/settings.cfg") && Ini_Load(&ini, "data/settings.cfg")) { Config_Apply(&g->cfg, &ini); Ini_Free(&ini); }
}

static void SaveSettings(Game *g) {
    const GameConfig *c = &g->cfg;
    const char *txt = TextFormat(
        "# Generado por el menu de ajustes (pisa a game.cfg). Borralo para volver a los valores de game.cfg\n"
        "[video]\nfov=%.0f\nviewmodel_fov=%.0f\nshow_fps=%s\n"
        "[window]\nfullscreen=%s\nvsync=%s\n"
        "[input]\nsensitivity=%.5f\ninvert_y=%s\n"
        "[audio]\nmaster=%.2f\n"
        "[game]\nmap=%s\nmax_enemies=%d\nrespawn_delay=%.1f\n",
        c->video.fov, c->video.vm_fov, c->video.show_fps ? "true" : "false",
        c->window.fullscreen ? "true" : "false", c->window.vsync ? "true" : "false",
        c->input.sensitivity, c->input.invert_y ? "true" : "false",
        c->audio.master, c->game.map, c->game.max_enemies, c->game.respawn_delay);
    SaveFileText("data/settings.cfg", (char *)txt);
}

/* Fullscreen / vsync no se pueden tocar en medio de BeginDrawing: se aplican aqui. */
static void ApplyVideo(Game *g) {
    if (!g->menu.videoDirty) return;
    g->menu.videoDirty = false;
    if (IsWindowFullscreen() != g->cfg.window.fullscreen) ToggleFullscreen();
    if (g->cfg.window.vsync) SetWindowState(FLAG_VSYNC_HINT); else ClearWindowState(FLAG_VSYNC_HINT);
}

/* Recarga TODO lo data-driven sin reiniciar el proceso (F5). */
static void ReloadData(Game *g) {
    LoadConfigFiles(g);
    Audio_SetMaster(g->cfg.audio.master);
    SetTargetFPS(g->cfg.window.fps);
    Weapons_Load("data/weapons.cfg");
    Enemies_LoadDefs("data/enemies.cfg");
    ScanMaps(g);
    LoadMap(g, g->mapFiles[g->mapIndex]);
    Restart(g);
    Hud_Push("Datos recargados");
}

static void SetPlaying(Game *g) {
    g->state = GS_PLAYING;
    DisableCursor();
    Input_SkipMouse();
}

static void SetPaused(Game *g) {
    Arsenal_ClearScope(&g->player.arsenal);
    g->state = GS_PAUSED;
    EnableCursor();
    Menu_Open(&g->menu, MENU_PAUSE);
}

static void SetShop(Game *g) {
    Arsenal_ClearScope(&g->player.arsenal);
    g->state = GS_SHOP;
    EnableCursor();
    Menu_Open(&g->menu, MENU_SHOP);
}

static void SetMainMenu(Game *g) {
    g->state = GS_MENU;
    EnableCursor();
    Menu_Open(&g->menu, MENU_MAIN);
}

static bool SelectMap(Game *g, const char *name) {
    for (int i = 0; i < g->mapCount; i++)
        if (!strcmp(g->mapFiles[i], name)) { if (!LoadMap(g, name)) return false; g->mapIndex = i; return true; }
    return false;
}

static bool StartMatch(Game *g) {
    if (!SelectMap(g, g->cfg.match.map)) { Hud_Push("No existe el mapa del modo competitivo"); return false; }
    g->match.active = true;
    Restart(g);
    return g->match.active;
}

static void ChangeMap(Game *g, int idx) {
    g->match.active = false;
    g->mapIndex = idx;
    StrCopy(g->cfg.game.map, sizeof g->cfg.game.map, g->mapFiles[idx]);
    if (!LoadMap(g, g->mapFiles[idx])) { Hud_Push("No se pudo cargar el mapa"); return; }
    Restart(g);
    Hud_Push(TextFormat("Mapa: %s", g->world.map.name));
}

static void HandleMenuEvent(Game *g, MenuEvent ev) {
    switch (ev) {
    case MEV_PLAY:
        g->match.active = false;
        SelectMap(g, g->cfg.game.map);
        Restart(g); SetPlaying(g);
        break;
    case MEV_PLAY_MATCH:    if (StartMatch(g)) SetPlaying(g); break;
    case MEV_RESUME:        SetPlaying(g); break;
    case MEV_RESTART:       Restart(g); SetPlaying(g); break;
    case MEV_LOAD_MAP:
        ChangeMap(g, g->menu.arg);
        if (g->state == GS_PAUSED) SetPlaying(g);
        break;
    case MEV_TO_MAIN:       SetMainMenu(g); break;
    case MEV_SAVE_SETTINGS: SaveSettings(g); break;
    case MEV_BUY_WEAPON: {
        const WeaponDef *wd = Weapons_At(g->menu.arg);
        if (g->match.active) { Match_Buy(&g->match, &g->player, wd); break; }
        if (wd) {
            Arsenal_EquipOrReplace(&g->player.arsenal, wd);
            Audio_Play("buy", 0.7f, 1.0f);
            Hud_Push(TextFormat("Equipaste %s", wd->name));
        }
        SetPlaying(g);
        break;
    }
    case MEV_QUIT:          g->quit = true; break;
    case MEV_NONE:          break;
    }
}

/* ---------- ciclo de vida ---------- */
bool Game_Init(Game *g, int argc, char **argv) {
    memset(g, 0, sizeof *g);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--frames") && i + 1 < argc) g->maxFrames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--shot") && i + 1 < argc) g->shotPath = argv[++i];
        else if (!strcmp(argv[i], "--weapon") && i + 1 < argc) g->forceWeapon = argv[++i];
        else if (!strcmp(argv[i], "--autofire")) g->autoFire = true;
        else if (!strcmp(argv[i], "--match")) g->startMatch = true;
    }
    if (!FileExists("data/game.cfg")) ChangeDirectory(GetApplicationDirectory());

    LoadConfigFiles(g);

    unsigned flags = 0;
    if (g->cfg.window.msaa > 0) flags |= FLAG_MSAA_4X_HINT;
    if (g->cfg.window.vsync) flags |= FLAG_VSYNC_HINT;
    if (g->cfg.window.fullscreen) flags |= FLAG_FULLSCREEN_MODE;
    SetConfigFlags(flags);
    InitWindow(g->cfg.window.width, g->cfg.window.height, g->cfg.window.title);
    SetTargetFPS(g->cfg.window.fps);
    SetExitKey(KEY_NULL);

    Audio_Init(g->cfg.audio.master);
    Renderer_Init();

    Weapons_Load("data/weapons.cfg");
    Enemies_LoadDefs("data/enemies.cfg");
    ScanMaps(g);
    if (g->mapCount == 0 || !LoadMap(g, g->mapFiles[g->mapIndex])) { TraceLog(LOG_ERROR, "No hay mapas en data/maps"); return false; }
    if (g->startMatch) StartMatch(g);
    if (!g->match.active) Restart(g);
    if (g->autoFire) Input_ForceHeld(ACT_FIRE, true);

    /* modo prueba (--frames): directo a jugar. Normal: pantalla de inicio. */
    if (g->maxFrames > 0 || g->match.active) SetPlaying(g); else SetMainMenu(g);
    return true;
}

void Game_Shutdown(Game *g) {
    Map_Free(&g->world.map);
    Renderer_Shutdown();
    Audio_Shutdown();
    CloseWindow();
}

/* ---------- loop ---------- */
static void Update(Game *g, float dt) {
    if (Input_Pressed(ACT_RESTART) && !g->match.active) Restart(g);
    if (Input_Pressed(ACT_RELOAD_DATA)) ReloadData(g);
    if (Input_Pressed(ACT_NEXT_MAP) && g->mapCount > 1) ChangeMap(g, (g->mapIndex + 1) % g->mapCount);
    Player_Update(&g->player, &g->world, &g->cfg, dt);
    if (g->match.active) Match_Update(&g->match, &g->world, &g->player, &g->cfg, dt);
    else Enemies_Update(&g->world.enemies, &g->world, &g->player, dt);
    Fx_Update(dt);
    Hud_Update(dt);
}

/* Camara que orbita el mapa (fondo del menu principal). */
static void OrbitCamera(const Game *g, Camera3D *cam) {
    float t = (float)GetTime() * 0.12f, R = g->world.map.bounds * 0.55f;
    cam->position = V3(cosf(t) * R, 7.0f, sinf(t) * R);
    cam->target = V3(0, 1.0f, 0);
    cam->up = V3(0, 1, 0);
    cam->fovy = g->cfg.video.fov;
    cam->projection = CAMERA_PERSPECTIVE;
}

static void DrawScene(Game *g, Camera3D *cam, Camera3D *vcam, bool menuBg, bool withFx) {
    Renderer_BeginWorld(cam);
    Map_Draw(&g->world.map);
    if (!menuBg) Enemies_Draw(&g->world.enemies);
    if (!menuBg) Match_DrawWorld(&g->match);
    if (withFx && !menuBg) Fx_Draw();
    Renderer_EndWorld();
    if (!menuBg && !g->player.dead && g->player.arsenal.scopeZoom == 0) {
        Renderer_BeginViewmodel(vcam);
        Arsenal_DrawView(&g->player.arsenal, &g->player);
        Renderer_EndViewmodel();
    }
}

static MenuEvent Draw(Game *g, bool lastFrame) {
    bool menuBg = g->state == GS_MENU;
    Camera3D cam = {0};
    if (menuBg) OrbitCamera(g, &cam);
    else if (g->match.active && g->player.dead && Match_SpectateCam(&g->match, &g->world, &g->cfg, &cam)) { }
    else Player_Camera(&g->player, &g->cfg, &cam);
    Camera3D vcam = {0};
    vcam.target = V3(0, 0, -1); vcam.up = V3(0, 1, 0);
    vcam.fovy = g->cfg.video.vm_fov; vcam.projection = CAMERA_PERSPECTIVE;

    BeginDrawing();
    ClearBackground(g->world.map.sky);
    {
        Color s = g->world.map.sky;
        Color top = {(unsigned char)(s.r * 0.62f), (unsigned char)(s.g * 0.55f), (unsigned char)(fminf(s.b * 0.95f + 30, 255)), 255};
        DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight() / 2, top, s);
    }

    DrawScene(g, &cam, &vcam, menuBg, true);
    if (Renderer_InkBegin()) {
        DrawScene(g, &cam, &vcam, menuBg, false);
        Renderer_InkEnd();
    }

    if (!menuBg) { Hud_Draw(&g->player, &g->world, &g->cfg, cam); Match_DrawHud(&g->match, &g->player, &g->world); }
    g->menu.money = g->match.active ? g->match.money : -1;

    MenuEvent ev = MEV_NONE;
    if (g->state != GS_PLAYING) ev = Menu_Draw(&g->menu, &g->cfg, g->mapFiles, g->mapCount, g->mapIndex, &g->player.arsenal);

    if (lastFrame && g->shotPath) { rlDrawRenderBatchActive(); TakeScreenshot(g->shotPath); }
    EndDrawing();
    return ev;
}

static bool ShopAllowed(Game *g) {
    if (!g->match.active || g->match.phase == MP_BUY) return true;
    Hud_Push("Solo puedes comprar al inicio de la ronda");
    return false;
}

void Game_Run(Game *g) {
    int frame = 0;
    while (!WindowShouldClose() && !g->quit) {
        float dt = fminf(GetFrameTime(), 0.05f);
        if (g->maxFrames > 0) dt = 1.0f / 60.0f;      /* determinista en modo prueba */
        Input_Update();

        if (g->state == GS_PLAYING) {
            if (Input_Pressed(ACT_PAUSE)) SetPaused(g);
            else if (Input_Pressed(ACT_SHOP) && !g->player.dead && ShopAllowed(g)) SetShop(g);
            else Update(g, dt);
        } else if (g->state == GS_SHOP && g->match.active) {     /* el reloj de compras sigue corriendo */
            Match_Update(&g->match, &g->world, &g->player, &g->cfg, dt);
            Fx_Update(dt); Hud_Update(dt);
            if (g->match.phase != MP_BUY) SetPlaying(g);
        } else if (Input_Pressed(ACT_RELOAD_DATA)) {
            ReloadData(g);
        }

        frame++;
        bool last = g->maxFrames > 0 && frame >= g->maxFrames;
        MenuEvent ev = Draw(g, last);
        HandleMenuEvent(g, ev);
        ApplyVideo(g);
        if (last) break;
    }
}