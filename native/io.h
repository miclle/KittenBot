#pragma once
#include <stdint.h>
#include <stdbool.h>

#define REG(p) (*(volatile uint32_t *)(p))
#define GPIOA 0x40020000u
#define GPIOB 0x40020400u
#define GPIOC 0x40020800u
#define BIT(i) (1u << (i))
#define BS(port) REG((port) + 0x18)
#define TICK REG(0x40000024u)

static inline void output(uint32_t port, unsigned n, bool hi) {
    BS(port) = BIT(n + (hi ? 0 : 16));
    REG(port) = (REG(port) & ~(3u << (2*n))) | BIT(2*n);
}
