#include "viewmodels.h"
#include "renderer.h"
#include "rlgl.h"

/* =====================================================================
 *  PALETA "TINTA + PAPEL + NEON"
 * ===================================================================== */
static const Color K_GLOVE   = { 34,  30,  58, 255};
static const Color K_GLOVE_HI= { 70,  64, 108, 255};
static const Color K_SLEEVE  = { 66,  62, 150, 255};
static const Color K_CUFF    = {246, 232, 200, 255};
static const Color K_MAGENTA = {238,  54, 150, 255};
static const Color K_CYAN    = { 60, 214, 240, 255};
static const Color K_GOLD    = {255, 198,  70, 255};

/* =====================================================================
 *  ESTADO DE DIBUJO
 *  gDry   : solo calcula la pose (para medir movimiento), no dibuja
 *  gGhost : dibuja el eco/misprint en un color plano con alpha
 * ===================================================================== */
typedef struct { float tx, ty, tz, yaw, pit, rol, piv; } Pose;

static bool  gDry = false, gGhost = false;
static Color gGhostCol = {255, 255, 255, 255};
static Pose  gPose;

static inline Color Ink(Color c) { return gGhost ? gGhostCol : c; }

static void Box(float x, float y, float z, float w, float h, float l, Color c) {
    if (gDry) return;
    DrawCube((Vector3){x, y, z}, w, h, l, Ink(c));
}
static void Cyl(float x0, float y0, float z0, float x1, float y1, float z1, float r0, float r1, int sides, Color c) {
    if (gDry) return;
    DrawCylinderEx((Vector3){x0, y0, z0}, (Vector3){x1, y1, z1}, r0, r1, sides, Ink(c));
}
static void Ball(float x, float y, float z, float r, Color c) {
    if (gDry) return;
    DrawSphereEx((Vector3){x, y, z}, r, 5, 8, Ink(c));
}
static void Tri(Vector3 a, Vector3 b, Vector3 c, Color col) {
    if (gDry) return;
    R_Tri2(a, b, c, Ink(col));
}
static void Quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color col) {
    if (gDry) return;
    R_Quad2(a, b, c, d, Ink(col));
}

/* =====================================================================
 *  UTILIDADES DE ANIMACION
 * ===================================================================== */
static float H01(unsigned n) {          /* hash 0..1 determinista */
    n = n * 747796405u + 2891336453u;
    n = ((n >> ((n >> 28u) + 4u)) ^ n) * 277803737u;
    n = (n >> 22u) ^ n;
    return (float)(n & 0xFFFFFFu) / 16777216.0f;
}
static float EaseOutBack(float x) {
    const float c1 = 1.70158f, c3 = c1 + 1.0f;
    x = Clamp(x, 0, 1) - 1.0f;
    return 1.0f + c3 * x * x * x + c1 * x * x;
}
static float EaseInOutBack(float x) {   /* anticipacion + sobrepaso */
    const float c1 = 1.70158f, c2 = c1 * 1.525f;
    x = Clamp(x, 0, 1);
    return x < 0.5f ? (powf(2 * x, 2) * ((c2 + 1) * 2 * x - c2)) / 2
                    : (powf(2 * x - 2, 2) * ((c2 + 1) * (x * 2 - 2) + c2) + 2) / 2;
}
static float Pulse(float u, float a, float b) {   /* 0->1->0 entre a y b */
    if (u <= a || u >= b) return 0;
    return sinf((u - a) / (b - a) * PI);
}

/* Keyframes de pose (offsets). Interpolacion Catmull-Rom => movimiento fluido con sobrepaso. */
typedef struct { float u; float v[6]; } Key;   /* v = tx ty tz yaw pitch roll */

static void KeyEval(const Key *k, int n, float u, float out[6]) {
    if (u <= k[0].u) { memcpy(out, k[0].v, sizeof(float) * 6); return; }
    if (u >= k[n - 1].u) { memcpy(out, k[n - 1].v, sizeof(float) * 6); return; }
    int i = 0;
    while (i < n - 2 && u > k[i + 1].u) i++;
    float h = k[i + 1].u - k[i].u, s = (u - k[i].u) / h, s2 = s * s, s3 = s2 * s;
    float h00 = 2 * s3 - 3 * s2 + 1, h10 = s3 - 2 * s2 + s, h01 = -2 * s3 + 3 * s2, h11 = s3 - s2;
    for (int c = 0; c < 6; c++) {
        float m0 = i > 0 ? (k[i + 1].v[c] - k[i - 1].v[c]) / (k[i + 1].u - k[i - 1].u) : 0.0f;
        float m1 = i + 2 < n ? (k[i + 2].v[c] - k[i].v[c]) / (k[i + 2].u - k[i].u) : 0.0f;
        out[c] = h00 * k[i].v[c] + h10 * h * m0 + h01 * k[i + 1].v[c] + h11 * h * m1;
    }
}
static void AddKeys(Pose *p, const Key *k, int n, float u) {
    float o[6];
    KeyEval(k, n, u, o);
    p->tx += o[0]; p->ty += o[1]; p->tz += o[2]; p->yaw += o[3]; p->pit += o[4]; p->rol += o[5];
}

/* Pose comun: respirar, caminar, inercia del mouse, sacar arma, disparo, recarga, inspeccion */
static void Pose_Common(Pose *p, const ViewAnim *a, bool gun,
                        const Key *rk, int rn, const Key *ik, int in) {
    float br = sinf(a->time * 1.7f);
    p->ty += br * 0.0018f; p->pit += br * 0.25f;                   /* respiracion */
    p->ty += sinf(a->bob * 2.0f) * 0.011f * a->moveAmt;           /* caminar: ocho */
    p->tx += cosf(a->bob) * 0.009f * a->moveAmt;
    p->rol += cosf(a->bob) * 1.6f * a->moveAmt;
    p->yaw += sinf(a->bob) * 1.0f * a->moveAmt;
    p->tz += a->moveAmt * 0.008f;
    p->tx += a->swayX; p->ty += a->swayY;                         /* inercia del mouse */
    p->yaw -= a->swayX * 60.0f; p->rol -= a->swayX * 40.0f; p->pit -= a->swayY * 30.0f;

    float inv = 1.0f - EaseOutBack(a->equip);                     /* sacar arma con rebote */
    p->ty -= inv * 0.55f; p->pit -= inv * 28.0f; p->tx += inv * 0.10f; p->rol += inv * 14.0f;
    if (!gun) {
        if (a->inspectU >= 0 && ik) AddKeys(p, ik, in, a->inspectU);
        return;
    }

    float k = a->kick, k2 = k * k;                                /* disparo: sube + retrocede + roll */
    float dir = (a->shot & 1) ? 1.0f : -1.0f, h = H01((unsigned)a->shot * 7919u);
    p->tz += k2 * 0.075f; p->ty += k2 * 0.012f; p->pit += k2 * 5.5f;
    p->rol += dir * (1.5f + 2.5f * h) * k2; p->yaw += (h - 0.5f) * 3.0f * k2; p->tx += dir * 0.004f * k2;

    if (a->reload >= 0 && rk) AddKeys(p, rk, rn, a->reload);
    if (a->inspectU >= 0 && ik) AddKeys(p, ik, in, a->inspectU);
}

static void Pose_Push(const Pose *p) {
    gPose = *p;
    rlPushMatrix();
    rlTranslatef(p->tx, p->ty, p->tz);
    rlTranslatef(0, 0, p->piv);
    rlRotatef(p->yaw, 0, 1, 0);
    rlRotatef(p->pit, 1, 0, 0);
    rlRotatef(p->rol, 0, 0, 1);
    rlTranslatef(0, 0, -p->piv);
}

/* posicion de un punto del arma ya transformado (para medir movimiento) */
static Vector3 PoseApply(const Pose *p, Vector3 v) {
    Matrix m = MatrixTranslate(0, 0, -p->piv);
    m = MatrixMultiply(m, MatrixRotateZ(p->rol * DEG2RAD));
    m = MatrixMultiply(m, MatrixRotateX(p->pit * DEG2RAD));
    m = MatrixMultiply(m, MatrixRotateY(p->yaw * DEG2RAD));
    m = MatrixMultiply(m, MatrixTranslate(p->tx, p->ty, p->tz + p->piv));
    return Vector3Transform(v, m);
}

/* =====================================================================
 *  EFECTOS: estrella de disparo estilo comic
 * ===================================================================== */
static void Star(float cx, float cy, float cz, float r, int pts, float ang, unsigned seed, Color c) {
    if (gDry) return;
    Vector3 ctr = {cx, cy, cz};
    for (int i = 0; i < pts * 2; i++) {
        float a0 = ang + (float)i * PI / pts, a1 = ang + (float)(i + 1) * PI / pts;
        float r0 = (i & 1) ? r * 0.40f : r * (0.75f + 0.5f * H01(seed + (unsigned)i));
        float r1 = ((i + 1) & 1) ? r * 0.40f : r * (0.75f + 0.5f * H01(seed + (unsigned)i + 1));
        if (i + 1 == pts * 2) r1 = r * 0.40f;
        Tri(ctr, (Vector3){cx + cosf(a0) * r0, cy + sinf(a0) * r0, cz},
                 (Vector3){cx + cosf(a1) * r1, cy + sinf(a1) * r1, cz}, c);
    }
}

static void Flash(Vector3 at, float s, const ViewAnim *a) {
    unsigned seed = (unsigned)(a->time * 24.0f) * 31u + (unsigned)a->shot * 17u;   /* "hierve" a 24 fps */
    float ang = H01(seed) * PI;
    Star(at.x, at.y, at.z + 0.002f, s * 2.9f, 7, ang, seed, K_MAGENTA);
    Star(at.x, at.y, at.z + 0.004f, s * 2.2f, 7, ang + 0.2f, seed + 9u, K_GOLD);
    Star(at.x, at.y, at.z + 0.006f, s * 1.3f, 6, ang - 0.3f, seed + 21u, K_CUFF);
    Cyl(at.x, at.y, at.z, at.x, at.y, at.z - s * 4.5f, s * 0.55f, 0.0f, 6, K_GOLD);     /* lengua de fuego */
}

/* =====================================================================
 *  MANOS Y BRAZOS (reutilizables)
 * ===================================================================== */
/* antebrazo: se dibuja dentro de una matriz ya orientada; z+ = hacia el codo */
static void Forearm(float len, float thick) {
    Box(0, 0, len * 0.5f, thick, thick, len, K_SLEEVE);
    Box(0, 0, 0.012f, thick * 1.10f, thick * 1.10f, 0.028f, K_CUFF);       /* punio */
    Box(0, 0, 0.044f, thick * 1.05f, thick * 1.05f, 0.012f, K_MAGENTA);
}

/* dedos como cilindros horizontales (envuelven una empunadura) */
static void Fingers(float x, float y, float z, float len, float r, int n, float dy, float dz) {
    for (int i = 0; i < n; i++)
        Cyl(x - len * 0.5f, y + i * dy, z + i * dz, x + len * 0.5f, y + i * dy, z + i * dz, r, r, 6, i & 1 ? K_GLOVE_HI : K_GLOVE);
}

/* =====================================================================
 *  CUCHILLO
 * ===================================================================== */
static void KnifeBlade(void) {
    const float t = 0.006f;
    Color steel = {172, 182, 204, 255}, bevel = {236, 242, 255, 255};
    Color fuller = {118, 126, 150, 255}, spineC = {92, 98, 120, 255};
    Vector2 A = {0.025f, 0.00f}, B = {0.025f, -0.32f}, C = {-0.005f, -0.43f};
    Vector2 D = {-0.030f, -0.30f}, E = {-0.030f, 0.00f}, R = {-0.005f, 0.00f};
    for (int s = -1; s <= 1; s += 2) {
        float y = s * t;
        Quad((Vector3){A.x, y, A.y}, (Vector3){B.x, y, B.y}, (Vector3){C.x, y, C.y}, (Vector3){R.x, y, R.y}, steel);
        Quad((Vector3){R.x, y, R.y}, (Vector3){C.x, y, C.y}, (Vector3){D.x, 0, D.y}, (Vector3){E.x, 0, E.y}, bevel);
        float yf = y * 1.12f;
        Quad((Vector3){0.016f, yf, -0.03f}, (Vector3){0.016f, yf, -0.25f},
             (Vector3){0.006f, yf, -0.25f}, (Vector3){0.006f, yf, -0.03f}, fuller);
        /* sierra en el lomo */
        for (int i = 0; i < 4; i++)
            Tri((Vector3){0.025f, y, -0.10f - i * 0.038f}, (Vector3){0.025f, y, -0.125f - i * 0.038f},
                (Vector3){0.036f, y, -0.125f - i * 0.038f}, spineC);
    }
    Quad((Vector3){A.x, t, A.y}, (Vector3){B.x, t, B.y}, (Vector3){B.x, -t, B.y}, (Vector3){A.x, -t, A.y}, spineC);
    Quad((Vector3){B.x, t, B.y}, (Vector3){C.x, t, C.y}, (Vector3){C.x, -t, C.y}, (Vector3){B.x, -t, B.y}, spineC);
}

static void KnifeParts(void) {
    Color grip = {40, 34, 54, 255}, brass = {255, 198, 70, 255};
    /* antebrazo */
    Box(0, 0, 0.62f, 0.10f, 0.10f, 0.95f, K_SLEEVE);
    Box(0, 0, 0.17f, 0.108f, 0.108f, 0.028f, K_CUFF);
    Box(0, 0, 0.145f, 0.104f, 0.104f, 0.012f, K_MAGENTA);
    Box(0, 0, 0.18f, 0.085f, 0.085f, 0.06f, K_GLOVE);
    /* mango con envoltura alternada */
    Cyl(0, 0, 0.215f, 0, 0, -0.005f, 0.021f, 0.019f, 8, grip);
    for (int i = 0; i < 6; i++)
        Cyl(0, 0, 0.19f - i * 0.036f, 0, 0, 0.172f - i * 0.036f, 0.0235f, 0.0235f, 8, (i & 1) ? K_MAGENTA : K_GLOVE_HI);
    Ball(0, 0, 0.222f, 0.028f, brass);                                    /* pomo */
    Cyl(0, 0, 0.002f, 0, 0, -0.012f, 0.026f, 0.026f, 8, brass);
    Box(0, 0, -0.012f, 0.100f, 0.030f, 0.020f, brass);                    /* guarda */
    Ball(0.052f, 0, -0.012f, 0.015f, brass);
    Ball(-0.052f, 0, -0.012f, 0.015f, brass);
    /* mano: dedos sobre el mango */
    Fingers(0, -0.035f, 0.045f, 0.075f, 0.0125f, 4, -0.0f, -0.030f);
    Cyl(0.030f, 0.030f, 0.075f, 0.026f, 0.034f, 0.010f, 0.013f, 0.011f, 6, K_GLOVE);   /* pulgar */
    Box(0, 0.032f, 0.105f, 0.075f, 0.04f, 0.10f, K_GLOVE);
    KnifeBlade();
}

static const Key KNIFE_INSPECT[] = {
    {0.00f, { 0.00f,  0.00f, 0.00f,  0,  0,   0}},
    {0.12f, { 0.02f, -0.04f, 0.04f,  0,  8, -10}},
    {0.30f, {-0.14f,  0.10f, 0.10f, 35, 20,  30}},
    {0.46f, {-0.15f,  0.11f, 0.11f, 42, 24, 120}},
    {0.62f, {-0.13f,  0.12f, 0.10f, 30, 18, 300}},
    {0.76f, {-0.10f,  0.09f, 0.08f, 20, 12, 378}},
    {0.90f, { 0.01f, -0.01f, 0.01f,  0, -3, 354}},
    {1.00f, { 0.00f,  0.00f, 0.00f,  0,  0, 360}},
};

static void VM_Knife(const ViewAnim *a) {
    Pose p = {0.30f, -0.27f, -0.58f, 12.0f, 8.0f, 90.0f, -0.10f};
    Pose_Common(&p, a, false, NULL, 0, KNIFE_INSPECT, (int)(sizeof KNIFE_INSPECT / sizeof KNIFE_INSPECT[0]));
    if (a->attackMode == 1) {                       /* slash con anticipacion y sobrepaso */
        float u = a->attackU, e = EaseInOutBack(u), arc = sinf(u * PI);
        p.tx = Lerp(0.46f, -0.06f, e); p.ty = -0.30f + 0.10f * arc; p.tz = -0.55f - 0.12f * arc;
        p.yaw = Lerp(-35.0f, 75.0f, e); p.pit = 8.0f + 18.0f * arc; p.rol = 90.0f + Lerp(-30.0f, 25.0f, e);
    } else if (a->attackMode == 2) {                /* stab: se echa atras y dispara hacia adelante */
        float u = a->attackU, e = EaseInOutBack(u), arc = Clamp(e, 0, 1.2f);
        p.tx = 0.22f - 0.06f * arc; p.ty = -0.27f + 0.04f * arc; p.tz = -0.50f - 0.55f * arc;
        p.yaw = 4.0f; p.pit = 2.0f; p.rol = 90.0f;
    }
    Pose_Push(&p);
    KnifeParts();
    rlPopMatrix();
}

/* =====================================================================
 *  PISTOLA (USP-S con silenciador)
 * ===================================================================== */
static const Key USP_RELOAD[] = {
    {0.00f, { 0.000f,  0.000f, 0.000f,  0,   0,   0}},
    {0.10f, { 0.000f,  0.015f, 0.030f,  0,   3,   0}},
    {0.25f, {-0.060f,  0.020f, 0.060f, 10,  -8, -24}},
    {0.45f, {-0.070f,  0.030f, 0.070f, 12, -10, -30}},
    {0.68f, {-0.060f,  0.020f, 0.060f, 10,  -8, -26}},
    {0.78f, {-0.040f,  0.010f, 0.050f,  7,  -5, -16}},
    {0.86f, {-0.015f,  0.000f, 0.020f,  2,  -2,  -5}},
    {0.94f, { 0.000f,  0.010f, -0.005f, 0,   2,   1}},
    {1.00f, { 0.000f,  0.000f, 0.000f,  0,   0,   0}},
};
static const Key USP_INSPECT[] = {
    {0.00f, { 0.00f,  0.00f, 0.00f,   0,   0,   0}},
    {0.10f, { 0.02f, -0.03f, 0.05f,   4,   5,   3}},
    {0.28f, {-0.17f,  0.09f, 0.13f, -65,   8, -14}},
    {0.44f, {-0.18f,  0.10f, 0.14f, -72,  10, -17}},
    {0.56f, {-0.16f,  0.15f, 0.12f, -20,  26,  -6}},
    {0.68f, {-0.18f,  0.09f, 0.13f,  64,   6,  12}},
    {0.84f, {-0.17f,  0.08f, 0.12f,  70,   7,  14}},
    {0.93f, { 0.02f, -0.02f, 0.03f,  -5,  -4,  -3}},
    {1.00f, { 0.00f,  0.00f, 0.00f,   0,   0,   0}},
};

static void VM_Usp(const ViewAnim *a) {
    Pose p = {0.19f, -0.19f, -0.52f, 2.0f, 1.0f, 0.0f, -0.10f};
    Pose_Common(&p, a, true, USP_RELOAD, (int)(sizeof USP_RELOAD / sizeof USP_RELOAD[0]),
                USP_INSPECT, (int)(sizeof USP_INSPECT / sizeof USP_INSPECT[0]));
    Color steel = {104, 112, 138, 255}, steelHi = {150, 160, 186, 255}, dark = {30, 32, 48, 255}, frame = {52, 56, 82, 255};

    float u = a->reload, iu = a->inspectU;
    float back = a->kick * 0.035f;
    if (u >= 0) back += 0.045f * Pulse(u, 0.78f, 0.92f);              /* amartilla al final de la recarga */
    if (iu >= 0) back += 0.040f * Pulse(iu, 0.34f, 0.44f);            /* chequeo de recamara al inspeccionar */
    float magDy = 0.0f;
    if (u >= 0) {
        if (u > 0.30f && u < 0.42f) magDy = -0.16f * Smooth01((u - 0.30f) / 0.12f);
        else if (u >= 0.42f && u < 0.62f) magDy = -0.16f * (1.0f - Smooth01((u - 0.42f) / 0.20f));
    }

    Pose_Push(&p);
    /* antebrazo */
    rlPushMatrix(); rlTranslatef(0, -0.08f, 0.04f); rlRotatef(35, 1, 0, 0);
    Forearm(0.60f, 0.085f);
    rlPopMatrix();

    /* cargador (sale por abajo) */
    if (magDy < -0.001f || u < 0.30f || u > 0.62f) {
        rlPushMatrix(); rlTranslatef(0, -0.03f, -0.005f); rlRotatef(-14, 1, 0, 0);
        Box(0, -0.055f + magDy, 0, 0.027f, 0.11f, 0.040f, dark);
        Box(0, -0.113f + magDy, 0, 0.036f, 0.012f, 0.052f, K_MAGENTA);
        rlPopMatrix();
    }
    /* armazon */
    Box(0, -0.012f, -0.085f, 0.030f, 0.032f, 0.19f, frame);
    for (int i = 0; i < 3; i++) Box(0, -0.030f, -0.12f - i * 0.016f, 0.033f, 0.004f, 0.008f, dark);   /* riel */
    /* corredera */
    Box(0, 0.022f, -0.095f + back, 0.032f, 0.036f, 0.23f, steel);
    Box(0, 0.0425f, -0.095f + back, 0.020f, 0.006f, 0.23f, steelHi);
    for (int s = -1; s <= 1; s += 2) {
        Box(s * 0.0166f, 0.030f, -0.095f + back, 0.0014f, 0.0045f, 0.20f, K_CYAN);                       /* franja neon */
        Box(s * 0.0166f, 0.020f, -0.075f + back, 0.0014f, 0.014f, 0.060f, dark);                       /* ventana de eyeccion */
        for (int i = 0; i < 5; i++) Box(s * 0.0166f, 0.020f, 0.000f + back + i * 0.010f, 0.0016f, 0.028f, 0.004f, dark);
        for (int i = 0; i < 3; i++) Box(s * 0.0166f, 0.020f, -0.172f + back - i * 0.010f, 0.0016f, 0.028f, 0.004f, dark);
        Box(s * 0.0166f, 0.006f, -0.040f, 0.0020f, 0.008f, 0.030f, steelHi);                           /* seguro de corredera */
    }
    /* miras con puntos luminosos */
    Box(0, 0.050f, -0.198f + back, 0.006f, 0.010f, 0.008f, dark);
    Ball(0, 0.0555f, -0.198f + back, 0.0035f, K_CYAN);
    Box(-0.008f, 0.050f, -0.004f + back, 0.006f, 0.010f, 0.010f, dark);
    Box(0.008f, 0.050f, -0.004f + back, 0.006f, 0.010f, 0.010f, dark);
    Ball(-0.008f, 0.0555f, -0.004f + back, 0.0028f, K_CYAN);
    Ball(0.008f, 0.0555f, -0.004f + back, 0.0028f, K_CYAN);
    Box(0, 0.040f, 0.017f, 0.008f, 0.012f, 0.014f, steelHi);                                           /* martillo */
    /* silenciador */
    Cyl(0, 0.021f, -0.205f, 0, 0.021f, -0.240f, 0.008f, 0.008f, 8, dark);
    Cyl(0, 0.021f, -0.235f, 0, 0.021f, -0.385f, 0.0175f, 0.0175f, 10, dark);
    for (int i = 0; i < 4; i++) Cyl(0, 0.021f, -0.26f - i * 0.035f, 0, 0.021f, -0.268f - i * 0.035f, 0.0185f, 0.0185f, 10, steelHi);
    Cyl(0, 0.021f, -0.378f, 0, 0.021f, -0.388f, 0.0185f, 0.0185f, 10, K_MAGENTA);
    Cyl(0, 0.021f, -0.388f, 0, 0.021f, -0.3885f, 0.0065f, 0.0065f, 8, R_INK);
    /* guardamonte + gatillo */
    Box(0, -0.037f, -0.078f, 0.008f, 0.006f, 0.050f, dark);
    Box(0, -0.026f, -0.102f, 0.008f, 0.024f, 0.006f, dark);
    Box(0, -0.025f, -0.070f, 0.005f, 0.020f, 0.006f, steelHi);
    /* empunadura con textura */
    rlPushMatrix(); rlTranslatef(0, -0.03f, -0.005f); rlRotatef(-14, 1, 0, 0);
    Box(0, -0.05f, 0, 0.032f, 0.11f, 0.045f, dark);
    for (int s = -1; s <= 1; s += 2)
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 3; j++)
                Box(s * 0.0165f, -0.02f - i * 0.022f, -0.012f + j * 0.012f, 0.0016f, 0.006f, 0.006f, frame);
    rlPopMatrix();
    /* mano */
    Box(0, -0.058f, 0.014f, 0.062f, 0.085f, 0.060f, K_GLOVE);
    Fingers(0, -0.040f, -0.026f, 0.060f, 0.0115f, 3, -0.019f, -0.001f);
    Cyl(-0.034f, -0.012f, 0.020f, -0.030f, -0.022f, -0.058f, 0.0115f, 0.010f, 6, K_GLOVE);
    Box(0.031f, -0.040f, 0.020f, 0.004f, 0.060f, 0.004f, K_CUFF);

    if (a->muzzle && a->kick > 0.78f) Flash((Vector3){0, 0.021f, -0.40f}, 0.04f, a);
    rlPopMatrix();
}

/* =====================================================================
 *  RIFLE (AK-47)
 * ===================================================================== */
static const Key AK_RELOAD[] = {
    {0.00f, { 0.000f,  0.000f, 0.000f,  0,   0,   0}},
    {0.10f, { 0.010f,  0.020f, 0.040f,  0,   4,   0}},
    {0.24f, {-0.070f,  0.040f, 0.080f, 10,  -6, -22}},
    {0.36f, {-0.100f,  0.060f, 0.100f, 14,  -8, -30}},
    {0.52f, {-0.100f,  0.065f, 0.100f, 14,  -9, -32}},
    {0.68f, {-0.090f,  0.050f, 0.100f, 12,  -7, -28}},
    {0.76f, {-0.070f,  0.030f, 0.100f,  8,  -4, -18}},
    {0.82f, {-0.030f, -0.010f, 0.050f,  4,  -2,  -8}},
    {0.92f, { 0.010f,  0.012f, -0.005f, -1,  2.5f, 1.5f}},
    {1.00f, { 0.000f,  0.000f, 0.000f,  0,   0,   0}},
};
static const Key AK_INSPECT[] = {
    {0.00f, { 0.00f,  0.00f,  0.00f,   0,   0,   0}},
    {0.10f, { 0.02f, -0.03f,  0.05f,   4,   5,   3}},
    {0.28f, {-0.15f,  0.12f, -0.12f, -50,  10, -12}},
    {0.44f, {-0.16f,  0.13f, -0.13f, -58,  12, -15}},
    {0.56f, {-0.15f,  0.19f, -0.10f, -15,  30,  -6}},
    {0.68f, {-0.16f,  0.12f, -0.12f,  52,   8,  12}},
    {0.84f, {-0.15f,  0.11f, -0.12f,  58,   9,  14}},
    {0.93f, { 0.02f, -0.02f,  0.03f,  -5,  -4,  -3}},
    {1.00f, { 0.00f,  0.00f,  0.00f,   0,   0,   0}},
};

static void VM_Ak47(const ViewAnim *a) {
    Pose p = {0.22f, -0.27f, -0.52f, 1.5f, 1.0f, 0.0f, -0.30f};
    Pose_Common(&p, a, true, AK_RELOAD, (int)(sizeof AK_RELOAD / sizeof AK_RELOAD[0]),
                AK_INSPECT, (int)(sizeof AK_INSPECT / sizeof AK_INSPECT[0]));
    Color metal = {64, 68, 92, 255}, metal2 = {92, 98, 128, 255}, dark = {30, 31, 46, 255};
    Color wood = {222, 112, 52, 255}, wood2 = {188, 86, 40, 255}, woodD = {132, 58, 34, 255};

    float u = a->reload, iu = a->inspectU;
    /* cargador: sale, cae, entra uno nuevo desde abajo */
    float magDy = 0, magTilt = 0; bool magShow = true;
    if (u >= 0) {
        if (u > 0.26f && u < 0.40f) { float t = (u - 0.26f) / 0.14f; magDy = -0.40f * t * t; }
        else if (u >= 0.40f && u < 0.50f) magShow = false;
        else if (u >= 0.50f && u < 0.72f) { float t = Smooth01((u - 0.50f) / 0.22f); magDy = -0.32f * (1 - t); magTilt = 14.0f * (1 - t); }
    }
    if (iu >= 0) magDy -= 0.05f * Pulse(iu, 0.46f, 0.66f);            /* chequeo de cargador */
    float hand = 0;                                                   /* mano izquierda va al cargador */
    if (u >= 0) hand = Smooth01((u - 0.16f) / 0.12f) * (1.0f - Smooth01((u - 0.74f) / 0.12f));

    Pose_Push(&p);
    /* antebrazo derecho */
    rlPushMatrix(); rlTranslatef(0.0f, -0.07f, 0.04f); rlRotatef(35, 1, 0, 0);
    Forearm(0.60f, 0.085f);
    rlPopMatrix();

    /* culata */
    rlPushMatrix(); rlTranslatef(0, 0, 0.20f); rlRotatef(-4, 1, 0, 0);
    Box(0, -0.018f, 0.0f, 0.040f, 0.070f, 0.30f, wood);
    for (int s = -1; s <= 1; s += 2) {
        Box(s * 0.0205f, -0.004f, 0.0f, 0.0014f, 0.006f, 0.26f, woodD);
        Box(s * 0.0205f, -0.034f, 0.01f, 0.0014f, 0.004f, 0.22f, woodD);
    }
    Box(0, -0.030f, 0.165f, 0.046f, 0.094f, 0.026f, dark);
    rlPopMatrix();

    /* caja del cerrojo + tapa redondeada */
    Box(0, 0.020f, -0.20f, 0.050f, 0.060f, 0.42f, metal);
    Cyl(0, 0.047f, -0.02f, 0, 0.047f, -0.385f, 0.0245f, 0.0245f, 8, metal2);
    for (int s = -1; s <= 1; s += 2) {
        Box(s * 0.0255f, 0.026f, -0.12f, 0.0016f, 0.024f, 0.075f, dark);                // puerto de eyeccion
        Box(s * 0.0255f, 0.008f, -0.20f, 0.0016f, 0.004f, 0.36f, metal2);               // riel inferior
        for (int i = 0; i < 3; i++) Ball(s * 0.0255f, 0.034f, -0.04f - i * 0.15f, 0.0045f, K_GOLD);   // remaches
    }
    Box(0.036f, 0.034f, -0.15f, 0.020f, 0.008f, 0.012f, metal2);                        // palanca del cerrojo
    Box(0.0285f, 0.012f, -0.04f, 0.010f, 0.036f, 0.010f, K_CYAN);                         // selector
    /* mira trasera */
    Box(0, 0.068f, -0.30f, 0.026f, 0.012f, 0.034f, dark);
    Box(-0.007f, 0.076f, -0.30f, 0.004f, 0.008f, 0.008f, dark);
    Box(0.007f, 0.076f, -0.30f, 0.004f, 0.008f, 0.008f, dark);
    Ball(-0.007f, 0.0815f, -0.30f, 0.0028f, K_CYAN);
    Ball(0.007f, 0.0815f, -0.30f, 0.0028f, K_CYAN);

    /* guardamanos: caja baja + tapa redonda, con estrias */
    Box(0, 0.002f, -0.52f, 0.056f, 0.056f, 0.26f, wood);
    Cyl(0, 0.032f, -0.40f, 0, 0.032f, -0.65f, 0.027f, 0.027f, 8, wood2);
    for (int i = 0; i < 6; i++) {
        Box(0, 0.060f, -0.42f - i * 0.04f, 0.030f, 0.004f, 0.010f, woodD);
        for (int s = -1; s <= 1; s += 2) Box(s * 0.0285f, 0.0f, -0.42f - i * 0.04f, 0.0014f, 0.040f, 0.010f, woodD);
    }
    /* canon + tubo de gas + bloque de gas */
    Cyl(0, 0.020f, -0.62f, 0, 0.020f, -1.00f, 0.0095f, 0.0095f, 8, dark);
    Cyl(0, 0.056f, -0.52f, 0, 0.056f, -0.82f, 0.0125f, 0.0125f, 8, metal2);
    Box(0, 0.040f, -0.82f, 0.030f, 0.050f, 0.040f, dark);
    /* freno de boca */
    Cyl(0, 0.020f, -0.935f, 0, 0.020f, -1.00f, 0.0165f, 0.0165f, 8, metal);
    Cyl(0, 0.020f, -0.955f, 0, 0.020f, -0.962f, 0.0175f, 0.0175f, 8, dark);
    Cyl(0, 0.020f, -0.978f, 0, 0.020f, -0.985f, 0.0175f, 0.0175f, 8, dark);
    Cyl(0, 0.020f, -1.00f, 0, 0.020f, -1.001f, 0.007f, 0.007f, 8, R_INK);
    /* mira delantera con punto */
    Box(0, 0.046f, -0.90f, 0.022f, 0.036f, 0.030f, dark);
    Box(0, 0.068f, -0.90f, 0.005f, 0.026f, 0.005f, dark);
    Ball(0, 0.0815f, -0.90f, 0.0034f, K_CYAN);

    /* cargador curvo en 4 segmentos */
    if (magShow) {
        rlPushMatrix(); rlTranslatef(0, -0.03f + magDy, -0.22f); rlRotatef(10 + magTilt, 1, 0, 0);
        for (int i = 0; i < 4; i++) {
            Box(0, -0.0375f, 0, 0.040f, 0.075f, 0.056f, dark);
            for (int s = -1; s <= 1; s += 2) Box(s * 0.0205f, -0.0375f, 0, 0.0014f, 0.06f, 0.036f, metal);
            rlTranslatef(0, -0.075f, 0); rlRotatef(7, 1, 0, 0);
        }
        Box(0, -0.006f, 0.0f, 0.046f, 0.014f, 0.064f, K_MAGENTA);                       // base
        rlPopMatrix();
    }
    /* empunadura + guardamonte + gatillo */
    rlPushMatrix(); rlTranslatef(0, -0.03f, 0.02f); rlRotatef(-20, 1, 0, 0);
    Box(0, -0.05f, 0, 0.034f, 0.11f, 0.045f, wood2);
    Box(0, -0.108f, 0, 0.040f, 0.010f, 0.050f, dark);
    for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 4; i++) Box(s * 0.0175f, -0.02f - i * 0.022f, 0, 0.0014f, 0.004f, 0.034f, woodD);
    rlPopMatrix();
    Box(0, -0.040f, -0.10f, 0.010f, 0.008f, 0.075f, dark);
    Box(0, -0.028f, -0.062f, 0.006f, 0.022f, 0.006f, dark);
    /* mano derecha */
    Box(0, -0.055f, 0.028f, 0.066f, 0.080f, 0.062f, K_GLOVE);
    Fingers(0, -0.040f, -0.008f, 0.064f, 0.0115f, 3, -0.019f, 0.0f);
    Cyl(-0.036f, -0.012f, 0.040f, -0.032f, -0.020f, -0.020f, 0.0115f, 0.010f, 6, K_GLOVE);
    Box(0.034f, -0.045f, 0.028f, 0.004f, 0.060f, 0.004f, K_CUFF);

    /* mano izquierda + antebrazo (va al cargador al recargar) */
    {
        float hx = Lerp(-0.005f, -0.020f, hand), hy = Lerp(-0.045f, -0.215f, hand), hz = Lerp(-0.50f, -0.215f, hand);
        rlPushMatrix(); rlTranslatef(hx, hy, hz);
        Box(0, 0, 0, 0.075f, 0.055f, 0.130f, K_GLOVE);
        Fingers(0, -0.030f, -0.018f, 0.072f, 0.0115f, 3, 0.0f, 0.032f);
        Cyl(0.032f, 0.022f, 0.040f, 0.030f, 0.030f, -0.050f, 0.0115f, 0.010f, 6, K_GLOVE);
        rlRotatef(-28, 0, 1, 0); rlRotatef(30, 1, 0, 0);
        rlTranslatef(0, 0, 0.065f);
        Forearm(0.80f, 0.075f);
        rlPopMatrix();
    }

    if (a->muzzle && a->kick > 0.78f) Flash((Vector3){0, 0.020f, -1.03f}, 0.06f, a);
    rlPopMatrix();
}

/* =====================================================================
 *  DESERT EAGLE (Pistola pesada)
 * ===================================================================== */
static const Key DEAGLE_RELOAD[] = {
    {0.00f, { 0.000f,  0.000f, 0.000f,   0,   0,   0}},
    {0.12f, { 0.015f,  0.020f, 0.035f,   0,   6,  -4}},
    {0.26f, {-0.070f,  0.030f, 0.070f,  14, -10, -28}},
    {0.46f, {-0.080f,  0.040f, 0.080f,  16, -12, -34}},
    {0.68f, {-0.065f,  0.025f, 0.065f,  12,  -9, -26}},
    {0.80f, {-0.030f,  0.015f, 0.040f,   5,  -4, -12}},
    {0.92f, { 0.005f,  0.012f, -0.008f,  0,   3,   2}},
    {1.00f, { 0.000f,  0.000f, 0.000f,   0,   0,   0}},
};
static const Key DEAGLE_INSPECT[] = {
    {0.00f, { 0.00f,  0.00f, 0.00f,   0,   0,   0}},
    {0.12f, { 0.02f, -0.03f, 0.05f,   5,   8, -10}},
    {0.28f, {-0.14f,  0.10f, 0.11f, -52,  14,  30}},
    {0.46f, {-0.15f,  0.13f, 0.12f, -35,  22, 185}},
    {0.64f, {-0.14f,  0.12f, 0.11f,  30,  16, 350}},
    {0.80f, {-0.12f,  0.08f, 0.10f,  58,   8, 372}},
    {0.92f, { 0.02f, -0.02f, 0.02f,  -4,  -3, 356}},
    {1.00f, { 0.00f,  0.00f, 0.00f,   0,   0, 360}},
};

static void VM_Deagle(const ViewAnim *a) {
    Pose p = {0.20f, -0.20f, -0.50f, 2.0f, 1.0f, 0.0f, -0.10f};
    Pose_Common(&p, a, true, DEAGLE_RELOAD, (int)(sizeof DEAGLE_RELOAD / sizeof DEAGLE_RELOAD[0]),
                DEAGLE_INSPECT, (int)(sizeof DEAGLE_INSPECT / sizeof DEAGLE_INSPECT[0]));
    p.pit += a->kick * a->kick * 6.5f;   /* patada extra de calibre .50 */

    Color silver = {184, 192, 214, 255}, silverHi = {232, 238, 252, 255};
    Color dark = {30, 32, 48, 255}, frame = {64, 68, 92, 255};

    float u = a->reload, iu = a->inspectU;
    float back = a->kick * 0.052f;
    if (u >= 0) back += 0.050f * Pulse(u, 0.76f, 0.90f);
    if (iu >= 0) back += 0.036f * Pulse(iu, 0.72f, 0.84f);
    float magDy = 0.0f;
    if (u >= 0) {
        if (u > 0.28f && u < 0.42f) magDy = -0.20f * Smooth01((u - 0.28f) / 0.14f);
        else if (u >= 0.42f && u < 0.64f) magDy = -0.20f * (1.0f - Smooth01((u - 0.42f) / 0.22f));
    }

    Pose_Push(&p);
    /* antebrazo */
    rlPushMatrix(); rlTranslatef(0, -0.08f, 0.04f); rlRotatef(35, 1, 0, 0);
    Forearm(0.60f, 0.088f);
    rlPopMatrix();

    /* cargador */
    if (magDy < -0.001f || u < 0.28f || u > 0.64f) {
        rlPushMatrix(); rlTranslatef(0, -0.032f, -0.005f); rlRotatef(-16, 1, 0, 0);
        Box(0, -0.058f + magDy, 0, 0.030f, 0.115f, 0.046f, dark);
        Box(0, -0.118f + magDy, 0, 0.040f, 0.014f, 0.056f, K_GOLD);
        rlPopMatrix();
    }
    /* armazon inferior */
    Box(0, -0.010f, -0.115f, 0.036f, 0.034f, 0.24f, frame);
    /* canon fijo robusto con riel superior */
    Box(0, 0.025f, -0.195f, 0.038f, 0.040f, 0.20f, silver);
    Box(0, 0.048f, -0.195f, 0.026f, 0.008f, 0.20f, silverHi);
    for (int i = 0; i < 6; i++) Box(0, 0.054f, -0.115f - i * 0.028f, 0.022f, 0.004f, 0.012f, dark);
    for (int s = -1; s <= 1; s += 2) {
        Box(s * 0.0196f, 0.026f, -0.195f, 0.0016f, 0.006f, 0.17f, K_GOLD);
        Box(s * 0.0196f, 0.034f, -0.275f, 0.0016f, 0.010f, 0.020f, dark);   /* compensador */
    }
    Cyl(0, 0.026f, -0.296f, 0, 0.026f, -0.297f, 0.009f, 0.009f, 8, R_INK);  /* boca */
    /* corredera trasera pesada */
    Box(0, 0.025f, -0.038f + back, 0.040f, 0.042f, 0.135f, silverHi);
    Box(0, 0.048f, -0.038f + back, 0.026f, 0.008f, 0.135f, silver);
    for (int s = -1; s <= 1; s += 2) {
        Box(s * 0.0205f, 0.024f, -0.075f + back, 0.0016f, 0.016f, 0.052f, dark);   /* eyeccion */
        for (int i = 0; i < 6; i++)
            Box(s * 0.0205f, 0.024f, 0.002f + back + i * 0.009f, 0.0016f, 0.030f, 0.004f, dark);
        Box(s * 0.0205f, 0.036f, -0.010f + back, 0.0024f, 0.010f, 0.022f, K_MAGENTA);   /* seguro */
    }
    /* miras luminosas */
    Box(0, 0.056f, -0.285f, 0.007f, 0.012f, 0.010f, dark);
    Ball(0, 0.063f, -0.285f, 0.0038f, K_CYAN);
    Box(-0.009f, 0.055f, 0.022f + back, 0.006f, 0.010f, 0.010f, dark);
    Box( 0.009f, 0.055f, 0.022f + back, 0.006f, 0.010f, 0.010f, dark);
    Ball(-0.009f, 0.061f, 0.022f + back, 0.0030f, K_CYAN);
    Ball( 0.009f, 0.061f, 0.022f + back, 0.0030f, K_CYAN);
    Box(0, 0.042f, 0.035f, 0.009f, 0.014f, 0.016f, dark);   /* martillo */
    /* guardamonte + gatillo */
    Box(0, -0.038f, -0.085f, 0.010f, 0.007f, 0.058f, dark);
    Box(0, -0.026f, -0.112f, 0.010f, 0.026f, 0.007f, dark);
    Box(0, -0.025f, -0.074f, 0.006f, 0.020f, 0.007f, K_GOLD);
    /* empunadura */
    rlPushMatrix(); rlTranslatef(0, -0.032f, -0.005f); rlRotatef(-16, 1, 0, 0);
    Box(0, -0.054f, 0, 0.036f, 0.116f, 0.052f, dark);
    for (int s = -1; s <= 1; s += 2) {
        Box(s * 0.0185f, -0.052f, 0.002f, 0.002f, 0.085f, 0.038f, frame);
        Box(s * 0.0196f, -0.052f, 0.002f, 0.0014f, 0.062f, 0.006f, K_MAGENTA);
    }
    rlPopMatrix();
    /* mano */
    Box(0, -0.060f, 0.014f, 0.066f, 0.088f, 0.064f, K_GLOVE);
    Fingers(0, -0.040f, -0.030f, 0.064f, 0.012f, 3, -0.020f, -0.001f);
    Cyl(-0.036f, -0.012f, 0.020f, -0.032f, -0.022f, -0.062f, 0.012f, 0.010f, 6, K_GLOVE);
    Box(0.034f, -0.042f, 0.020f, 0.004f, 0.060f, 0.004f, K_CUFF);

    if (a->muzzle && a->kick > 0.78f) Flash((Vector3){0, 0.026f, -0.32f}, 0.062f, a);
    rlPopMatrix();
}

/* =====================================================================
 *  FRANCOTIRADOR (AWP)
 * ===================================================================== */
static const Key AWP_RELOAD[] = {
    {0.00f, { 0.000f,  0.000f, 0.000f,  0,   0,   0}},
    {0.10f, { 0.010f,  0.020f, 0.040f,  2,   4,  -2}},
    {0.24f, {-0.080f,  0.045f, 0.090f, 12,  -6, -24}},
    {0.44f, {-0.110f,  0.065f, 0.110f, 15,  -8, -32}},
    {0.64f, {-0.090f,  0.050f, 0.100f, 12,  -6, -26}},
    {0.78f, {-0.040f,  0.010f, 0.060f,  7,  -2, -14}},
    {0.90f, { 0.010f,  0.012f, 0.010f,  2,   3,  -4}},
    {1.00f, { 0.000f,  0.000f, 0.000f,  0,   0,   0}},
};
static const Key AWP_INSPECT[] = {
    {0.00f, { 0.00f,  0.00f,  0.00f,   0,   0,   0}},
    {0.10f, { 0.02f, -0.03f,  0.05f,   4,   5,   3}},
    {0.28f, {-0.16f,  0.12f, -0.14f, -48,  10, -14}},
    {0.46f, {-0.18f,  0.14f, -0.16f, -56,  12, -18}},
    {0.62f, {-0.16f,  0.18f, -0.12f, -12,  26,  -4}},
    {0.76f, {-0.17f,  0.11f, -0.14f,  46,   8,  14}},
    {0.90f, {-0.06f,  0.03f, -0.04f,  15,   3,   4}},
    {1.00f, { 0.00f,  0.00f,  0.00f,   0,   0,   0}},
};

static void VM_Awp(const ViewAnim *a) {
    Pose p = {0.23f, -0.26f, -0.50f, 1.5f, 0.8f, 0.0f, -0.30f};
    Pose_Common(&p, a, true, AWP_RELOAD, (int)(sizeof AWP_RELOAD / sizeof AWP_RELOAD[0]),
                AWP_INSPECT, (int)(sizeof AWP_INSPECT / sizeof AWP_INSPECT[0]));

    Color olive = {58, 108, 86, 255}, oliveHi = {82, 138, 112, 255}, oliveD = {38, 68, 56, 255};
    Color metal = {70, 76, 102, 255}, metal2 = {112, 120, 150, 255}, dark = {28, 30, 44, 255};

    float u = a->reload, iu = a->inspectU, bu = a->boltU;
    /* animacion de cerrojo tras disparar (o al final de la recarga) */
    float boltCycle = (bu >= 0) ? bu : (u >= 0.72f ? (u - 0.72f) / 0.24f : -1.0f);
    float boltLift = 0.0f, boltBack = 0.0f, rBolt = 0.0f;
    if (boltCycle >= 0 && boltCycle <= 1.0f) {
        rBolt = Pulse(boltCycle, 0.08f, 0.96f);
        p.rol -= 11.0f * rBolt; p.yaw += 5.5f * rBolt; p.ty += 0.012f * rBolt; p.tz += 0.022f * rBolt;
        if (boltCycle > 0.14f && boltCycle < 0.30f) boltLift = Smooth01((boltCycle - 0.14f) / 0.16f);
        else if (boltCycle >= 0.30f && boltCycle <= 0.72f) boltLift = 1.0f;
        else if (boltCycle > 0.72f && boltCycle < 0.88f) boltLift = 1.0f - Smooth01((boltCycle - 0.72f) / 0.16f);
        if (boltCycle > 0.28f && boltCycle < 0.52f) boltBack = Smooth01((boltCycle - 0.28f) / 0.24f);
        else if (boltCycle >= 0.52f && boltCycle < 0.74f) boltBack = 1.0f - Smooth01((boltCycle - 0.52f) / 0.22f);
    }
    if (iu >= 0) {
        boltLift = 0.7f * Pulse(iu, 0.52f, 0.74f);
        boltBack = 0.6f * Pulse(iu, 0.56f, 0.70f);
    }

    float magDy = 0.0f, magTilt = 0.0f; bool magShow = true;
    if (u >= 0) {
        if (u > 0.22f && u < 0.38f) { float t = (u - 0.22f) / 0.16f; magDy = -0.38f * t * t; }
        else if (u >= 0.38f && u < 0.48f) magShow = false;
        else if (u >= 0.48f && u < 0.68f) { float t = Smooth01((u - 0.48f) / 0.20f); magDy = -0.32f * (1 - t); magTilt = 10.0f * (1 - t); }
    }
    float handL = 0.0f;
    if (u >= 0) handL = Smooth01((u - 0.14f) / 0.12f) * (1.0f - Smooth01((u - 0.66f) / 0.12f));

    Pose_Push(&p);
    /* mano derecha + antebrazo (suelta la empunadura para accionar el cerrojo) */
    {
        float gx = Lerp(0.0f, 0.072f, rBolt), gy = Lerp(-0.055f, 0.030f + 0.024f * boltLift, rBolt);
        float gz = Lerp(0.028f, -0.130f + boltBack * 0.105f, rBolt);
        rlPushMatrix(); rlTranslatef(gx, gy, gz);
        Box(0, 0, 0, 0.066f, 0.078f, 0.064f, K_GLOVE);
        Fingers(0, 0.015f, -0.036f, 0.064f, 0.0115f, 3, -0.019f, 0.0f);
        Cyl(-0.036f, 0.043f, 0.012f, -0.032f, 0.035f, -0.048f, 0.0115f, 0.010f, 6, K_GLOVE);
        Box(0.034f, 0.010f, 0.0f, 0.004f, 0.058f, 0.004f, K_CUFF);
        rlRotatef(35, 1, 0, 0);
        rlTranslatef(0, -0.015f, 0.015f);
        Forearm(0.62f, 0.085f);
        rlPopMatrix();
    }

    /* culata tactica con abertura thumbhole y carrillera */
    Box(0, 0.005f, 0.17f, 0.046f, 0.032f, 0.30f, olive);
    Box(0, -0.056f, 0.19f, 0.040f, 0.022f, 0.24f, oliveD);
    Box(0, -0.028f, 0.30f, 0.046f, 0.092f, 0.055f, olive);
    Box(0, -0.028f, 0.335f, 0.050f, 0.098f, 0.026f, dark);       /* cantonera */
    Box(0, 0.032f, 0.18f, 0.044f, 0.026f, 0.14f, dark);           /* carrillera */
    Box(0, 0.046f, 0.18f, 0.040f, 0.006f, 0.12f, oliveHi);

    /* chasis y receptor */
    Box(0, -0.016f, -0.34f, 0.056f, 0.044f, 0.72f, olive);
    Box(0, 0.024f, -0.18f, 0.052f, 0.052f, 0.40f, metal);
    Box(0, 0.052f, -0.18f, 0.034f, 0.010f, 0.34f, dark);          /* riel superior */
    for (int s = -1; s <= 1; s += 2) {
        Box(s * 0.0285f, -0.014f, -0.44f, 0.0018f, 0.012f, 0.42f, oliveHi);
        for (int i = 0; i < 4; i++)
            Box(s * 0.0285f, -0.016f, -0.44f - i * 0.055f, 0.0018f, 0.022f, 0.026f, oliveD);
    }
    Box(0.0266f, 0.028f, -0.17f, 0.002f, 0.022f, 0.095f, dark);   /* ventana de eyeccion */

    /* cerrojo + palanca animada */
    {
        float bz = boltBack * 0.105f;
        Cyl(0, 0.028f, -0.08f + bz, 0, 0.028f, -0.22f + bz, 0.014f, 0.014f, 8, metal2);
        rlPushMatrix();
        rlTranslatef(0.024f, 0.028f, -0.135f + bz);
        rlRotatef(boltLift * 62.0f, 0, 0, 1);
        Cyl(0, 0, 0, 0.046f, -0.010f, 0.006f, 0.006f, 0.005f, 6, metal2);
        Ball(0.050f, -0.012f, 0.008f, 0.015f, dark);
        Box(0.050f, -0.012f, 0.008f, 0.008f, 0.008f, 0.032f, K_CYAN);
        rlPopMatrix();
    }

    /* mira telescopica montada */
    Box(0, 0.068f, -0.10f, 0.032f, 0.026f, 0.024f, dark);
    Box(0, 0.068f, -0.26f, 0.032f, 0.026f, 0.024f, dark);
    Cyl(0, 0.092f, -0.03f, 0, 0.092f, -0.32f, 0.019f, 0.019f, 10, dark);
    Cyl(0, 0.092f, 0.02f, 0, 0.092f, -0.03f, 0.024f, 0.020f, 10, metal);        /* ocular */
    Cyl(0, 0.092f, 0.021f, 0, 0.092f, 0.019f, 0.018f, 0.018f, 10, K_CYAN);      /* lente trasera */
    Cyl(0, 0.092f, -0.32f, 0, 0.092f, -0.43f, 0.020f, 0.030f, 10, dark);        /* campana frontal */
    Cyl(0, 0.092f, -0.425f, 0, 0.092f, -0.432f, 0.031f, 0.031f, 10, K_MAGENTA); /* aro neon */
    Cyl(0, 0.092f, -0.432f, 0, 0.092f, -0.433f, 0.025f, 0.025f, 10, K_CYAN);
    Cyl(0, 0.112f, -0.18f, 0, 0.128f, -0.18f, 0.012f, 0.012f, 8, metal2);       /* torreta sup */
    Cyl(0, 0.128f, -0.18f, 0, 0.132f, -0.18f, 0.010f, 0.010f, 8, K_GOLD);
    Cyl(0.018f, 0.092f, -0.18f, 0.034f, 0.092f, -0.18f, 0.011f, 0.011f, 8, metal2);

    /* canon largo flotante + freno de boca AWP */
    Cyl(0, 0.024f, -0.38f, 0, 0.024f, -1.10f, 0.014f, 0.012f, 8, dark);
    Box(0, 0.024f, -1.13f, 0.032f, 0.034f, 0.075f, metal);
    Box(0, 0.024f, -1.11f, 0.036f, 0.020f, 0.012f, dark);
    Box(0, 0.024f, -1.14f, 0.036f, 0.020f, 0.012f, dark);
    Box(0, 0.024f, -1.162f, 0.034f, 0.036f, 0.010f, K_MAGENTA);
    Cyl(0, 0.024f, -1.168f, 0, 0.024f, -1.169f, 0.008f, 0.008f, 8, R_INK);

    /* bipode plegado bajo el guardamanos */
    Box(0, -0.042f, -0.66f, 0.038f, 0.018f, 0.040f, dark);
    for (int s = -1; s <= 1; s += 2) {
        Cyl(s * 0.022f, -0.044f, -0.66f, s * 0.026f, -0.048f, -0.84f, 0.007f, 0.007f, 6, metal2);
        Box(s * 0.026f, -0.048f, -0.855f, 0.016f, 0.016f, 0.026f, dark);
    }

    /* cargador */
    if (magShow) {
        rlPushMatrix(); rlTranslatef(0, -0.04f + magDy, -0.22f); rlRotatef(magTilt, 1, 0, 0);
        Box(0, -0.045f, 0, 0.036f, 0.090f, 0.078f, dark);
        Box(0, -0.094f, 0, 0.042f, 0.012f, 0.086f, K_MAGENTA);
        rlPopMatrix();
    }

    /* empunadura + guardamonte */
    rlPushMatrix(); rlTranslatef(0, -0.025f, 0.02f); rlRotatef(-16, 1, 0, 0);
    Box(0, -0.048f, 0, 0.034f, 0.10f, 0.046f, oliveD);
    rlPopMatrix();
    Box(0, -0.044f, -0.095f, 0.012f, 0.007f, 0.072f, dark);
    Box(0, -0.030f, -0.062f, 0.006f, 0.022f, 0.006f, K_GOLD);

    /* mano izquierda + antebrazo */
    {
        float hx = Lerp(-0.006f, -0.020f, handL), hy = Lerp(-0.048f, -0.185f, handL), hz = Lerp(-0.48f, -0.22f, handL);
        rlPushMatrix(); rlTranslatef(hx, hy, hz);
        Box(0, 0, 0, 0.075f, 0.055f, 0.130f, K_GLOVE);
        Fingers(0, -0.030f, -0.018f, 0.072f, 0.0115f, 3, 0.0f, 0.032f);
        Cyl(0.032f, 0.022f, 0.040f, 0.030f, 0.030f, -0.050f, 0.0115f, 0.010f, 6, K_GLOVE);
        rlRotatef(-28, 0, 1, 0); rlRotatef(30, 1, 0, 0);
        rlTranslatef(0, 0, 0.065f);
        Forearm(0.80f, 0.075f);
        rlPopMatrix();
    }

    if (a->muzzle && a->kick > 0.78f) Flash((Vector3){0, 0.024f, -1.20f}, 0.085f, a);
    rlPopMatrix();
}

/* =====================================================================
 *  ESCOPETA (M3 Pump)
 * ===================================================================== */
static const Key SHOTGUN_RELOAD[] = {
    {0.00f, { 0.000f,  0.000f, 0.000f,   0,   0,   0}},
    {0.12f, {-0.030f,  0.030f, 0.040f, -12,  10,  28}},
    {0.26f, {-0.070f,  0.060f, 0.060f, -20,  16,  44}},
    {0.50f, {-0.075f,  0.055f, 0.065f, -18,  15,  42}},
    {0.72f, {-0.065f,  0.050f, 0.055f, -15,  14,  36}},
    {0.84f, {-0.020f,  0.020f, 0.030f,  -4,   6,  10}},
    {0.93f, { 0.010f,  0.010f, -0.005f,  1,   2,  -2}},
    {1.00f, { 0.000f,  0.000f, 0.000f,   0,   0,   0}},
};
static const Key SHOTGUN_INSPECT[] = {
    {0.00f, { 0.00f,  0.00f,  0.00f,   0,   0,   0}},
    {0.10f, { 0.02f, -0.03f,  0.04f,   4,   5,   3}},
    {0.28f, {-0.15f,  0.11f, -0.10f, -52,  10, -16}},
    {0.46f, {-0.16f,  0.12f, -0.11f, -60,  12, -20}},
    {0.62f, {-0.15f,  0.16f, -0.08f, -10,  24,  -4}},
    {0.78f, {-0.15f,  0.10f, -0.10f,  52,   8,  16}},
    {0.92f, { 0.01f, -0.01f,  0.02f,  -4,  -3,  -2}},
    {1.00f, { 0.00f,  0.00f,  0.00f,   0,   0,   0}},
};

static void VM_Shotgun(const ViewAnim *a) {
    Pose p = {0.22f, -0.26f, -0.50f, 1.8f, 0.9f, 0.0f, -0.28f};
    Pose_Common(&p, a, true, SHOTGUN_RELOAD, (int)(sizeof SHOTGUN_RELOAD / sizeof SHOTGUN_RELOAD[0]),
                SHOTGUN_INSPECT, (int)(sizeof SHOTGUN_INSPECT / sizeof SHOTGUN_INSPECT[0]));

    Color metal = {60, 65, 88, 255}, metal2 = {98, 106, 138, 255}, dark = {28, 30, 44, 255};
    Color gripW = {206, 94, 46, 255}, gripD = {138, 56, 30, 255};

    float u = a->reload, iu = a->inspectU, bu = a->boltU;
    float pumpBack = 0.0f;
    if (bu >= 0) {
        float tilt = Pulse(bu, 0.14f, 0.92f);
        p.pit += 6.0f * tilt; p.rol -= 8.0f * tilt; p.tz += 0.020f * tilt;
        if (bu > 0.20f && bu < 0.52f) pumpBack = Smooth01((bu - 0.20f) / 0.32f);
        else if (bu >= 0.52f && bu < 0.84f) pumpBack = 1.0f - Smooth01((bu - 0.52f) / 0.32f);
    }
    if (u >= 0.80f) pumpBack = Pulse(u, 0.80f, 0.95f);
    if (iu >= 0) pumpBack = 0.65f * Pulse(iu, 0.52f, 0.72f);

    float handFeed = 0.0f;
    if (u >= 0 && u < 0.78f) {
        handFeed = Smooth01((u - 0.14f) / 0.12f) * (1.0f - Smooth01((u - 0.66f) / 0.12f));
        handFeed *= 0.65f + 0.35f * sinf(u * 26.0f);   /* ritmo de meter cartuchos */
    }

    Pose_Push(&p);
    /* antebrazo derecho + mano */
    rlPushMatrix(); rlTranslatef(0.0f, -0.07f, 0.04f); rlRotatef(35, 1, 0, 0);
    Forearm(0.60f, 0.085f);
    rlPopMatrix();

    /* culata */
    rlPushMatrix(); rlTranslatef(0, 0, 0.19f); rlRotatef(-5, 1, 0, 0);
    Box(0, -0.018f, 0.0f, 0.042f, 0.074f, 0.30f, dark);
    for (int s = -1; s <= 1; s += 2) Box(s * 0.0215f, -0.008f, 0.02f, 0.0014f, 0.008f, 0.22f, K_MAGENTA);
    Box(0, -0.028f, 0.162f, 0.048f, 0.092f, 0.024f, metal);
    rlPopMatrix();

    /* cajon de mecanismos */
    Box(0, 0.018f, -0.18f, 0.054f, 0.064f, 0.36f, metal);
    Box(0, 0.052f, -0.18f, 0.036f, 0.006f, 0.32f, metal2);
    Box(0.0276f, 0.028f, -0.20f + pumpBack * 0.065f, 0.002f, 0.022f, 0.085f, dark);   /* ventana eyeccion */
    Box(0.0290f, 0.028f, -0.20f + pumpBack * 0.065f, 0.003f, 0.018f, 0.070f, metal2); /* cierre */

    /* portacartuchos lateral (4 cartuchos visibles) */
    Box(-0.029f, 0.020f, -0.17f, 0.008f, 0.030f, 0.14f, dark);
    for (int i = 0; i < 4; i++) {
        float cz = -0.125f - i * 0.030f;
        Cyl(-0.034f, 0.004f, cz, -0.034f, 0.040f, cz, 0.009f, 0.009f, 8, K_MAGENTA);
        Cyl(-0.034f, 0.000f, cz, -0.034f, 0.010f, cz, 0.0095f, 0.0095f, 8, K_GOLD);
    }

    /* canon + escudo termico perforado + tubo cargador */
    Cyl(0, 0.030f, -0.34f, 0, 0.030f, -0.96f, 0.0155f, 0.0145f, 8, dark);
    Cyl(0, -0.004f, -0.34f, 0, -0.004f, -0.90f, 0.0135f, 0.0135f, 8, metal2);
    Box(0, -0.004f, -0.905f, 0.030f, 0.030f, 0.018f, K_GOLD);
    Cyl(0, 0.032f, -0.36f, 0, 0.032f, -0.78f, 0.0185f, 0.0185f, 8, metal);             /* protector termico */
    for (int i = 0; i < 6; i++)
        Box(0, 0.042f, -0.40f - i * 0.062f, 0.026f, 0.010f, 0.022f, dark);
    Cyl(0, 0.030f, -0.945f, 0, 0.030f, -0.962f, 0.0175f, 0.0175f, 8, K_MAGENTA);      /* aro boca */
    Cyl(0, 0.030f, -0.962f, 0, 0.030f, -0.963f, 0.010f, 0.010f, 8, R_INK);
    /* mira delantera + trasera */
    Box(0, 0.052f, -0.94f, 0.007f, 0.012f, 0.010f, dark);
    Ball(0, 0.060f, -0.94f, 0.0040f, K_CYAN);
    Box(-0.009f, 0.058f, -0.05f, 0.005f, 0.010f, 0.012f, dark);
    Box( 0.009f, 0.058f, -0.05f, 0.005f, 0.010f, 0.012f, dark);
    Ball(-0.009f, 0.064f, -0.05f, 0.0028f, K_CYAN);
    Ball( 0.009f, 0.064f, -0.05f, 0.0028f, K_CYAN);

    /* corredera / bomba movil */
    {
        float pz = pumpBack * 0.115f;
        Cyl(0, -0.004f, -0.44f + pz, 0, -0.004f, -0.68f + pz, 0.026f, 0.026f, 8, gripW);
        Box(0, -0.012f, -0.56f + pz, 0.052f, 0.038f, 0.23f, gripW);
        for (int i = 0; i < 6; i++)
            Box(0, -0.012f, -0.465f + pz - i * 0.036f, 0.055f, 0.034f, 0.010f, gripD);

        /* mano izquierda sigue a la bomba (o baja al puerto al recargar) */
        float hx = Lerp(-0.006f, -0.022f, handFeed);
        float hy = Lerp(-0.044f, -0.125f, handFeed);
        float hz = Lerp(-0.56f + pz, -0.22f, handFeed);
        rlPushMatrix(); rlTranslatef(hx, hy, hz);
        Box(0, 0, 0, 0.075f, 0.054f, 0.126f, K_GLOVE);
        Fingers(0, -0.028f, -0.018f, 0.072f, 0.0115f, 3, 0.0f, 0.030f);
        Cyl(0.032f, 0.022f, 0.040f, 0.030f, 0.030f, -0.048f, 0.0115f, 0.010f, 6, K_GLOVE);
        rlRotatef(-28, 0, 1, 0); rlRotatef(30, 1, 0, 0);
        rlTranslatef(0, 0, 0.065f);
        Forearm(0.80f, 0.075f);
        rlPopMatrix();
    }

    /* empunadura + guardamonte + mano derecha */
    rlPushMatrix(); rlTranslatef(0, -0.026f, 0.02f); rlRotatef(-22, 1, 0, 0);
    Box(0, -0.050f, 0, 0.036f, 0.105f, 0.048f, dark);
    rlPopMatrix();
    Box(0, -0.038f, -0.090f, 0.010f, 0.007f, 0.072f, dark);
    Box(0, -0.026f, -0.058f, 0.006f, 0.020f, 0.006f, K_GOLD);
    Box(0, -0.055f, 0.028f, 0.066f, 0.080f, 0.062f, K_GLOVE);
    Fingers(0, -0.040f, -0.008f, 0.064f, 0.0115f, 3, -0.019f, 0.0f);
    Cyl(-0.036f, -0.012f, 0.040f, -0.032f, -0.020f, -0.020f, 0.0115f, 0.010f, 6, K_GLOVE);
    Box(0.034f, -0.045f, 0.028f, 0.004f, 0.060f, 0.004f, K_CUFF);

    if (a->muzzle && a->kick > 0.78f) Flash((Vector3){0, 0.030f, -0.99f}, 0.095f, a);
    rlPopMatrix();
}

/* =====================================================================
 *  MINI SUBFUSIL (MAC-10)
 * ===================================================================== */
static const Key MAC10_RELOAD[] = {
    {0.00f, { 0.000f,  0.000f, 0.000f,   0,   0,   0}},
    {0.10f, { 0.010f,  0.015f, 0.030f,   0,   4,   0}},
    {0.26f, {-0.065f,  0.025f, 0.065f,  12,  -8, -26}},
    {0.48f, {-0.075f,  0.035f, 0.075f,  14, -10, -32}},
    {0.70f, {-0.055f,  0.020f, 0.055f,  10,  -6, -22}},
    {0.82f, {-0.020f,  0.010f, 0.030f,   4,  -2,  -8}},
    {0.92f, { 0.005f,  0.010f, -0.006f,  0,   2,   2}},
    {1.00f, { 0.000f,  0.000f, 0.000f,   0,   0,   0}},
};
static const Key MAC10_INSPECT[] = {
    {0.00f, { 0.00f,  0.00f, 0.00f,   0,   0,   0}},
    {0.10f, { 0.02f, -0.03f, 0.04f,   4,   6,   3}},
    {0.28f, {-0.15f,  0.10f, 0.12f, -62,  10, -14}},
    {0.46f, {-0.16f,  0.11f, 0.13f, -70,  14, -18}},
    {0.58f, {-0.14f,  0.16f, 0.11f, -15,  28,  -4}},
    {0.72f, {-0.16f,  0.09f, 0.12f,  62,   8,  14}},
    {0.86f, {-0.14f,  0.08f, 0.11f,  68,   9,  16}},
    {0.94f, { 0.02f, -0.02f, 0.02f,  -4,  -3,  -2}},
    {1.00f, { 0.00f,  0.00f, 0.00f,   0,   0,   0}},
};

static void VM_Mac10(const ViewAnim *a) {
    Pose p = {0.20f, -0.21f, -0.52f, 2.5f, 1.0f, 0.0f, -0.10f};
    Pose_Common(&p, a, true, MAC10_RELOAD, (int)(sizeof MAC10_RELOAD / sizeof MAC10_RELOAD[0]),
                MAC10_INSPECT, (int)(sizeof MAC10_INSPECT / sizeof MAC10_INSPECT[0]));

    Color steel = {78, 84, 114, 255}, steelHi = {118, 126, 158, 255}, dark = {30, 32, 48, 255};

    float u = a->reload, iu = a->inspectU;
    float knobBack = a->kick * 0.045f;
    if (u >= 0) knobBack += 0.050f * Pulse(u, 0.74f, 0.90f);
    if (iu >= 0) knobBack += 0.040f * Pulse(iu, 0.36f, 0.48f);
    float magDy = 0.0f; bool magShow = true;
    if (u >= 0) {
        if (u > 0.24f && u < 0.40f) { float t = (u - 0.24f) / 0.16f; magDy = -0.24f * t * t; }
        else if (u >= 0.40f && u < 0.48f) magShow = false;
        else if (u >= 0.48f && u < 0.68f) magDy = -0.24f * (1.0f - Smooth01((u - 0.48f) / 0.20f));
    }

    Pose_Push(&p);
    /* antebrazo */
    rlPushMatrix(); rlTranslatef(0, -0.08f, 0.04f); rlRotatef(35, 1, 0, 0);
    Forearm(0.60f, 0.085f);
    rlPopMatrix();

    /* cargador largo recto (sale por abajo de la empunadura) */
    if (magShow) {
        rlPushMatrix(); rlTranslatef(0, -0.03f + magDy, -0.01f); rlRotatef(-8, 1, 0, 0);
        Box(0, -0.115f, 0, 0.026f, 0.22f, 0.040f, dark);
        for (int s = -1; s <= 1; s += 2) Box(s * 0.0135f, -0.125f, 0, 0.0014f, 0.14f, 0.008f, K_CYAN);
        Box(0, -0.228f, 0, 0.034f, 0.014f, 0.048f, K_MAGENTA);
        rlPopMatrix();
    }

    /* cuerpo cuadrado caracteristico MAC-10 */
    Box(0, 0.024f, -0.095f, 0.048f, 0.056f, 0.25f, steel);
    Box(0, -0.008f, -0.095f, 0.044f, 0.018f, 0.23f, dark);
    for (int s = -1; s <= 1; s += 2) {
        Box(s * 0.0246f, 0.026f, -0.095f, 0.0014f, 0.006f, 0.22f, steelHi);
        Box(s * 0.0246f, 0.026f, -0.105f, 0.0014f, 0.022f, 0.058f, dark);   /* eyeccion */
        for (int i = 0; i < 2; i++) Ball(s * 0.0246f, 0.002f, -0.03f - i * 0.11f, 0.004f, K_GOLD);
    }

    /* culata de alambre plegada arriba + perilla superior del cerrojo */
    for (int s = -1; s <= 1; s += 2)
        Cyl(s * 0.020f, 0.055f, 0.025f, s * 0.020f, 0.055f, -0.14f, 0.004f, 0.004f, 6, steelHi);
    Box(0, 0.056f, 0.028f, 0.046f, 0.012f, 0.012f, dark);
    Cyl(0, 0.052f, -0.045f + knobBack, 0, 0.078f, -0.045f + knobBack, 0.009f, 0.009f, 8, steelHi);
    Cyl(0, 0.078f, -0.045f + knobBack, 0, 0.082f, -0.045f + knobBack, 0.008f, 0.008f, 8, K_CYAN);

    /* miras */
    Box(0, 0.058f, -0.205f, 0.007f, 0.012f, 0.008f, dark);
    Ball(0, 0.065f, -0.205f, 0.0034f, K_CYAN);
    Box(-0.008f, 0.058f, 0.012f, 0.005f, 0.010f, 0.008f, dark);
    Box( 0.008f, 0.058f, 0.012f, 0.005f, 0.010f, 0.008f, dark);
    Ball(-0.008f, 0.064f, 0.012f, 0.0028f, K_CYAN);
    Ball( 0.008f, 0.064f, 0.012f, 0.0028f, K_CYAN);

    /* canon corto + boca + correa tactica frontal */
    Cyl(0, 0.022f, -0.215f, 0, 0.022f, -0.320f, 0.0135f, 0.0135f, 8, dark);
    Cyl(0, 0.022f, -0.295f, 0, 0.022f, -0.322f, 0.0155f, 0.0155f, 8, K_MAGENTA);
    Cyl(0, 0.022f, -0.322f, 0, 0.022f, -0.323f, 0.0075f, 0.0075f, 8, R_INK);
    Box(0, -0.014f, -0.255f, 0.012f, 0.018f, 0.012f, K_GOLD);            /* anilla correa */
    rlPushMatrix(); rlTranslatef(0, -0.025f, -0.255f); rlRotatef(18, 0, 0, 1);
    Box(0, -0.036f, 0, 0.010f, 0.065f, 0.022f, K_MAGENTA);
    rlPopMatrix();

    /* empunadura + guardamonte + mano */
    rlPushMatrix(); rlTranslatef(0, -0.030f, -0.010f); rlRotatef(-8, 1, 0, 0);
    Box(0, -0.048f, 0, 0.034f, 0.105f, 0.048f, dark);
    rlPopMatrix();
    Box(0, -0.036f, -0.088f, 0.008f, 0.006f, 0.056f, dark);
    Box(0, -0.024f, -0.114f, 0.008f, 0.024f, 0.006f, dark);
    Box(0, -0.024f, -0.076f, 0.005f, 0.020f, 0.006f, K_GOLD);
    Box(0, -0.058f, 0.008f, 0.066f, 0.084f, 0.062f, K_GLOVE);
    Fingers(0, -0.040f, -0.032f, 0.062f, 0.0115f, 3, -0.019f, 0.0f);
    Cyl(-0.036f, -0.012f, 0.014f, -0.032f, -0.022f, -0.062f, 0.0115f, 0.010f, 6, K_GLOVE);
    Box(0.034f, -0.042f, 0.014f, 0.004f, 0.060f, 0.004f, K_CUFF);

    if (a->muzzle && a->kick > 0.78f) Flash((Vector3){0, 0.022f, -0.34f}, 0.055f, a);
    rlPopMatrix();
}

/* ---------- registro ---------- */
typedef struct { const char *name; ViewModelFn fn; } Entry;
static const Entry TABLE[] = {
    {"knife", VM_Knife},
    {"usp", VM_Usp},
    {"ak47", VM_Ak47},
    {"deagle", VM_Deagle},
    {"awp", VM_Awp},
    {"shotgun", VM_Shotgun},
    {"mac10", VM_Mac10},
};

ViewModelFn ViewModels_Find(const char *name) {
    for (size_t i = 0; i < sizeof TABLE / sizeof TABLE[0]; i++)
        if (!strcmp(TABLE[i].name, name)) return TABLE[i].fn;
    return NULL;
}

/* =====================================================================
 *  DIBUJO FINAL: misprint + ecos + lineas de velocidad + arma real
 *    - Misprint : dos copias cian/magenta desfasadas (impresion mal registrada)
 *    - Ecos     : poses de hace ~65 ms y ~130 ms, solo si el arma se mueve rapido
 *    - Lineas   : trazos en la direccion opuesta al movimiento, "hierven" a 12 fps
 *  En el pase de tinta (G-buffer) solo se dibuja el arma real.
 * ===================================================================== */
#define HIST 16
static ViewAnim hist[HIST];
static int histN = 0;
static double histT = 0;

static Vector3 TipOf(ViewModelFn fn, const ViewAnim *a) {
    gDry = true; fn(a); gDry = false;
    return PoseApply(&gPose, (Vector3){0, 0, -0.5f});
}

static void DrawGhost(ViewModelFn fn, const ViewAnim *a, Color col, float ox, float oy) {
    gGhost = true; gGhostCol = col;
    rlPushMatrix(); rlTranslatef(ox, oy, 0);
    fn(a);
    rlPopMatrix();
    gGhost = false;
}

static void SpeedLines(Vector2 dir, float amt, unsigned seed) {
    int n = 5 + (int)(amt * 12.0f);
    for (int i = 0; i < n; i++) {
        unsigned s = seed * 131u + (unsigned)i * 977u;
        float x = Lerp(-0.05f, 0.50f, H01(s)), y = Lerp(-0.34f, 0.06f, H01(s + 1));
        float len = (0.10f + 0.30f * amt) * (0.5f + H01(s + 2));
        float w = 0.0030f + 0.0050f * H01(s + 3);
        float cr = H01(s + 4);
        Color c = cr < 0.18f ? K_MAGENTA : (cr < 0.34f ? K_CYAN : K_CUFF);
        c.a = 215;
        Vector2 nr = {-dir.y, dir.x};
        R_Tri2((Vector3){x + nr.x * w, y + nr.y * w, -0.62f}, (Vector3){x - nr.x * w, y - nr.y * w, -0.62f},
               (Vector3){x - dir.x * len, y - dir.y * len, -0.62f}, c);
    }
}

void ViewModels_Draw(ViewModelFn fn, const ViewAnim *a) {
    if (Renderer_InkMode()) { fn(a); return; }

    double now = GetTime();
    if (histN == 0 || now - histT >= 1.0 / 60.0) {
        memmove(hist + 1, hist, sizeof(ViewAnim) * (HIST - 1));
        hist[0] = *a; histT = now;
        if (histN < HIST) histN++;
    }

    Vector3 tipNow = TipOf(fn, a);
    const int ages[2] = {4, 8};
    Color cols[2] = {K_CYAN, K_MAGENTA};
    float amt[2] = {0, 0};
    Vector2 dir = {0, 0};
    float maxM = 0;
    for (int g = 1; g >= 0; g--) {                              /* primero el mas viejo */
        if (ages[g] >= histN) continue;
        Vector3 tg = TipOf(fn, &hist[ages[g]]);
        Vector3 d = Vector3Subtract(tipNow, tg);
        float m = sqrtf(d.x * d.x + d.y * d.y + 0.25f * d.z * d.z);
        amt[g] = Clamp((m - 0.015f) / 0.10f, 0.0f, 1.0f);
        if (g == 0 && m > 0.0001f) { dir = (Vector2){d.x / m, d.y / m}; maxM = m; }
        if (amt[g] > 0.03f) {
            Color c = cols[g]; c.a = (unsigned char)(150.0f * amt[g] * (g ? 0.75f : 1.0f));
            DrawGhost(fn, &hist[ages[g]], c, 0, 0);
        }
    }

    /* misprint: siempre presente, crece con la velocidad */
    float off = 0.0030f + 0.012f * amt[0];
    Color mc = K_MAGENTA, cc = K_CYAN; mc.a = 150; cc.a = 150;
    DrawGhost(fn, a, mc, off, -off * 0.55f);
    DrawGhost(fn, a, cc, -off, off * 0.55f);

    if (amt[0] > 0.08f && maxM > 0.0001f && Vector2Length(dir) > 0.1f)
        SpeedLines(Vector2Normalize(dir), amt[0], (unsigned)(a->time * 12.0f));

    fn(a);
}