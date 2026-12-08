#include <stdio.h>
#include "../src/input.h"
static int fails;
#define EXPECT(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); fails++; } else printf("ok:   %s\n", msg); } while (0)
static void set(InputDevice d) { input_update(&d); }
int main(void) {
    InputDevice d;
    input_default_config(&input_cfg);
    d = (InputDevice){0}; d.btn_jump = 1; set(d);
    EXPECT((input_joy_gameplay() & 0x01) == 0, "jump button -> joystick up in play");
    d = (InputDevice){0}; d.dpad_up = 1; set(d);
    EXPECT((input_joy_gameplay() & 0x01) == 0, "D-pad up jumps by default (the original control)");
    EXPECT((input_joy_menu() & 0x01) == 0,     "D-pad up is up on the screens");
    input_cfg.up_jumps_in_play = 0; set(d);
    EXPECT((input_joy_gameplay() & 0x01) != 0, "with up_jumps off, D-pad up does not jump");
    d = (InputDevice){0}; d.stick_y = -30000; set(d);
    EXPECT((input_joy_gameplay() & 0x01) != 0, "with up_jumps off, stick up does not jump");
    d = (InputDevice){0}; d.btn_jump = 1; set(d);
    EXPECT((input_joy_gameplay() & 0x01) == 0, "with up_jumps off, the jump button still jumps");
    input_default_config(&input_cfg);
    d = (InputDevice){0}; d.stick_x = 5000; set(d);
    EXPECT((input_joy_gameplay() & 0x08) != 0, "stick inside dead-zone ignored");
    d.stick_x = 20000; set(d);
    EXPECT((input_joy_gameplay() & 0x08) == 0, "stick right -> right");
    d = (InputDevice){0}; d.dpad_left = 1; d.stick_x = 30000; set(d);
    EXPECT((input_joy_gameplay() & 0x0C) == 0x0C, "left+right together cancel (impossible on a real stick)");
    d = (InputDevice){0}; d.btn_shoot = 1; set(d);
    EXPECT((input_joy_gameplay() & 0x10) == 0, "shoot -> fire");
    EXPECT((input_joy_menu() & 0x10) == 0, "shoot -> fire on the screens too");
    d = (InputDevice){0}; d.btn_confirm = 1; set(d);
    EXPECT((input_joy_menu() & 0x10) == 0 && input_confirm_held(), "confirm -> fire on the screens");
    EXPECT((input_joy_gameplay() & 0x10) != 0, "confirm alone does not shoot in play");
    d = (InputDevice){0}; d.btn_start = 1; set(d);
    EXPECT(input_pause_held(), "pause button -> RUN/STOP");
    d = (InputDevice){0}; set(d);
    EXPECT(input_joy_gameplay() == 0xFF && input_joy_menu() == 0xFF, "nothing held -> $FF");
    printf("%d failures\n", fails); return fails != 0;
}
