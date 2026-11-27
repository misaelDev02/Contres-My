#ifndef CONFIG_H
#define CONFIG_H
/* Configuracion global del juego (data/game.cfg). Los valores por defecto
 * viven en Config_Defaults, asi el juego arranca aunque falte el archivo. */
#include "ini.h"

typedef struct GameConfig {
    struct { char title[64]; int width, height; bool fullscreen, vsync; int msaa, fps; } window;
    struct { float fov, vm_fov; bool show_fps; } video;
    struct { float sensitivity; bool invert_y; } input;
    struct { float hp, speed_run, speed_walk, jump, gravity, eye_height, radius, height, accel_ground, accel_air; } player;
    struct { float master; } audio;
    struct {
        char map[48]; int player_team;                     /* 1 = atacante, 2 = defensor */
        int rounds_to_win, start_money, win_money, loss_money, loss_bonus, loss_max, kill_money, plant_money, max_money;
        float buy_time, round_time, end_time, plant_time, defuse_time, bomb_time, bot_accuracy, bot_react;
    } match;
    struct { char map[48]; int max_enemies; float respawn_delay; char enemy_mix[96]; char loadout[96]; char start_weapon[24]; } game;
} GameConfig;

void Config_Defaults(GameConfig *c);
void Config_Apply(GameConfig *c, const Ini *ini);
#endif
