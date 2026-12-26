#pragma once
#include <stdint.h>
#include <stdbool.h>

// One sound per event. Higher indices take priority within a frame.
enum Effect {
    SFX_FIRE, SFX_HIT, SFX_APPLE, SFX_ROTATE, SFX_LAND, SFX_CLEAR,
    SFX_STAR, SFX_GO, SFX_SUCCESS, SFX_EARLY, SFX_SLOW, SFX_LOST, SFX_WON
};
#ifdef ARCADE
bool sound_muted(void);
void sound_toggle(void);
#endif
void sound_init(void);
void sound_play(enum Effect effect);
void sound_poll(uint32_t now);
void silence(void);
void sound_shutdown(void);
