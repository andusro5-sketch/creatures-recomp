#include "input.h"

InputConfig input_cfg = { 8000, 1 };
static InputDevice cur, prev;

void input_default_config(InputConfig *c) { c->stick_deadzone = 8000; c->up_jumps_in_play = 1; }
void input_update(const InputDevice *d) { prev = cur; cur = *d; }

static int st_left(void)  { return cur.stick_x < -input_cfg.stick_deadzone; }
static int st_right(void) { return cur.stick_x >  input_cfg.stick_deadzone; }
static int st_up(void)    { return cur.stick_y < -input_cfg.stick_deadzone; }
static int st_down(void)  { return cur.stick_y >  input_cfg.stick_deadzone; }

static uint8_t pack(int up, int down, int left, int right, int fire) {
    uint8_t v = 0xFF;                       /* active low */
    if (left && right) left = right = 0;    /* never send both: a real stick can't */
    if (up && down) up = down = 0;
    if (up)    v &= ~0x01;
    if (down)  v &= ~0x02;
    if (left)  v &= ~0x04;
    if (right) v &= ~0x08;
    if (fire)  v &= ~0x10;
    return v;
}

uint8_t input_joy_gameplay(void) {
    int left = cur.dpad_left || st_left(), right = cur.dpad_right || st_right();
    int up = cur.btn_jump || (input_cfg.up_jumps_in_play && (cur.dpad_up || st_up()));
    int down = cur.dpad_down || st_down();
    return pack(up, down, left, right, cur.btn_shoot);
}

uint8_t input_joy_menu(void) {
    return pack(cur.dpad_up || cur.menu_up_extra || st_up(), cur.dpad_down || st_down(),
                cur.dpad_left || st_left(), cur.dpad_right || st_right(),
                cur.btn_confirm || cur.btn_shoot);
}

int input_confirm_held(void) { return cur.btn_confirm || cur.btn_shoot; }
int input_pause_held(void) { return cur.btn_start; }
