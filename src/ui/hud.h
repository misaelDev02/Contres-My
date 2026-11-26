#ifndef HUD_H
#define HUD_H
#include "util.h"
#include "player.h"
#include "world.h"
#include "config.h"


void Hud_Reset(void);
void Hud_Push(const char *msg);          /* mensaje en el feed (kills, eventos) */
void Hud_Update(float dt);
void Hud_Draw(const Player *p, const World *w, const GameConfig *cfg, Camera3D cam);
void Hud_DrawPause(void);
#endif
