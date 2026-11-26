#include "fx.h"

#define MAX_PART 192
#define MAX_TRACER 24

typedef struct { Vector3 pos, vel; float life, maxLife, size; Color col; } Particle;
typedef struct { Vector3 a, b; float life; Color col; } Tracer;

static Particle parts[MAX_PART];
static Tracer tracers[MAX_TRACER];

void Fx_Reset(void) { memset(parts, 0, sizeof parts); memset(tracers, 0, sizeof tracers); }

void Fx_Burst(Vector3 pos, Vector3 normal, Color col, int count, float speed, float size) {
    for (int i = 0; i < count; i++) {
        Particle *p = NULL;
        for (int k = 0; k < MAX_PART; k++) if (parts[k].life <= 0) { p = &parts[k]; break; }
        if (!p) return;
        Vector3 r = {RandRange(-1, 1), RandRange(-0.2f, 1), RandRange(-1, 1)};
        p->pos = pos;
        p->vel = Vector3Add(Vector3Scale(normal, speed * 0.6f), Vector3Scale(r, speed * 0.6f));
        p->maxLife = p->life = RandRange(0.25f, 0.6f);
        p->size = size * RandRange(0.6f, 1.2f);
        p->col = col;
    }
}

void Fx_Tracer(Vector3 from, Vector3 to, Color col) {
    for (int i = 0; i < MAX_TRACER; i++)
        if (tracers[i].life <= 0) { tracers[i] = (Tracer){from, to, 0.06f, col}; return; }
}

void Fx_Update(float dt) {
    for (int i = 0; i < MAX_PART; i++) {
        Particle *p = &parts[i];
        if (p->life <= 0) continue;
        p->life -= dt;
        p->vel.y -= 9.0f * dt;
        p->pos = Vector3Add(p->pos, Vector3Scale(p->vel, dt));
        if (p->pos.y < 0.02f) { p->pos.y = 0.02f; p->vel = Vector3Scale(p->vel, 0.3f); }
    }
    for (int i = 0; i < MAX_TRACER; i++) if (tracers[i].life > 0) tracers[i].life -= dt;
}

void Fx_Draw(void) {
    for (int i = 0; i < MAX_PART; i++) {
        Particle *p = &parts[i];
        if (p->life <= 0) continue;
        Color c = p->col;
        c.a = (unsigned char)(255.0f * (p->life / p->maxLife));
        DrawCube(p->pos, p->size, p->size, p->size, c);
    }
    for (int i = 0; i < MAX_TRACER; i++) {
        Tracer *t = &tracers[i];
        if (t->life <= 0) continue;
        Color c = t->col;
        c.a = (unsigned char)(255.0f * (t->life / 0.06f));
        DrawCylinderEx(t->a, t->b, 0.012f, 0.012f, 4, c);
    }
}
