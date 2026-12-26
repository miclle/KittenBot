#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { SAMPLES=2000 };
void pcm_fill(unsigned half,const uint8_t *src,unsigned level);
void pcm_start(void);
void pcm_test(void);
void pcm_mute(bool mute);
void pcm_stop(void);
int pcm_boundary(unsigned playing);
uint32_t pcm_remaining(void);
