/* CS Proto - prototipo FPS modular en C (raylib 5.x). Ver README.md */
#include "game.h"

int main(int argc, char **argv) {
    static Game game;
    if (!Game_Init(&game, argc, argv)) return 1;
    Game_Run(&game);
    Game_Shutdown(&game);
    return 0;
}
