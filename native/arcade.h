#pragma once
#include <stdbool.h>
#ifdef ARCADE
void play_snake(void);
void play_drop(void);
void play_paw(void);
void play_sky(void);
void play_video(void);
void prepare_menu_panel(bool force_reset);
bool leave_game(void);
#else
static inline bool leave_game(void) { return false; }
#endif
