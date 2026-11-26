#ifndef FX_H
#define FX_H
/* Efectos visuales efimeros: particulas (sangre/polvo) y trazadoras. */
#include "util.h"

void Fx_Reset(void);
void Fx_Update(float dt);
void Fx_Draw(void);
void Fx_Burst(Vector3 pos, Vector3 normal, Color col, int count, float speed, float size);
void Fx_Tracer(Vector3 from, Vector3 to, Color col);
#endif
