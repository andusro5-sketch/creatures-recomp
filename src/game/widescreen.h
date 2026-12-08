/* widescreen.h - more of the level either side of the original 4:3 playfield (16:9 picture). */
#ifndef CREATURES_WIDESCREEN_H
#define CREATURES_WIDESCREEN_H
void widescreen_set(int on);
int  widescreen_on(void);
/* level column (in characters) shown in screen column 0 this frame, or -1 when no level is on screen */
int  widescreen_level_column(void);
#endif
