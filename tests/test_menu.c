/* pause menu: navigation and value changes (no SDL needed) */
#include "frontend/menu.h"
#include <stdio.h>
#include <string.h>
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static int press(Menu *m, Settings *s, InputDevice d) { InputDevice none = {0}; int r = menu_update(m, s, &d); r |= menu_update(m, s, &none); return r; }
int main(int argc, char **argv) {
    Settings s; settings_default(&s); Menu m = {0}; menu_open(&m);
    InputDevice down = {0}, right = {0}, left = {0}, ok = {0}, back = {0}, up = {0};
    down.dpad_down = 1; right.dpad_right = 1; left.dpad_left = 1; ok.btn_confirm = 1; back.btn_menu = 1; up.dpad_up = 1;
    press(&m, &s, down); CHECK(press(&m, &s, ok) & MENU_CHANGED); CHECK(s.unlimited_lives == 1);   /* unlimited lives */
    press(&m, &s, down); press(&m, &s, right); CHECK(s.up_jumps == 0);                           /* up jumps */
    press(&m, &s, down); press(&m, &s, ok); CHECK(s.widescreen == 1);                            /* widescreen */
    press(&m, &s, down); press(&m, &s, ok); CHECK(s.crt == 1);                                   /* crt */
    for (int i = 0; i < 4; i++) press(&m, &s, down);                                              /* -> volume */
    press(&m, &s, left); CHECK(s.volume == 90); press(&m, &s, right); press(&m, &s, right); CHECK(s.volume == 100);
    CHECK(s.music == 1); press(&m, &s, down); press(&m, &s, ok); CHECK(s.music == 0);            /* music: on by default */
    press(&m, &s, down); press(&m, &s, ok); CHECK(s.intro == 0);                                 /* loading screen */
    press(&m, &s, down); press(&m, &s, ok); CHECK(s.save_hiscores == 0);                         /* keep high scores */
    press(&m, &s, down); press(&m, &s, ok); CHECK(s.achievements == 0);                          /* achievements */
    CHECK(press(&m, &s, back) & MENU_CLOSED); CHECK(!m.open);
    /* Esc then keyboard Up (bound to both up and jump) must not wrap round to QUIT and choose it */
    { menu_open(&m); InputDevice kup = {0}; kup.dpad_up = 1; kup.btn_jump = 1;
      int r = press(&m, &s, kup); CHECK(m.sel != 0 && !(r & MENU_QUIT)); CHECK(m.open);
      r = press(&m, &s, kup); CHECK(!(r & MENU_QUIT)); }
    /* QUIT and RESTART need a second press; moving away cancels */
    { menu_open(&m); press(&m, &s, up);                                            /* RESUME -> QUIT */
      CHECK(!(press(&m, &s, ok) & MENU_QUIT)); CHECK(m.open);
      CHECK(press(&m, &s, ok) & MENU_QUIT);
      menu_open(&m); press(&m, &s, up); press(&m, &s, ok); press(&m, &s, up); press(&m, &s, down);
      CHECK(!(press(&m, &s, ok) & MENU_QUIT));                                     /* armed again, not quit */
      menu_open(&m); press(&m, &s, up); press(&m, &s, up);                         /* -> RESTART GAME */
      CHECK(!(press(&m, &s, ok) & MENU_RESET)); CHECK(press(&m, &s, ok) & MENU_RESET); CHECK(!m.open); }
    /* Space is both confirm and shoot: it changes the option and does not close the menu; shoot alone closes */
    { menu_open(&m); InputDevice sp = {0}; sp.btn_confirm = 1; sp.btn_shoot = 1; press(&m, &s, down);
      int was = s.unlimited_lives; press(&m, &s, sp); CHECK(s.unlimited_lives != was); CHECK(m.open);
      InputDevice b = {0}; b.btn_shoot = 1; CHECK(press(&m, &s, b) & MENU_CLOSED); }
    if (argc > 1) {   /* picture for a visual check */
        static uint8_t fb[272][384]; memset(fb, 14, sizeof fb); menu_open(&m); m.sel = 2;
        menu_draw(&m, &s, &fb[0][0], 384, 384, 272, 0);
        FILE *f = fopen(argv[1], "wb"); fprintf(f, "P5 384 272 15\n"); fwrite(fb, 1, sizeof fb, f); fclose(f);
    }
    printf("%d failures\n", fails);
    return fails != 0;
}
