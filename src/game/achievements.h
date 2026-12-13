/* achievements.h - the port's achievements, leaderboards and "now playing" line for RecompLauncher (Recomp
 * Achievements SDK), plus its own unlock messages and save file. Everything is worked out by reading the game's
 * memory once per frame; nothing is written into the game.
 *
 * What it reads: the side B file number at $12A2 (the game's progress: 1-3 world 1, 4-6 world 2, 7-9 world 3,
 * 10 the ending, $FF game over; see docs/ARCHITECTURE.md), lives at $B7BF, the score at $B7E4 (four digits 0-9)
 * and today's top heroes at $FAF3. */
#ifndef CREATURES_ACHIEVEMENTS_H
#define CREATURES_ACHIEVEMENTS_H
#include <stdint.h>

#define ACH_FPS 50.1245   /* PAL C64 frame rate: times are counted in emulated frames */

enum {
    ACH_LILLY_LAKES, ACH_CAVES_OF_SLIME, ACH_RESCUE1, ACH_MANIC_MEADOWS, ACH_PIRANHA_PONDS, ACH_RESCUE2,
    ACH_GRUESOME_GRAVEYARD, ACH_CREEPY_CASTLE, ACH_RESCUE3, ACH_ENDING,
    ACH_UNTOUCHABLE, ACH_FIRST_TRY, ACH_CLEAN_SWEEP, ACH_IRON_CLYDE, ACH_BY_A_WHISKER,
    ACH_TOP_HERO, ACH_NUMBER_ONE, ACH_PERSISTENCE,
    ACH_COUNT
};
typedef struct { const char *id, *name, *how; } AchievementInfo;
extern const AchievementInfo achievement_info[ACH_COUNT];

typedef struct {
    int enabled;                   /* [extras] achievements: unlock and show them */
    unsigned char unlocked[ACH_COUNT];
    long games_played;
    char toast[48]; int toast_frames;   /* the message on screen ("* TOP HERO *") */
} Achievements;
extern Achievements A;

/* save_path: the port's own file (creatures_achievements.txt); NULL or "" keeps nothing on disk */
void ach_init(const char *save_path, const char *version);
/* after each emulated frame; unlimited_lives: the port's cheat is on (such games unlock nothing) */
void ach_frame(int unlimited_lives);
/* the unlock message over the picture (palette-index picture; its 4:3 part starts at x0) */
void ach_draw(uint8_t *fb, int pitch, int w, int h, int x0);
int  ach_save(void);
/* testing: print each unlock and leaderboard entry to stdout */
extern int ach_verbose;
#endif
