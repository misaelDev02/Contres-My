#ifndef RENDERER_H
#define RENDERER_H
#include "util.h"

#define R_INK   ((Color){24, 18, 34, 255})     /* tinta indigo casi negra */
#define R_PAPER ((Color){246, 232, 200, 255})  /* papel crema */

void Renderer_Init(void);
void Renderer_Shutdown(void);
void Renderer_SetFog(Color color, float nearDist, float farDist);

void Renderer_BeginWorld(const Camera3D *cam);
void Renderer_EndWorld(void);
void Renderer_BeginViewmodel(const Camera3D *vcam);
void Renderer_EndViewmodel(void);

void Renderer_OutlineBegin(void);
void Renderer_OutlineEnd(void);

bool Renderer_InkMode(void);
bool Renderer_InkBegin(void);
void Renderer_InkEnd(void);

void Renderer_Rim(float k);   /* intensidad de rim light para lo que se dibuje despues (0 = apagado) */

void R_Tri2(Vector3 a, Vector3 b, Vector3 c, Color col);
void R_Quad2(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color col);
#endif