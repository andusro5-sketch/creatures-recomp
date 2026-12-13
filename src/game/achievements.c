/* achievements.c - see achievements.h */
#include "achievements.h"
#include "c64/machine.h"
#include "c64/vic.h"
#include "hud/font.h"
#ifdef CREATURES_RL_ACH
#include "rl_achievements.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Achievements A;
int ach_verbose;
const AchievementInfo achievement_info[ACH_COUNT] = {
    {"lillylakes",        "LILLY LAKES",        "Complete Lilly Lakes"},
    {"cavesofslime",      "CAVES OF SLIME",     "Complete the Caves of Slime"},
    {"rescue1",           "FUZZY FREED",        "Rescue Fuzzy from the first torture screen"},
    {"manicmeadows",      "MANIC MEADOWS",      "Complete Manic Meadows"},
    {"piranhaponds",      "PIRANHA PONDS",      "Complete Piranha Ponds"},
    {"rescue2",           "SAW MILL ESCAPE",    "Rescue Fuzzy from the saw mill"},
    {"gruesomegraveyard", "GRUESOME GRAVEYARD", "Complete the Gruesome Graveyard"},
    {"creepycastle",      "CREEPY CASTLE",      "Complete the Creepy Castle"},
    {"rescue3",           "LAST RESCUE",        "Rescue Fuzzy from the last torture screen"},
    {"ending",            "HOME AT LAST",       "Reach the ending"},
    {"untouchable",       "UNTOUCHABLE",        "Complete a level without losing a life"},
    {"firsttry",          "FIRST TRY",          "Rescue Fuzzy without losing a life"},
    {"cleansweep",        "CLEAN SWEEP",        "Complete a whole world without losing a life"},
    {"ironclyde",         "IRON CLYDE",         "Reach the ending without losing a life"},
    {"byawhisker",        "BY A WHISKER",       "Complete a level or torture screen on your last life"},
    {"tophero",           "TOP HERO",           "Get onto today's top heroes"},
    {"numberone",         "NUMBER ONE",         "Top today's top heroes"},
    {"persistence",       "PERSISTENCE",        "Play 10 games"},
};
/* what completing side B file n (1..9) unlocks; file 10 is the ending */
static const int part_ach[10] = { -1, ACH_LILLY_LAKES, ACH_CAVES_OF_SLIME, ACH_RESCUE1, ACH_MANIC_MEADOWS,
                                  ACH_PIRANHA_PONDS, ACH_RESCUE2, ACH_GRUESOME_GRAVEYARD, ACH_CREEPY_CASTLE, ACH_RESCUE3 };
static const char *const part_name[11] = { "", "Lilly Lakes", "Caves of Slime", "World 1 torture screen",
    "Manic Meadows", "Piranha Ponds", "The saw mill", "Gruesome Graveyard", "The Creepy Castle",
    "World 3 torture screen", "The ending" };

enum { FILE_NO = 0x12A2, LIVES = 0xB7BF, SCORE = 0xB7E4, TABLE = 0xFAF3 };
static char save_path[1100];
static struct {
    int running, cheated, finished, submitted;
    int file, lives;                       /* last frame's */
    int lost_part, lost_world, lost_game;
    long frames;                           /* since the new game */
    uint8_t table[32];                     /* today's top heroes' scores when this game started */
    int score_at_end;
} G = { .file = -1 };

/* Caught as they are written (the game moves on within a frame):
 * - a new game clears the score ($1875) and then sets 4 lives; nothing else sets 4 lives with no score in file 1
 *   (a part's bonus life comes after a load, and there is no load in file 1 once it is playing);
 * - a game ends at $1CBE (out of lives, or quit), which stores to $1CD8, or, from a torture screen, at $14A9, which
 *   writes $FF to the file number. */
static int new_game_seen, game_over_seen;
static void watch(u16 a, u8 v) {
    if (a == LIVES && v == 4 && M.ram[FILE_NO] == 1 && !(M.ram[SCORE] | M.ram[SCORE + 1] | M.ram[SCORE + 2] | M.ram[SCORE + 3]))
        new_game_seen = 1;
    if (a == 0x1CD8 || (a == FILE_NO && v == 0xFF)) game_over_seen = 1;
}

static void toast(const char *m) { snprintf(A.toast, sizeof A.toast, "%s", m); A.toast_frames = 200; }
static void unlock(int a) {
    if (!A.enabled || G.cheated || A.unlocked[a]) return;
#ifdef CREATURES_RL_ACH
    rl_ach_event(achievement_info[a].id);
#endif
    A.unlocked[a] = 1;
    if (ach_verbose) printf("achievement: %s\n", achievement_info[a].id);
    char m[48]; snprintf(m, sizeof m, "* %s *", achievement_info[a].name); toast(m);
    ach_save();
}
static void lboard(int id, long v) {
    if (G.cheated) return;
    if (ach_verbose) printf("leaderboard %d: %ld\n", id, v);
#ifdef CREATURES_RL_ACH
    rl_ach_lboard((uint32_t)id, (int32_t)v);
#endif
}
static int score(void) {
    int v = 0;
    for (int i = 0; i < 4; i++) { int d = M.ram[SCORE + i]; if (d > 9) return -1; v = v * 10 + d; }
    return v;
}
static int table_score(const uint8_t *t, int i) { return t[i * 4] * 1000 + t[i * 4 + 1] * 100 + t[i * 4 + 2] * 10 + t[i * 4 + 3]; }
static int table_ok(const uint8_t *t) { for (int i = 0; i < 32; i++) if (t[i] > 9) return 0; return 1; }

static void game_over(void) {   /* the end of a game, by game over or after the ending */
    if (!G.running) return;
    G.running = 0;
    G.score_at_end = score();
    if (!G.submitted && G.score_at_end >= 0) { lboard(1, G.score_at_end); G.submitted = 1; }
}

void ach_frame(int unlimited_lives) {
#ifdef CREATURES_RL_ACH
    rl_ach_frame();
#endif
    if (A.toast_frames > 0) A.toast_frames--;
    int file = M.ram[FILE_NO], lives = M.ram[LIVES] == 0xFF ? -1 : M.ram[LIVES];

    if (game_over_seen && G.running) game_over();
    if (new_game_seen) {   /* a new game */
        new_game_seen = 0;
        G.running = 1; G.finished = G.submitted = 0; G.cheated = 0; G.frames = 0;
        G.lost_part = G.lost_world = G.lost_game = 0; G.lives = lives;
        memcpy(G.table, &M.ram[TABLE], 32);
        A.games_played++;
        if (A.games_played >= 10) unlock(ACH_PERSISTENCE); else ach_save();
    }
    if (G.running && unlimited_lives && !G.cheated) {
        G.cheated = 1;
#ifdef CREATURES_RL_ACH
        rl_ach_casual("cheats");
#endif
        if (A.enabled) toast("UNLIMITED LIVES: NO ACHIEVEMENTS");
    }
    if (G.running) {
        G.frames++;
        if (G.lives >= -1 && lives < G.lives) G.lost_part = G.lost_world = G.lost_game = 1;
        if (file == G.file + 1 && G.file >= 1 && G.file <= 9) {   /* side B file G.file completed */
            int n = G.file, torture = n % 3 == 0;
            unlock(part_ach[n]);
            if (!G.lost_part) unlock(torture ? ACH_FIRST_TRY : ACH_UNTOUCHABLE);
            if (torture && !G.lost_world) unlock(ACH_CLEAN_SWEEP);
            if (G.lives == 0) unlock(ACH_BY_A_WHISKER);   /* lives is checked before the game's bonus life for the part */
            G.lost_part = 0;
            if (torture) G.lost_world = 0;
            if (file == 10) {
                G.finished = 1;
                unlock(ACH_ENDING);
                if (!G.lost_game) unlock(ACH_IRON_CLYDE);
                lboard(2, (long)(G.frames * 1000.0 / ACH_FPS));   /* fastest game, ms */
                game_over();
            }
        }
    }
    /* today's top heroes: a change since the last game began is the player's entry (the name comes later) */
    if (!G.running && !G.cheated && G.submitted && G.score_at_end > 0 && table_ok(&M.ram[TABLE]) && table_ok(G.table)
        && memcmp(&M.ram[TABLE], G.table, 32)) {
        for (int i = 0; i < 8; i++) if (table_score(&M.ram[TABLE], i) == G.score_at_end) {
            unlock(ACH_TOP_HERO);
            if (i == 0) unlock(ACH_NUMBER_ONE);
            break;
        }
        memcpy(G.table, &M.ram[TABLE], 32);
    }
#ifdef CREATURES_RL_ACH
    if (M.frame % 50 == 0) {
        char p[64];
        if (G.running && file >= 1 && file <= 10) snprintf(p, sizeof p, "%s, %d lives", part_name[file], lives < 0 ? 0 : lives);
        else if (G.finished) snprintf(p, sizeof p, "Rescued the Fuzzies!");
        else snprintf(p, sizeof p, "On the title screen");
        rl_ach_presence(p);
    }
#endif
    G.file = file; G.lives = lives; game_over_seen = 0;
}

void ach_draw(uint8_t *fb, int pitch, int w, int h, int x0) {
    if (!A.enabled || A.toast_frames <= 0 || !A.toast[0]) return;
#ifdef CREATURES_RL_ACH
    if (rl_ach_quiet_toasts()) return;   /* RecompLauncher shows its own */
#endif
    int tw = font_text_width(A.toast), cx = x0 + VIC_FB_X0 + 160, y = 4;
    for (int yy = y - 2; yy < y + 9 && yy < h; yy++)
        for (int x = cx - tw / 2 - 4; x < cx + tw / 2 + 4; x++) if (x >= 0 && x < w) fb[yy * pitch + x] = 0;
    font_draw(fb, pitch, w, h, cx - tw / 2, y, A.toast, 7, -1);
}

void ach_init(const char *path, const char *version) {
    int en = A.enabled;
    memset(&A, 0, sizeof A); A.enabled = en;
    snprintf(save_path, sizeof save_path, "%s", path ? path : "");
    machine_write_watch = watch;
#ifdef CREATURES_RL_ACH
    { static int once; if (!once) { once = 1; rl_ach_set_info("creatures-recomp", version); rl_ach_init("", NULL, NULL); } }
#else
    (void)version;
#endif
    FILE *f = save_path[0] ? fopen(save_path, "r") : NULL;
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='); if (!eq || line[0] == ';' || line[0] == '#') continue;
        *eq = 0; char *k = line, *v = eq + 1;
        while (*k == ' ') k++;
        for (char *e = k + strlen(k); e > k && e[-1] == ' '; ) *--e = 0;
        while (*v == ' ') v++;
        { char *c = strchr(v, ';'); if (c) *c = 0; }
        for (char *e = v + strlen(v); e > v && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' '); ) *--e = 0;
        if (!strcmp(k, "games_played")) A.games_played = atol(v);
        else if (!strcmp(k, "achievement")) for (int i = 0; i < ACH_COUNT; i++) if (!strcmp(v, achievement_info[i].id)) A.unlocked[i] = 1;
    }
    fclose(f);
#ifdef CREATURES_RL_ACH
    rl_ach_save_loaded();   /* what the file already had counts, but as earlier */
    for (int i = 0; i < ACH_COUNT; i++) if (A.unlocked[i]) rl_ach_event_earlier(achievement_info[i].id);
#endif
}

int ach_save(void) {
    if (!save_path[0]) return -1;
    FILE *f = fopen(save_path, "w");
    if (!f) return -1;
    fprintf(f, "; Creatures - the port's achievements. Delete this file to start afresh.\n");
    fprintf(f, "games_played = %ld\n", A.games_played);
    for (int i = 0; i < ACH_COUNT; i++) if (A.unlocked[i]) fprintf(f, "achievement = %s   ; %s\n", achievement_info[i].id, achievement_info[i].how);
    fclose(f);
    return 0;
}
