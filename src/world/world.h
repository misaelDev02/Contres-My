#ifndef WORLD_H
#define WORLD_H
/* Contenedor de todo lo que "vive" en una partida (excepto el jugador). */
#include "map.h"
#include "enemy.h"

typedef struct World {
    Map map;
    EnemySystem enemies;
    int playerTeam; /* 0 = modo normal; 1/2 = equipo del jugador */
} World;
#endif
