#include "renderer.h"
#include "rlgl.h"

static const char *VS_SRC =
    "#version 330\n"
    "in vec3 vertexPosition;\n"
    "in vec4 vertexColor;\n"
    "uniform mat4 mvp;\n"
    "out vec3 fragPos;\n"
    "out vec4 fragColor;\n"
    "void main(){\n"
    "  fragPos = vertexPosition;\n"
    "  fragColor = vertexColor;\n"
    "  gl_Position = mvp*vec4(vertexPosition,1.0);\n"
    "}\n";

static const char *FS_SRC =
    "#version 330\n"
    "in vec3 fragPos;\n"
    "in vec4 fragColor;\n"
    "uniform vec3 viewPos;\n"
    "uniform float shine;\n"
    "uniform float world;\n"
    "uniform vec3 fogColor;\n"
    "uniform vec2 fogRange;\n"
    "uniform float dotSize;\n"
    "uniform float rimK;\n"
    "out vec4 finalColor;\n"
    "\n"
    "void main(){\n"
    "  vec2 fw = fwidth(fragPos.xz);\n"
    "  vec3 c = cross(dFdx(fragPos), dFdy(fragPos));\n"
    "  if (dot(c,c) < 1e-14) { finalColor = fragColor; return; }\n"
    "  vec3 n = normalize(c);\n"
    "  vec3 V = viewPos - fragPos;\n"
    "  float dist = length(V); V /= dist;\n"
    "  if (dot(n,V) < 0.0) n = -n;\n"
    "  vec3 base = fragColor.rgb;\n"
    "  if (world > 0.5) {\n"
    "    if (n.y > 0.9 && fragPos.y < 0.05) {\n"
    "      float k = mod(floor(fragPos.x)+floor(fragPos.z), 2.0);\n"
    "      float h = fract(sin(dot(floor(fragPos.xz), vec2(12.9898,78.233))) * 43758.5453);\n"
    "      base *= 0.86 + 0.07*k + 0.09*h;\n"
    "      vec2 g = abs(fract(fragPos.xz - 0.5) - 0.5) / max(fw, vec2(1e-5));\n"
    "      float seam = 1.0 - min(min(g.x, g.y) / 1.6, 1.0);\n"
    "      base = mix(base, vec3(0.10, 0.07, 0.10), seam * 0.85);\n"
    "    } else if (abs(n.y) < 0.5) {\n"
    "      float l = smoothstep(0.96, 1.0, fract(fragPos.y));\n"
    "      base *= 1.0 - 0.16*l;\n"
    "    }\n"
    "  }\n"
    "  vec3 L = normalize(vec3(-0.45, 0.85, 0.35));\n"
    "  float nl = dot(n, L);\n"
    "  float lit = smoothstep(0.22, 0.34, nl);\n"
    "  float hi = smoothstep(0.78, 0.86, nl);\n"
    "  vec3 shadowT = vec3(0.64, 0.66, 0.86);\n"          /* sombra fria y saturada */
    "  vec3 lightT = vec3(1.04, 1.00, 0.94);\n"
    "  vec3 col = base * mix(shadowT, lightT, lit);\n"
    "  {\n"
    "    vec2 hp = gl_FragCoord.xy / dotSize;\n"
    "    vec2 rp = vec2(hp.x + hp.y, hp.y - hp.x) * 0.7071;\n"
    "    float dd = length(fract(rp) - 0.5);\n"
    "    float depthK = world > 0.5 ? 1.0 - smoothstep(20.0, 55.0, dist) : 1.0;\n"
    "    float rad = mix(0.20, 0.46, clamp((0.34 - nl) * 1.6, 0.0, 1.0)) * depthK;\n"
    "    float dotM = (1.0 - lit) * step(dd, rad);\n"
    "    col = mix(col, col * vec3(0.52, 0.46, 0.78), dotM);\n"
    "  }\n"
    "  col *= 1.0 + 0.08 * hi;\n"
    "  float luma = dot(col, vec3(0.299, 0.587, 0.114));\n"
    "  col = mix(vec3(luma), col, 1.18);\n"               /* + saturacion */
    "  vec3 H = normalize(L + V);\n"
    "  float spec = pow(max(dot(n,H), 0.0), 48.0) * shine;\n"
    "  col = mix(col, vec3(1.0, 0.97, 0.88), step(0.55, spec) * 0.9);\n"
    "  float rim = pow(1.0 - max(dot(n, V), 0.0), 3.0) * rimK * smoothstep(0.0, 0.3, nl + 0.2);\n"
    "  col += rim * mix(vec3(1.0, 0.25, 0.65), vec3(0.20, 0.85, 1.0), lit) * 0.55;\n"
    "  if (world > 0.5) {\n"
    "    float f = clamp((dist-fogRange.x)/(fogRange.y-fogRange.x), 0.0, 1.0);\n"
    "    col = mix(col, fogColor, f);\n"
    "  }\n"
    "  finalColor = vec4(col, fragColor.a);\n"
    "}\n";

static const char *VS_EDGE =
    "#version 330\n"
    "in vec3 vertexPosition;\n"
    "in vec2 vertexTexCoord;\n"
    "uniform mat4 mvp;\n"
    "out vec2 fragTexCoord;\n"
    "void main(){\n"
    "  fragTexCoord = vertexTexCoord;\n"
    "  gl_Position = mvp*vec4(vertexPosition,1.0);\n"
    "}\n";

static const char *FS_GBUF =
    "#version 330\n"
    "in vec3 fragPos;\n"
    "in vec4 fragColor;\n"
    "uniform vec3 viewPos;\n"
    "out vec4 o;\n"
    "void main(){\n"
    "  vec3 c = cross(dFdx(fragPos), dFdy(fragPos));\n"
    "  if (dot(c,c) < 1e-14) discard;\n"
    "  vec3 n = normalize(c);\n"
    "  vec3 V = viewPos - fragPos;\n"
    "  float dist = length(V); V /= dist;\n"
    "  if (dot(n,V) < 0.0) n = -n;\n"
    "  float d = clamp(dist / 100.0, 0.0, 1.0);\n"
    "  o = vec4(floor(d*255.0)/255.0, fract(d*255.0), n.x*0.5+0.5, n.y*0.5+0.5);\n"
    "}\n";

static const char *FS_EDGE =
    "#version 330\n"
    "in vec2 fragTexCoord;\n"
    "uniform sampler2D texture0;\n"
    "uniform vec2 texel;\n"
    "uniform float thick;\n"
    "uniform vec2 fogRange;\n"
    "out vec4 finalColor;\n"
    "float dep(vec4 g){ return (g.r + g.g/255.0) * 100.0; }\n"
    "void main(){\n"
    "  vec4 c = texture(texture0, fragTexCoord);\n"
    "  float d = dep(c);\n"
    "  float t = thick * mix(1.5, 0.8, smoothstep(0.0, 25.0, d));\n"
    "  vec2 o = texel * t;\n"
    "  vec4 l = texture(texture0, fragTexCoord - vec2(o.x, 0.0));\n"
    "  vec4 r = texture(texture0, fragTexCoord + vec2(o.x, 0.0));\n"
    "  vec4 u = texture(texture0, fragTexCoord - vec2(0.0, o.y));\n"
    "  vec4 b = texture(texture0, fragTexCoord + vec2(0.0, o.y));\n"
    "  float lap = max(abs(dep(l)+dep(r)-2.0*d), abs(dep(u)+dep(b)-2.0*d));\n"
    "  float eD = smoothstep(0.04, 0.10, lap / max(d, 0.25));\n"
    "  float eN = smoothstep(0.22, 0.40, length(l.ba - r.ba) + length(u.ba - b.ba));\n"
    "  float fade = 1.0 - smoothstep(fogRange.x * 0.5, fogRange.y * 0.8, d);\n"
    "  finalColor = vec4(0.05, 0.035, 0.07, max(eD, eN) * fade);\n"
    "}\n";

static Shader sh, shG, shE;
static RenderTexture2D gb;
static bool ok = false, inkOn = false, inkMode = false;
static int lView, lShine, lWorld, lFogC, lFogR, lDot, gView, lRim;
static Color fogCol = {135, 189, 235, 255};
static float fogN = 30.0f, fogF = 80.0f;

void Renderer_Init(void) {
    sh = LoadShaderFromMemory(VS_SRC, FS_SRC);
    ok = sh.id > 0;
    if (!ok) { TraceLog(LOG_WARNING, "RENDER: shader no disponible, colores planos"); return; }
    lView = GetShaderLocation(sh, "viewPos");
    lShine = GetShaderLocation(sh, "shine");
    lWorld = GetShaderLocation(sh, "world");
    lFogC = GetShaderLocation(sh, "fogColor");
    lFogR = GetShaderLocation(sh, "fogRange");
    lDot = GetShaderLocation(sh, "dotSize");
    lRim = GetShaderLocation(sh, "rimK");

    shG = LoadShaderFromMemory(VS_SRC, FS_GBUF);
    shE = LoadShaderFromMemory(VS_EDGE, FS_EDGE);
    gb = LoadRenderTexture(GetScreenWidth(), GetScreenHeight());
    SetTextureFilter(gb.texture, TEXTURE_FILTER_POINT);
    inkOn = shG.id > 0 && shE.id > 0 && gb.id > 0;
    gView = GetShaderLocation(shG, "viewPos");
    if (!inkOn) TraceLog(LOG_WARNING, "RENDER: tinta no disponible");
}

void Renderer_Shutdown(void) {
    if (ok) UnloadShader(sh);
    if (inkOn) { UnloadShader(shG); UnloadShader(shE); UnloadRenderTexture(gb); }
}

void Renderer_SetFog(Color color, float nearDist, float farDist) {
    fogCol = color; fogN = nearDist; fogF = farDist > nearDist + 1 ? farDist : nearDist + 1;
}

static void SetPass(Vector3 view, float shine, float world) {
    if (!ok) return;
    Vector3 fc = {fogCol.r / 255.0f, fogCol.g / 255.0f, fogCol.b / 255.0f};
    float fr[2] = {fogN, fogF};
    float dot = fmaxf(3.0f, (float)GetScreenHeight() / 130.0f);
    float rimV = world < 0.5f ? 1.0f : 0.0f;            /* rim solo en el arma por defecto */
    SetShaderValue(sh, lRim, &rimV, SHADER_UNIFORM_FLOAT);
    SetShaderValue(sh, lView, &view, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, lShine, &shine, SHADER_UNIFORM_FLOAT);
    SetShaderValue(sh, lWorld, &world, SHADER_UNIFORM_FLOAT);
    SetShaderValue(sh, lFogC, &fc, SHADER_UNIFORM_VEC3);
    SetShaderValue(sh, lFogR, fr, SHADER_UNIFORM_VEC2);
    SetShaderValue(sh, lDot, &dot, SHADER_UNIFORM_FLOAT);
}

void Renderer_BeginWorld(const Camera3D *cam) {
    BeginMode3D(*cam);
    if (inkMode) {
        Vector3 v = cam->position;
        BeginShaderMode(shG);
        SetShaderValue(shG, gView, &v, SHADER_UNIFORM_VEC3);
        return;
    }
    if (ok) BeginShaderMode(sh);
    SetPass(cam->position, 0.0f, 1.0f);
}
void Renderer_EndWorld(void) { if (inkMode || ok) EndShaderMode(); EndMode3D(); }

void Renderer_BeginViewmodel(const Camera3D *vcam) {
    BeginMode3D(*vcam);
    rlDisableDepthTest();
    if (inkMode) {
        Vector3 v = {0, 0, 0};
        BeginShaderMode(shG);
        SetShaderValue(shG, gView, &v, SHADER_UNIFORM_VEC3);
        return;
    }
    if (ok) BeginShaderMode(sh);
    SetPass((Vector3){0, 0, 0}, 0.9f, 0.0f);
}
void Renderer_EndViewmodel(void) { if (inkMode || ok) EndShaderMode(); EndMode3D(); }

void Renderer_OutlineBegin(void) { rlDrawRenderBatchActive(); rlSetCullFace(RL_CULL_FACE_FRONT); }
void Renderer_OutlineEnd(void)   { rlDrawRenderBatchActive(); rlSetCullFace(RL_CULL_FACE_BACK); }

bool Renderer_InkMode(void) { return inkMode; }

bool Renderer_InkBegin(void) {
    if (!inkOn) return false;
    inkMode = true;
    BeginTextureMode(gb);
    rlDisableColorBlend();
    ClearBackground((Color){255, 0, 128, 128});
    return true;
}

void Renderer_InkEnd(void) {
    if (!inkMode) return;
    inkMode = false;
    rlDrawRenderBatchActive();
    rlEnableColorBlend();
    EndTextureMode();

    float texel[2] = {1.0f / gb.texture.width, 1.0f / gb.texture.height};
    float thick = (float)GetScreenHeight() / 540.0f;     /* ~1.3 px a 720p */
    float fr[2] = {fogN, fogF};
    SetShaderValue(shE, GetShaderLocation(shE, "texel"), texel, SHADER_UNIFORM_VEC2);
    SetShaderValue(shE, GetShaderLocation(shE, "thick"), &thick, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shE, GetShaderLocation(shE, "fogRange"), fr, SHADER_UNIFORM_VEC2);
    BeginShaderMode(shE);
    DrawTextureRec(gb.texture, (Rectangle){0, 0, (float)gb.texture.width, -(float)gb.texture.height},
                   (Vector2){0, 0}, WHITE);
    EndShaderMode();
}

void Renderer_Rim(float k) {
    if (!ok || inkMode) return;
    rlDrawRenderBatchActive();
    SetShaderValue(sh, lRim, &k, SHADER_UNIFORM_FLOAT);
}

void R_Tri2(Vector3 a, Vector3 b, Vector3 c, Color col) {
    DrawTriangle3D(a, b, c, col);
    DrawTriangle3D(a, c, b, col);
}
void R_Quad2(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color col) {
    R_Tri2(a, b, c, col);
    R_Tri2(a, c, d, col);
}