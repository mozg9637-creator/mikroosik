#include "game.h"

#define PADDLE_H 48
#define PADDLE_W 8
#define BALL_SIZE 8
#define TOP_MARGIN 24 // под заголовком окна + счёт

void game_init(game_state_t* g) {
    g->ball_x = 140; g->ball_y = 80;
    g->ball_vx = 3; g->ball_vy = 2;
    g->player_y = 60;
    g->ai_y = 60;
    g->player_score = 0;
    g->ai_score = 0;
    g->initialized = 1;
}

void game_update(game_state_t* g, mouse_state_t* mouse, int win_x, int win_y, int win_w, int win_h) {
    (void)win_x;
    if (!g->initialized) game_init(g);

    int play_h = win_h - TOP_MARGIN - 8;
    int play_w = win_w - 16;

    // Ракетка игрока следует за курсором мыши по вертикали внутри окна.
    int local_my = mouse->y - (win_y + TOP_MARGIN);
    g->player_y = local_my - PADDLE_H / 2;
    if (g->player_y < 0) g->player_y = 0;
    if (g->player_y > play_h - PADDLE_H) g->player_y = play_h - PADDLE_H;

    // Простой ИИ: догоняет мяч с ограниченной скоростью.
    int ball_center = g->ball_y + BALL_SIZE / 2;
    int ai_center = g->ai_y + PADDLE_H / 2;
    if (ai_center < ball_center - 4) g->ai_y += 2;
    else if (ai_center > ball_center + 4) g->ai_y -= 2;
    if (g->ai_y < 0) g->ai_y = 0;
    if (g->ai_y > play_h - PADDLE_H) g->ai_y = play_h - PADDLE_H;

    g->ball_x += g->ball_vx;
    g->ball_y += g->ball_vy;

    if (g->ball_y <= 0 || g->ball_y >= play_h - BALL_SIZE) g->ball_vy = -g->ball_vy;

    // Столкновение с ракеткой игрока (слева)
    if (g->ball_x <= PADDLE_W && g->ball_x > 0 &&
        g->ball_y + BALL_SIZE >= g->player_y && g->ball_y <= g->player_y + PADDLE_H) {
        g->ball_vx = -g->ball_vx;
        g->ball_x = PADDLE_W + 1;
    }
    // Столкновение с ракеткой ИИ (справа)
    int ai_x = play_w - PADDLE_W;
    if (g->ball_x + BALL_SIZE >= ai_x && g->ball_x < ai_x + PADDLE_W &&
        g->ball_y + BALL_SIZE >= g->ai_y && g->ball_y <= g->ai_y + PADDLE_H) {
        g->ball_vx = -g->ball_vx;
        g->ball_x = ai_x - BALL_SIZE - 1;
    }

    if (g->ball_x < 0) {
        g->ai_score++;
        g->ball_x = play_w / 2; g->ball_y = play_h / 2;
        g->ball_vx = 3;
    } else if (g->ball_x > play_w) {
        g->player_score++;
        g->ball_x = play_w / 2; g->ball_y = play_h / 2;
        g->ball_vx = -3;
    }
}

static void draw_digit(gfx_context_t* gfx, int x, int y, int val, uint32_t color) {
    char c = '0' + (val % 10);
    gfx_draw_char(gfx, x, y, c, color);
}

void game_render(game_state_t* g, gfx_context_t* gfx, int win_x, int win_y, int win_w, int win_h) {
    if (!g->initialized) game_init(g);

    int play_x = win_x + 8;
    int play_y = win_y + TOP_MARGIN;
    int play_w = win_w - 16;
    int play_h = win_h - TOP_MARGIN - 8;

    gfx_fill_rect(gfx, play_x, play_y, play_w, play_h, 0x0F1A24);
    gfx_draw_rect(gfx, play_x, play_y, play_w, play_h, 0x2E86FF);

    // Центральная пунктирная линия
    for (int yy = 0; yy < play_h; yy += 12) {
        gfx_fill_rect(gfx, play_x + play_w / 2 - 1, play_y + yy, 2, 6, 0x35506B);
    }

    draw_digit(gfx, play_x + play_w / 2 - 20, play_y + 6, g->player_score, COLOR_ACCENT);
    draw_digit(gfx, play_x + play_w / 2 + 14, play_y + 6, g->ai_score, 0xFF5C7A);

    gfx_fill_rect(gfx, play_x, play_y + g->player_y, PADDLE_W, PADDLE_H, COLOR_ACCENT);
    gfx_fill_rect(gfx, play_x + play_w - PADDLE_W, play_y + g->ai_y, PADDLE_W, PADDLE_H, 0xFF5C7A);
    gfx_fill_rect(gfx, play_x + g->ball_x, play_y + g->ball_y, BALL_SIZE, BALL_SIZE, COLOR_WHITE);
}
