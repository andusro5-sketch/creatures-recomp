#include "settings.h"
#include <stdio.h>
#include <string.h>
static int fails;
static int same(const Settings *a, const Settings *b) {
    for (int i = 0; i < ACT_COUNT; i++) if (strcmp(a->keys[i], b->keys[i]) || strcmp(a->pad[i], b->pad[i])) return 0;
    return a->stick_deadzone == b->stick_deadzone && a->up_jumps == b->up_jumps && a->unlimited_lives == b->unlimited_lives &&
           a->sid_model == b->sid_model && a->volume == b->volume && a->music == b->music && a->fullscreen == b->fullscreen && a->scale == b->scale &&
           a->crt == b->crt && a->integer_scale == b->integer_scale && a->widescreen == b->widescreen && a->intro == b->intro && a->loading_seconds == b->loading_seconds && a->save_hiscores == b->save_hiscores && a->achievements == b->achievements;
}
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
int main(void) {
    const char *p = "test_settings.ini";
    CHECK(settings_save_default(p) == 0);
    Settings a, b; settings_default(&a); settings_default(&b);
    for (int i = 0; i < ACT_COUNT; i++) { strcpy(b.keys[i], "zz"); strcpy(b.pad[i], "zz"); }
    b.stick_deadzone = 1; b.sid_model = 8580; b.volume = 3; b.scale = 1; b.fullscreen = 1; b.up_jumps = 0;
    int bad = -1;
    CHECK(settings_load(p, &b, &bad) == 0 && bad == 0);
    CHECK(same(&a, &b));                                 /* the default file reads back as the defaults */
    a.crt = 1; a.widescreen = 1; a.unlimited_lives = 1; a.intro = 0; a.save_hiscores = 0; a.achievements = 0; a.music = 0; a.loading_seconds = 7; a.volume = 40; a.up_jumps = 0; strcpy(a.keys[ACT_JUMP], "Left Shift");
    CHECK(settings_save(p, &a) == 0); settings_default(&b); CHECK(settings_load(p, &b, &bad) == 0 && bad == 0); CHECK(same(&a, &b));
    FILE *f = fopen(p, "w");
    fprintf(f, "  [Keyboard]\nJUMP = Left Shift ; comment\nshoot=  Keypad 0 , Right Alt\nnonsense\n[controller]\njump = b\nstick_deadzone = 99999\n"
               "[sound]\nsid_model=8580\nvolume = -5\n[window]\nscale = 12\nfullscreen=on\n[game]\nup_jumps = 0\nunlimited_lives = 1\nfoo = 1\n");
    fclose(f);
    settings_default(&b);
    CHECK(settings_load(p, &b, &bad) == 0);
    CHECK(bad == 2);                                     /* "nonsense" and "foo" */
    CHECK(!strcmp(b.keys[ACT_JUMP], "Left Shift"));
    CHECK(!strcmp(b.keys[ACT_SHOOT], "Keypad 0 , Right Alt"));
    CHECK(!strcmp(b.keys[ACT_LEFT], "A, Left"));         /* untouched keys keep their defaults */
    CHECK(!strcmp(b.pad[ACT_JUMP], "b"));
    CHECK(b.stick_deadzone == 32767 && b.sid_model == 8580 && b.volume == 0 && b.scale == 8 && b.fullscreen == 1);
    CHECK(b.up_jumps == 0 && b.unlimited_lives == 1);
    CHECK(settings_load("does_not_exist.ini", &b, &bad) == -1);
    remove(p);
    printf("%d failures\n", fails);
    return fails != 0;
}
