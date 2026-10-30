#ifndef WM_H
#define WM_H

#include "../drivers/gfx.h"
#include "../drivers/mouse.h"

#define MAX_WINDOWS 16
#define TITLEBAR_HEIGHT 24
#define CLOSE_BTN_SIZE 16
#define NOTEPAD_TEXT_MAX 2048
#define CMD_INPUT_MAX 96

typedef enum {
    WIN_TYPE_PLAIN,
    WIN_TYPE_NOTEPAD,
    WIN_TYPE_FILEMANAGER,
    WIN_TYPE_INSTALLER,
    WIN_TYPE_SETTINGS,
    WIN_TYPE_GAME,
    WIN_TYPE_CMD,
    WIN_TYPE_CALC
} window_type_t;

#define SAVE_BTN_SIZE 16

typedef struct {
    int x, y, w, h;
    char title[64];
    int visible;
    int is_dragging;
    window_type_t type;

    char text[NOTEPAD_TEXT_MAX];
    int text_len;
    int cursor_visible_timer;
    int save_flash_timer; // короткая зелёная вспышка кнопки Save после сохранения

    // WIN_TYPE_CMD: командная строка терминала (text/text_len выше здесь
    // используются как прокручиваемая история вывода, а это - текущая
    // ещё не отправленная строка ввода).
    char cmd_input[CMD_INPUT_MAX];
    int cmd_input_len;

    int fm_dir;
    int show_popup;
    char popup_text[256];

    void* installer_state;
    void* game_state;
} window_t;

typedef struct {
    window_t windows[MAX_WINDOWS];
    int window_count;
    int dragging_window;
    int drag_offset_x, drag_offset_y;
    int active_window;
} wm_state_t;

void wm_init(wm_state_t* wm);
int  wm_create_window(wm_state_t* wm, int x, int y, int w, int h, const char* title, window_type_t type);
void wm_render(wm_state_t* wm, gfx_context_t* gfx);
void wm_handle_mouse(wm_state_t* wm, mouse_state_t* mouse);
void wm_update_games(wm_state_t* wm, mouse_state_t* mouse);
void wm_handle_key(wm_state_t* wm, char c);
void wm_close_window(wm_state_t* wm, int index);
void wm_focus_window(wm_state_t* wm, int index);

#endif
