#include "config.h"

void Config_Defaults(GameConfig *c) {
    memset(c, 0, sizeof *c);
    StrCopy(c->window.title, sizeof c->window.title, "CS Proto");
    c->window.width = 1280; c->window.height = 720; c->window.vsync = true; c->window.msaa = 4; c->window.fps = 144;
    c->video.fov = 75; c->video.vm_fov = 62; c->video.show_fps = true;
    c->input.sensitivity = 0.0022f;
    c->player.hp = 100; c->player.speed_run = 5.6f; c->player.speed_walk = 2.8f; c->player.jump = 6.8f;
    c->player.gravity = 20; c->player.eye_height = 1.7f; c->player.radius = 0.35f; c->player.height = 1.8f;
    c->player.accel_ground = 14; c->player.accel_air = 2.5f;
    c->audio.master = 0.6f;
    StrCopy(c->game.map, sizeof c->game.map, "dust");
    c->game.max_enemies = 6; c->game.respawn_delay = 3.5f;
    StrCopy(c->game.enemy_mix, sizeof c->game.enemy_mix, "thug:3,gunner:2,brute:1");
    StrCopy(c->game.loadout, sizeof c->game.loadout, "ak47,usp,knife");
    StrCopy(c->match.map, sizeof c->match.map, "ascent");
    c->match.player_team = 1; c->match.rounds_to_win = 3;
    c->match.start_money = 800; c->match.win_money = 3000; c->match.loss_money = 1900; c->match.loss_bonus = 500;
    c->match.loss_max = 3400; c->match.kill_money = 300; c->match.plant_money = 300; c->match.max_money = 9000;
    c->match.buy_time = 20; c->match.round_time = 100; c->match.end_time = 5;
    c->match.plant_time = 3.2f; c->match.defuse_time = 6.0f; c->match.bomb_time = 40;
    c->match.bot_accuracy = 0.32f; c->match.bot_react = 0.5f;
    StrCopy(c->game.start_weapon, sizeof c->game.start_weapon, "ak47");
}

void Config_Apply(GameConfig *c, const Ini *ini) {
    const IniSection *s;
    s = Ini_Find(ini, "window");
    Ini_CopyStr(s, "title", c->window.title, sizeof c->window.title, c->window.title);
    c->window.width = Ini_Int(s, "width", c->window.width);
    c->window.height = Ini_Int(s, "height", c->window.height);
    c->window.fullscreen = Ini_Bool(s, "fullscreen", c->window.fullscreen);
    c->window.vsync = Ini_Bool(s, "vsync", c->window.vsync);
    c->window.msaa = Ini_Int(s, "msaa", c->window.msaa);
    c->window.fps = Ini_Int(s, "fps", c->window.fps);

    s = Ini_Find(ini, "video");
    c->video.fov = Ini_Float(s, "fov", c->video.fov);
    c->video.vm_fov = Ini_Float(s, "viewmodel_fov", c->video.vm_fov);
    c->video.show_fps = Ini_Bool(s, "show_fps", c->video.show_fps);

    s = Ini_Find(ini, "input");
    c->input.sensitivity = Ini_Float(s, "sensitivity", c->input.sensitivity);
    c->input.invert_y = Ini_Bool(s, "invert_y", c->input.invert_y);

    s = Ini_Find(ini, "player");
    c->player.hp = Ini_Float(s, "hp", c->player.hp);
    c->player.speed_run = Ini_Float(s, "speed_run", c->player.speed_run);
    c->player.speed_walk = Ini_Float(s, "speed_walk", c->player.speed_walk);
    c->player.jump = Ini_Float(s, "jump", c->player.jump);
    c->player.gravity = Ini_Float(s, "gravity", c->player.gravity);
    c->player.eye_height = Ini_Float(s, "eye_height", c->player.eye_height);
    c->player.radius = Ini_Float(s, "radius", c->player.radius);
    c->player.height = Ini_Float(s, "height", c->player.height);
    c->player.accel_ground = Ini_Float(s, "accel_ground", c->player.accel_ground);
    c->player.accel_air = Ini_Float(s, "accel_air", c->player.accel_air);

    s = Ini_Find(ini, "audio");
    c->audio.master = Ini_Float(s, "master", c->audio.master);

    s = Ini_Find(ini, "match");
    Ini_CopyStr(s, "map", c->match.map, sizeof c->match.map, c->match.map);
    c->match.player_team = Ini_Int(s, "player_team", c->match.player_team);
    c->match.rounds_to_win = Ini_Int(s, "rounds_to_win", c->match.rounds_to_win);
    c->match.start_money = Ini_Int(s, "start_money", c->match.start_money);
    c->match.win_money = Ini_Int(s, "win_money", c->match.win_money);
    c->match.loss_money = Ini_Int(s, "loss_money", c->match.loss_money);
    c->match.loss_bonus = Ini_Int(s, "loss_bonus", c->match.loss_bonus);
    c->match.loss_max = Ini_Int(s, "loss_max", c->match.loss_max);
    c->match.kill_money = Ini_Int(s, "kill_money", c->match.kill_money);
    c->match.plant_money = Ini_Int(s, "plant_money", c->match.plant_money);
    c->match.max_money = Ini_Int(s, "max_money", c->match.max_money);
    c->match.buy_time = Ini_Float(s, "buy_time", c->match.buy_time);
    c->match.round_time = Ini_Float(s, "round_time", c->match.round_time);
    c->match.end_time = Ini_Float(s, "end_time", c->match.end_time);
    c->match.plant_time = Ini_Float(s, "plant_time", c->match.plant_time);
    c->match.defuse_time = Ini_Float(s, "defuse_time", c->match.defuse_time);
    c->match.bomb_time = Ini_Float(s, "bomb_time", c->match.bomb_time);
    c->match.bot_accuracy = Ini_Float(s, "bot_accuracy", c->match.bot_accuracy);
    c->match.bot_react = Ini_Float(s, "bot_react", c->match.bot_react);

    s = Ini_Find(ini, "game");
    Ini_CopyStr(s, "map", c->game.map, sizeof c->game.map, c->game.map);
    c->game.max_enemies = Ini_Int(s, "max_enemies", c->game.max_enemies);
    c->game.respawn_delay = Ini_Float(s, "respawn_delay", c->game.respawn_delay);
    Ini_CopyStr(s, "enemy_mix", c->game.enemy_mix, sizeof c->game.enemy_mix, c->game.enemy_mix);
    Ini_CopyStr(s, "loadout", c->game.loadout, sizeof c->game.loadout, c->game.loadout);
    Ini_CopyStr(s, "start_weapon", c->game.start_weapon, sizeof c->game.start_weapon, c->game.start_weapon);
}
