#pragma once
#include <stdint.h>
#include <stdbool.h>

void player_init(void);
#ifdef ARCADE
void player_exit(void);
#endif
void player_poll(void *frame);
void player_suspend(void);
void player_status(uint32_t *reply);
void player_message(const char *title,const char *action);
void volume_overlay(unsigned level);
void display(void);
void panel_reset(bool test);
bool panel_fault(void);
void player_resume(uint32_t frame,uint32_t count,uint32_t level);
