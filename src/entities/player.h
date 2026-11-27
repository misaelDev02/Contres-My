#ifndef PLAYER_H
#define PLAYER_H
#include "util.h"
#include "config.h"
#include "weapon.h"
#include "map.h"

struct World;

typedef struct Player {
    Vector3 pos, vel;                 /* pos = pies */
    float yaw, pitch;                 /* radianes */
    Vector2 punch; float punchRecover;/* retroceso visual (x=pitch, y=yaw) */
    bool onGround;
    float hp, maxHp;
    int kills, deaths;
    float bob, moveAmt, swayX, swayY, time;
    float hurt, hitmarker; bool hitHead;
    bool dead; float deadT;
    bool frozen; /* fase de compra: puede mirar, no moverse ni disparar */
    float eyeH, radius, height, runSpeed;
    Arsenal arsenal;
} Player;

void Player_Reset(Player *p, const Map *map, const GameConfig *cfg);
void Player_Update(Player *p, struct World *w, const GameConfig *cfg, float dt);
void Player_Damage(Player *p, float dmg);
Vector3 Player_Eye(const Player *p);     /* posicion del ojo (sin bob) */
Vector3 Player_Look(const Player *p);    /* direccion de mira (con retroceso) */
float Player_Fov(const Player *p, const GameConfig *cfg);
void Player_Camera(const Player *p, const GameConfig *cfg, Camera3D *cam);
#endif
