#pragma once
#include <stdint.h>
#include <stdbool.h>

bool card_init(void);
void card_stop(void);
bool card_read(uint32_t lba, uint32_t sectors, void *dst);
// Read-only FAT32, root directory, one 8.3 file.
uint32_t movie_open(void);
bool movie_read(uint32_t sector, uint32_t sectors, void *dst);

// Last card transaction and FAT mount stage, for USB diagnostics.
extern uint32_t sd_status[8];
