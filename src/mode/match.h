#ifndef MATCH_H
#define MATCH_H
/* Modo competitivo 5v5: atacantes (plantan la bomba) vs defensores. Compras, dinero y rondas;
 * gana el primer equipo en llegar a `rounds_to_win`. Los muertos reviven en la ronda siguiente.
 * match.c = reglas / economia / HUD.   bots.c = IA de los bots (los 9 "Enemy" con team != 0). */
#include "util.h"
#include "config.h"
#include "world.h"
#include "player.h"

#define TEAM_ATK 1
#define TEAM_DEF 2
#define ACTOR_PLAYER (-1)     /* "actor": -1 = jugador, >= 0 = indice de bot */
#define ACTOR_NONE   (-2)

typedef enum { MP_BUY, MP_LIVE, MP_END, MP_OVER } MatchPhase;

typedef struct Match {
    bool active;
    MatchPhase phase;
    float t;                         /* segundos que quedan de la fase */
    int round, score[3], lossStreak[3], playerTeam, money, winner;
    char endMsg[64];
    bool planted;
    Vector3 bombPos; int bombSite; float bombT, beep;
    int planter, defuser; float plantT, defuseT;
    int atkSite;                     /* sitio al que va el equipo atacante esta ronda */
    float plantNeed, defuseNeed;
} Match;

bool Match_CanStart(const Map *map);                   /* el mapa tiene sitios y spawns de equipo */
void Match_Start(Match *m, World *w, Player *p, const GameConfig *cfg);
void Match_Update(Match *m, World *w, Player *p, const GameConfig *cfg, float dt);
bool Match_Buy(Match *m, Player *p, const WeaponDef *wd);
void Match_DrawWorld(const Match *m);                  /* la bomba plantada */
void Match_DrawHud(const Match *m, const Player *p, const World *w);
bool Match_SpectateCam(const Match *m, const World *w, const GameConfig *cfg, Camera3D *cam);

/* bots.c */
void Bots_NewRound(Match *m, World *w);                /* compras + meta inicial de cada bot */
void Bots_Update(Match *m, World *w, Player *p, const GameConfig *cfg, float dt);
#endif
