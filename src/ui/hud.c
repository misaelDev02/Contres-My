#include "hud.h"
#include "renderer.h"

static void Tag(int x, int y, int w, int h) {
    DrawRectangle(x + 5, y + 5, w, h, R_INK);          /* sombra dura */
    DrawRectangle(x, y, w, h, R_PAPER);
    DrawRectangleLinesEx((Rectangle){(float)x, (float)y, (float)w, (float)h}, 3, R_INK);
}
static void TextInk(const char *t, int x, int y, int fs, Color c) {
    DrawText(t, x + 2, y + 2, fs, R_INK);
    DrawText(t, x, y, fs, c);
}

#define FEED_MAX 5
typedef struct { char text[64]; float t; } FeedMsg;
static FeedMsg feed[FEED_MAX];

void Hud_Reset(void) { memset(feed, 0, sizeof feed); }

void Hud_Push(const char *msg) {
    for (int i = FEED_MAX - 1; i > 0; i--) feed[i] = feed[i - 1];
    StrCopy(feed[0].text, sizeof feed[0].text, msg);
    feed[0].t = 3.0f;
}

void Hud_Update(float dt) { for (int i = 0; i < FEED_MAX; i++) if (feed[i].t > 0) feed[i].t -= dt; }

static void DrawRadar(const Player *p, const World *w, int W) {
    int cx = W - 95, cy = 95, R = 75;
    DrawCircle(cx, cy, (float)R, (Color){0, 0, 0, 110});
    DrawCircleLines(cx, cy, (float)R, (Color){255, 255, 255, 90});
    DrawLine(cx - R, cy, cx + R, cy, (Color){255, 255, 255, 40});
    DrawLine(cx, cy - R, cx, cy + R, (Color){255, 255, 255, 40});
    Vector3 fwd = {sinf(p->yaw), 0, -cosf(p->yaw)}, right = {cosf(p->yaw), 0, sinf(p->yaw)};
    for (int i = 0; i < w->enemies.count; i++) {
        const Enemy *e = &w->enemies.list[i];
        if (!e->alive) continue;
        if (w->playerTeam && e->team != w->playerTeam && e->bot.spotted <= 0) continue;
        float rx = e->pos.x - p->pos.x, rz = e->pos.z - p->pos.z;
        float f = rx * fwd.x + rz * fwd.z, r = rx * right.x + rz * right.z;
        float px = r * 2.4f, py = -f * 2.4f, len = sqrtf(px * px + py * py);
        if (len > R - 4) { px *= (R - 4) / len; py *= (R - 4) / len; }
        DrawCircle(cx + (int)px, cy + (int)py, 4,
                   e->team ? (e->team == w->playerTeam ? (Color){90, 200, 255, 255} : (Color){235, 60, 50, 255})
                           : (e->def->ai == AI_RANGED ? (Color){255, 170, 40, 255} : (Color){235, 60, 50, 255}));
    }
    DrawTriangle((Vector2){(float)cx, (float)cy - 7}, (Vector2){(float)cx - 5, (float)cy + 5}, (Vector2){(float)cx + 5, (float)cy + 5}, (Color){90, 200, 255, 255});
}

static void DrawScope(int W, int H, int zoom) {
    int cx = W / 2, cy = H / 2;
    float r = H * 0.45f;
    int left = cx - (int)r, right = cx + (int)r, top = cy - (int)r, bot = cy + (int)r;

    /* mascara negra alrededor de la lente circular */
    if (left > 0) DrawRectangle(0, 0, left, H, BLACK);
    if (right < W) DrawRectangle(right, 0, W - right, H, BLACK);
    if (top > 0) DrawRectangle(left, 0, right - left, top, BLACK);
    if (bot < H) DrawRectangle(left, bot, right - left, H - bot, BLACK);

    const int segs = 64;
    for (int i = 0; i < segs; i++) {
        float a0 = (float)i * (2.0f * PI / segs);
        float a1 = (float)(i + 1) * (2.0f * PI / segs);
        float am = 0.5f * (a0 + a1);
        float sx = cosf(am) >= 0 ? (float)right : (float)left;
        float sy = sinf(am) >= 0 ? (float)bot : (float)top;
        Vector2 p0 = {cx + cosf(a0) * r, cy + sinf(a0) * r};
        Vector2 p1 = {cx + cosf(a1) * r, cy + sinf(a1) * r};
        Vector2 corner = {sx, sy};
        DrawTriangle(corner, p1, p0, BLACK);
        DrawTriangle(corner, p0, p1, BLACK);
    }

    /* reticulo tipo Counter-Strike */
    DrawRectangle(left, cy, right - left, 1, (Color){12, 12, 16, 235});
    DrawRectangle(cx, top, 1, bot - top, (Color){12, 12, 16, 235});
    int thickLen = (int)(r * 0.45f);
    DrawRectangle(left, cy - 2, thickLen, 4, BLACK);
    DrawRectangle(right - thickLen, cy - 2, thickLen, 4, BLACK);
    DrawRectangle(cx - 2, bot - thickLen, 4, thickLen, BLACK);
    for (int k = 1; k <= 4; k++) {
        int off = (int)(r * 0.10f * k);
        DrawRectangle(cx + off, cy - 5, 1, 11, BLACK);
        DrawRectangle(cx - off, cy - 5, 1, 11, BLACK);
        DrawRectangle(cx - 5, cy + off, 11, 1, BLACK);
        DrawRectangle(cx - 5, cy - off, 11, 1, BLACK);
    }
    DrawCircle(cx, cy, 2.2f, (Color){238, 54, 150, 230});
    DrawCircleLines(cx, cy, r, (Color){20, 20, 28, 255});
    DrawCircleLines(cx, cy, r - 2.0f, (Color){60, 214, 240, 90});
    TextInk(zoom == 2 ? "2X" : "1X", cx + (int)(r * 0.58f), cy + (int)(r * 0.58f), 20, (Color){60, 214, 240, 240});
}

void Hud_Draw(const Player *p, const World *w, const GameConfig *cfg, Camera3D cam) {
    int W = GetScreenWidth(), H = GetScreenHeight();
    const WeaponDef *d = Arsenal_Current(&p->arsenal);
    const WeaponItem *it = p->arsenal.count ? &p->arsenal.items[p->arsenal.current] : NULL;

    /* barras de vida sobre enemigos */
    Vector3 fwd = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    for (int i = 0; i < w->enemies.count; i++) {
        const Enemy *e = &w->enemies.list[i];
        if (!e->alive) continue;
        Vector3 hpos = V3(e->pos.x, e->pos.y + 2.05f * e->def->scale, e->pos.z);
        Vector3 to = Vector3Subtract(hpos, cam.position);
        if (Vector3Length(to) > 24.0f || Vector3DotProduct(to, fwd) <= 0) continue;
        if (w->playerTeam) {            /* competitivo: barra de rivales solo si los ves */
            float L = Vector3Length(to);
            if (e->team != w->playerTeam && Map_RayDist(&w->map, (Ray){cam.position, Vector3Scale(to, 1.0f / L)}, L, NULL) < L - 0.3f) continue;
        }
        Vector2 sp = GetWorldToScreen(hpos, cam);
        int bw = 44;
        DrawRectangle((int)sp.x - bw / 2, (int)sp.y, bw, 5, (Color){0, 0, 0, 160});
        DrawRectangle((int)sp.x - bw / 2, (int)sp.y, (int)(bw * Clamp(e->hp / e->def->hp, 0, 1)), 5, e->team ? TeamColor(e->team) : (Color){235, 70, 55, 255});
        int tw = MeasureText(e->def->name, 12);
        DrawText(e->def->name, (int)sp.x - tw / 2, (int)sp.y - 14, 12, (Color){255, 255, 255, 200});
    }

    /* mira dinamica / mira telescopica */
    int cx = W / 2, cy = H / 2;
    if (d && d->scope && p->arsenal.scopeZoom > 0) {
        DrawScope(W, H, p->arsenal.scopeZoom);
    } else if (d && d->kind == WK_HITSCAN) {
        float inacc = Arsenal_Inaccuracy(&p->arsenal, p);
        float gap = 4.0f + tanf(inacc) * (H * 0.5f) / tanf(cfg->video.fov * 0.5f * DEG2RAD);
        Color c = R_PAPER;
        DrawRectangle(cx - (int)gap - 9, cy - 1, 9, 2, c);
        DrawRectangle(cx + (int)gap, cy - 1, 9, 2, c);
        DrawRectangle(cx - 1, cy - (int)gap - 9, 2, 9, c);
        DrawRectangle(cx - 1, cy + (int)gap, 2, 9, c);
    } else DrawCircle(cx, cy, 2, (Color){255, 255, 255, 220});
    if (p->hitmarker > 0) {
        Color hc = p->hitHead ? (Color){255, 220, 60, 255} : (Color){255, 60, 60, 255};
        hc.a = (unsigned char)(255 * Clamp(p->hitmarker / 0.22f, 0, 1));
        DrawLineEx((Vector2){(float)cx - 13, (float)cy - 13}, (Vector2){(float)cx - 5, (float)cy - 5}, 2, hc);
        DrawLineEx((Vector2){(float)cx + 13, (float)cy - 13}, (Vector2){(float)cx + 5, (float)cy - 5}, 2, hc);
        DrawLineEx((Vector2){(float)cx - 13, (float)cy + 13}, (Vector2){(float)cx - 5, (float)cy + 5}, 2, hc);
        DrawLineEx((Vector2){(float)cx + 13, (float)cy + 13}, (Vector2){(float)cx + 5, (float)cy + 5}, 2, hc);
    }

    if (p->hurt > 0) {
        unsigned char a = (unsigned char)(150 * fminf(p->hurt / 0.55f, 1.0f));
        DrawRectangleGradientV(0, 0, W, H, (Color){200, 0, 0, a}, (Color){120, 0, 0, (unsigned char)(a / 2)});
    }

    /* vida */
    Color ACCENT = {196, 66, 48, 255};
    Color hpc = p->hp > 35 ? R_INK : ACCENT;
    Tag(20, H - 74, 190, 54);
    DrawText("HP", 34, H - 58, 20, ACCENT);
    DrawText(TextFormat("%d", (int)ceilf(p->hp)), 78, H - 70, 46, hpc);

    /* arma + municion */
    Tag(W - 250, H - 74, 230, 54);
    if (d) {
        int nfs = MeasureText(d->name, 20) > 100 ? 16 : 20;
        DrawText(d->name, W - 238, H - 62 + (20 - nfs) / 2, nfs, ACCENT);
        if (d->kind == WK_HITSCAN && it) {
            Color mc = it->mag <= d->mag / 4 ? ACCENT : R_INK;
            DrawText(TextFormat("%d", it->mag), W - 130, H - 70, 42, mc);
            DrawText(TextFormat("/ %d", it->reserve), W - 78, H - 50, 20, (Color){90, 70, 90, 255});
            if (p->arsenal.phase == PH_RELOAD) {
                float u = Clamp(p->arsenal.t / p->arsenal.dur, 0, 1);
                DrawRectangle(cx - 58, cy + 62, 120, 10, R_INK);
                DrawRectangle(cx - 60, cy + 60, (int)(120 * u), 10, ACCENT);
                DrawRectangleLinesEx((Rectangle){(float)cx - 60, (float)cy + 60, 120, 10}, 2, R_PAPER);
                TextInk("RECARGANDO", cx - MeasureText("RECARGANDO", 14) / 2, cy + 76, 14, R_PAPER);
            }
        }
        for (int i = 0; i < p->arsenal.count; i++) {
            const WeaponDef *wd = p->arsenal.items[i].def;
            bool cur = i == p->arsenal.current;
            TextInk(TextFormat("%d  %s", wd->slot, wd->name), W - 238, H - 112 - (p->arsenal.count - 1 - i) * 22, 18,
                    cur ? ACCENT : R_PAPER);
        }
    }

    DrawRadar(p, w, W);
    DrawText(TextFormat("%s   |   KILLS %d   DEATHS %d   |   [B] TIENDA", w->map.name, p->kills, p->deaths), 12, 10, 18, (Color){255, 255, 255, 220});
    if (cfg->video.show_fps) DrawFPS(12, 34);

    for (int i = 0; i < FEED_MAX; i++) {
        if (feed[i].t <= 0) continue;
        unsigned char a = (unsigned char)(255 * fminf(feed[i].t, 1.0f));
        int tw = MeasureText(feed[i].text, 20);
        DrawText(feed[i].text, W / 2 - tw / 2, 110 + i * 26, 20, (Color){255, 220, 90, a});
    }

    if (p->dead) {
        DrawRectangle(0, 0, W, H, (Color){0, 0, 0, (unsigned char)(fminf(p->deadT, 1.0f) * 150)});
        const char *m = "HAS MUERTO", *m2 = w->playerTeam ? "Reviviras en la siguiente ronda" : "Pulsa BACKSPACE para reaparecer";
        DrawText(m, W / 2 - MeasureText(m, 60) / 2, H / 2 - 50, 60, (Color){230, 50, 40, 255});
        DrawText(m2, W / 2 - MeasureText(m2, 24) / 2, H / 2 + 20, 24, WHITE);
    }
}

void Hud_DrawPause(void) {
    int W = GetScreenWidth(), H = GetScreenHeight();
    DrawRectangle(0, 0, W, H, (Color){0, 0, 0, 170});
    const char *lines[] = {"PAUSA", "ENTER  continuar", "F5  recargar datos (armas, enemigos, mapa, config)",
                           "F6  siguiente mapa", "BACKSPACE  reiniciar", "Q  salir"};
    for (int i = 0; i < 6; i++) {
        int fs = i == 0 ? 56 : 24;
        DrawText(lines[i], W / 2 - MeasureText(lines[i], fs) / 2, H / 2 - 150 + (i == 0 ? 0 : 50 + i * 36), fs,
                 i == 0 ? (Color){255, 200, 80, 255} : WHITE);
    }
}