#ifndef INPUT_H
#define INPUT_H
/* Capa de input por ACCIONES. El resto del juego nunca pregunta por teclas
 * concretas: pregunta por acciones, y las teclas salen de [keys] en game.cfg. */
#include "ini.h"

typedef enum {
    ACT_FORWARD, ACT_BACK, ACT_LEFT, ACT_RIGHT, ACT_JUMP, ACT_WALK,
    ACT_FIRE, ACT_ALT_FIRE, ACT_RELOAD, ACT_INSPECT, ACT_SHOP,
    ACT_SLOT1, ACT_SLOT2, ACT_SLOT3, ACT_SLOT4,
    ACT_NEXT_WEAPON, ACT_PREV_WEAPON,
    ACT_RESTART, ACT_RELOAD_DATA, ACT_NEXT_MAP, ACT_PAUSE, ACT_USE,
    ACT_COUNT
} Action;

void Input_Init(void);                       /* bindings por defecto */
void Input_LoadBindings(const Ini *ini);     /* sobrescribe con [keys] */
void Input_Update(void);                     /* llamar una vez por frame */
bool Input_Down(Action a);
bool Input_Pressed(Action a);
Vector2 Input_MouseDelta(void);
void Input_SkipMouse(void);                  /* ignora el siguiente delta */
void Input_ForceHeld(Action a, bool on);     /* para pruebas automaticas */
#endif
