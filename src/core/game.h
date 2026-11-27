#ifndef GAME_H
#define GAME_H
/* Orquestador: posee la configuracion, el mundo, el jugador y el loop.
 * Cada subsistema (input, render, audio, fx, hud, menu) es un modulo independiente
 * al que Game solo llama; ninguno depende de Game. */
#include "config.h"
#include "world.h"
#include "player.h"
#include "menu.h"
#include "match.h"

#define MAX_MAPS 16

typedef enum { GS_MENU, GS_PLAYING, GS_PAUSED, GS_SHOP } GameState;

typedef struct Game {
    GameConfig cfg;
    World world;
    Player player;
    Match match;
    GameState state;
    Menu menu;
    bool quit;
    char mapFiles[MAX_MAPS][64];   /* nombres sin extension */
    int mapCount, mapIndex;
    /* opciones de linea de comandos (utiles para pruebas) */
    int maxFrames;                 /* >0: salir tras N frames (y arranca directo jugando) */
    const char *shotPath;          /* captura al ultimo frame */
    const char *forceWeapon;       /* arma inicial forzada */
    bool autoFire, startMatch;
} Game;

bool Game_Init(Game *g, int argc, char **argv);
void Game_Run(Game *g);
void Game_Shutdown(Game *g);
#endif