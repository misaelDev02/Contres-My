#ifndef MENU_H
#define MENU_H
/* Menus en modo inmediato (inicio, pausa, mapas, ajustes). No conoce a Game:
 * recibe la config y la lista de mapas, y devuelve un MenuEvent. */
#include "util.h"
#include "config.h"

typedef enum { MENU_MAIN, MENU_PAUSE, MENU_MAPS, MENU_SETTINGS } MenuScreen;

typedef enum {
    MEV_NONE, MEV_PLAY, MEV_RESUME, MEV_RESTART, MEV_LOAD_MAP,
    MEV_TO_MAIN, MEV_SAVE_SETTINGS, MEV_QUIT
} MenuEvent;

typedef struct Menu {
    MenuScreen screen;   /* pantalla actual */
    MenuScreen root;     /* MENU_MAIN o MENU_PAUSE: a donde se vuelve */
    int sel, itemCount, drag;
    int arg;             /* MEV_LOAD_MAP: indice del mapa elegido */
    bool justOpened;     /* evita que el mismo ESC que abre la pausa la cierre */
    bool videoDirty;     /* fullscreen/vsync cambiaron: Game los aplica fuera del dibujo */
} Menu;

void Menu_Open(Menu *m, MenuScreen root);
MenuEvent Menu_Draw(Menu *m, GameConfig *cfg, char (*mapNames)[64], int mapCount, int curMap);
#endif