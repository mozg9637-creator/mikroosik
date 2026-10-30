#ifndef GAME_H
#define GAME_H
#include "../drivers/gfx.h"
#include "../drivers/mouse.h"

typedef struct {
    int ball_x, ball_y;
    int ball_vx, ball_vy;
    int player_y;   // левая ракетка (игрок, управляется мышью)
    int ai_y;       // правая ракетка (простой ИИ)
    int player_score;
    int ai_score;
    int initialized;
} game_state_t;

void game_init(game_state_t* g);
void game_update(game_state_t* g, mouse_state_t* mouse, int win_x, int win_y, int win_w, int win_h);
void game_render(game_state_t* g, gfx_context_t* gfx, int win_x, int win_y, int win_w, int win_h);

#endif
