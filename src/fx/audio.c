#include "audio.h"
#include "raylib.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define RATE 44100
#define ALIASES 4

typedef struct { const char *name; int kind; float dur; } SoundDef;
typedef struct { Sound src; Sound alias[ALIASES]; int next; bool ok; } SoundSlot;

enum { K_PISTOL, K_RIFLE, K_SNIPER, K_SHOTGUN, K_DEAGLE, K_SMG, K_SWING, K_KNIFEHIT, K_DRY, K_RELOAD, K_HURT, K_TICK, K_ZOOM, K_BUY };

static const SoundDef SOUNDS[] = {
    {"shot_pistol", K_PISTOL, 0.22f}, {"shot_rifle", K_RIFLE, 0.30f},
    {"shot_sniper", K_SNIPER, 0.55f}, {"shot_shotgun", K_SHOTGUN, 0.42f},
    {"shot_deagle", K_DEAGLE, 0.32f}, {"shot_smg", K_SMG, 0.16f},
    {"knife_swing", K_SWING, 0.28f}, {"knife_hit", K_KNIFEHIT, 0.14f},
    {"dry_fire", K_DRY, 0.06f}, {"reload", K_RELOAD, 0.70f},
    {"hurt", K_HURT, 0.22f}, {"tick", K_TICK, 0.05f},
    {"zoom", K_ZOOM, 0.06f}, {"buy", K_BUY, 0.14f}};
#define NSOUNDS ((int)(sizeof SOUNDS / sizeof SOUNDS[0]))

static SoundSlot slots[NSOUNDS];
static bool ready = false;
static float masterVol = 0.6f;
static unsigned rng = 12345u;

static float Noise(void) {
    rng = rng * 1664525u + 1013904223u;
    return ((float)(rng >> 8) / 8388608.0f) - 1.0f;
}

static float Click(float t, float t0, float freq) {
    float tt = t - t0;
    if (tt < 0) return 0;
    float e = expf(-tt * 90.0f);
    return (Noise() * 0.5f + sinf(6.2831853f * freq * tt) * 0.5f) * e;
}

static void Synth(short *out, int n, int kind) {
    float lp = 0, lp1 = 0, lp2 = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / RATE, s = 0;
        float x = Noise();
        switch (kind) {
        case K_PISTOL:
            lp += (x - lp) * 0.35f;
            s = (lp * 0.9f + sinf(6.2831853f * 140.0f * t) * expf(-t * 40.0f)) * expf(-t * 28.0f) * 0.9f;
            break;
        case K_RIFLE:
            lp += (x - lp) * 0.5f;
            s = (lp * 0.8f + x * 0.5f * expf(-t * 90.0f) + sinf(6.2831853f * 90.0f * t) * expf(-t * 30.0f)) * expf(-t * 18.0f) * 1.0f;
            break;
        case K_SNIPER:
            lp += (x - lp) * 0.28f;
            s = (lp * 0.95f + x * 0.65f * expf(-t * 60.0f) + sinf(6.2831853f * 55.0f * t) * expf(-t * 14.0f)) * expf(-t * 7.5f) * 1.1f;
            break;
        case K_SHOTGUN:
            lp += (x - lp) * 0.42f;
            s = (lp * 1.0f + x * 0.75f * expf(-t * 45.0f) + sinf(6.2831853f * 72.0f * t) * expf(-t * 20.0f)) * expf(-t * 10.5f) * 1.1f;
            break;
        case K_DEAGLE:
            lp += (x - lp) * 0.38f;
            s = (lp * 0.9f + x * 0.5f * expf(-t * 80.0f) + sinf(6.2831853f * 115.0f * t) * expf(-t * 25.0f)) * expf(-t * 15.0f) * 1.05f;
            break;
        case K_SMG:
            lp += (x - lp) * 0.60f;
            s = (lp * 0.75f + x * 0.45f * expf(-t * 110.0f) + sinf(6.2831853f * 190.0f * t) * expf(-t * 45.0f)) * expf(-t * 30.0f) * 0.85f;
            break;
        case K_SWING: {
            lp1 += (x - lp1) * 0.25f; lp2 += (x - lp2) * 0.05f;
            float env = sinf(3.14159f * t / 0.28f); env *= env;
            s = (lp1 - lp2) * 3.0f * env * 0.8f;
            break; }
        case K_KNIFEHIT:
            s = (x * 0.6f + sinf(6.2831853f * 220.0f * t) * 0.6f) * expf(-t * 35.0f);
            break;
        case K_DRY:
            s = (x * 0.5f + sinf(6.2831853f * 1800.0f * t) * 0.5f) * expf(-t * 120.0f);
            break;
        case K_RELOAD:
            s = (Click(t, 0.10f, 900.0f) + Click(t, 0.55f, 700.0f)) * 0.8f;
            break;
        case K_HURT:
            s = (sinf(6.2831853f * 110.0f * t + sinf(30.0f * t)) * 0.8f + x * 0.2f) * expf(-t * 10.0f);
            break;
        case K_TICK:
            s = sinf(6.2831853f * 1400.0f * t) * expf(-t * 70.0f) * 0.6f;
            break;
        case K_ZOOM:
            s = (sinf(6.2831853f * 1950.0f * t) * 0.6f + x * 0.25f) * expf(-t * 95.0f);
            break;
        case K_BUY:
            s = (Click(t, 0.0f, 1100.0f) + Click(t, 0.045f, 1550.0f)) * 0.75f;
            break;
        }
        if (s > 1) s = 1;
        if (s < -1) s = -1;
        out[i] = (short)(s * 28000.0f);
    }
}
void Audio_SetMaster(float master) { masterVol = master; }
void Audio_Init(float master) {
    masterVol = master;
    InitAudioDevice();
    ready = IsAudioDeviceReady();
    if (!ready) { TraceLog(LOG_WARNING, "AUDIO: sin dispositivo de audio, juego mudo"); return; }
    for (int i = 0; i < NSOUNDS; i++) {
        int n = (int)(SOUNDS[i].dur * RATE);
        short *buf = (short *)malloc(sizeof(short) * (size_t)n);
        Synth(buf, n, SOUNDS[i].kind);
        Wave w = {(unsigned)n, RATE, 16, 1, buf};
        slots[i].src = LoadSoundFromWave(w);
        free(buf);
        for (int a = 0; a < ALIASES; a++) slots[i].alias[a] = LoadSoundAlias(slots[i].src);
        slots[i].ok = true;
    }
}

void Audio_Shutdown(void) {
    if (!ready) return;
    for (int i = 0; i < NSOUNDS; i++) {
        if (!slots[i].ok) continue;
        for (int a = 0; a < ALIASES; a++) UnloadSoundAlias(slots[i].alias[a]);
        UnloadSound(slots[i].src);
    }
    CloseAudioDevice();
    ready = false;
}

void Audio_Play(const char *name, float volume, float pitch) {
    if (!ready || !name || !name[0]) return;
    for (int i = 0; i < NSOUNDS; i++) {
        if (strcmp(SOUNDS[i].name, name) != 0) continue;
        Sound s = slots[i].alias[slots[i].next];
        slots[i].next = (slots[i].next + 1) % ALIASES;
        SetSoundVolume(s, volume * masterVol);
        SetSoundPitch(s, pitch);
        PlaySound(s);
        return;
    }
}
