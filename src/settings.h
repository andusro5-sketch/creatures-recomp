/* settings.h - creatures.ini: controls, sound, window and extras.
 * The file is plain "key = value" lines in [sections]; ';' or '#' start a comment.
 * A commented default file is written on first run. Unknown keys are reported and ignored. */
#ifndef CREATURES_SETTINGS_H
#define CREATURES_SETTINGS_H

enum { ACT_LEFT, ACT_RIGHT, ACT_UP, ACT_DOWN, ACT_JUMP, ACT_SHOOT, ACT_CONFIRM, ACT_PAUSE, ACT_MENU, ACT_COUNT };
#define SETTINGS_LIST 96   /* "W, Up" style list of names */

typedef struct {
    char keys[ACT_COUNT][SETTINGS_LIST];   /* keyboard: SDL key names, comma separated */
    char pad[ACT_COUNT][SETTINGS_LIST];    /* controller: SDL button names (a, b, x, y, back, start, dpup...) */
    int stick_deadzone;                    /* 0..32767 */
    int up_jumps;                          /* [game] 1 = up on the stick/D-pad also jumps (the original control) */
    int unlimited_lives;                   /* [game] a lost life is given back */
    int sid_model;                         /* [sound] 6581 or 8580 */
    int volume;                            /* [sound] 0..100 % */
    int music;                             /* [sound] music in the levels (the game's own switch on "get ready") */
    int fullscreen, scale, crt, integer_scale;   /* [window] */
    int widescreen;                        /* [window] 1 = 16:9, more of the level at the sides */
    int intro;                             /* [extras] the cassette's loading screen and music at start */
    int loading_seconds;                   /* [extras] how long the game's "LOADING x.y" screen stays up, 0..10 */
    int save_hiscores;                     /* [extras] keep "today's top heroes" between sessions */
    int achievements;                      /* [extras] the port's achievements (and RecompLauncher's) */
} Settings;

extern const char *const settings_action_names[ACT_COUNT];   /* "left", "right", ... as used in the file */
void settings_default(Settings *s);
/* returns 0 if the file was read, -1 if it does not exist; malformed lines are skipped (count in *bad if given) */
int  settings_load(const char *path, Settings *s, int *bad);
int  settings_save_default(const char *path);   /* writes the commented default file */
int  settings_save(const char *path, const Settings *s);   /* writes all settings (same commented layout) */
#endif
