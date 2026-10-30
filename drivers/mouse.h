#ifndef MOUSE_H
#define MOUSE_H
typedef struct {
    int x, y;
    int left_button;
    int right_button;
    int dx, dy;
} mouse_state_t;
void mouse_init(int screen_width, int screen_height);
mouse_state_t mouse_get_state(void);
#endif
