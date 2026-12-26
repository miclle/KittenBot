#pragma once
// Meowbit STM32F401. UF2 leaves the CPU on the 16 MHz HSI.
#include <stdint.h>
#include <stdbool.h>
#include "usb/update.h"
#include "arcade.h"
#define REG(p) (*(volatile uint32_t *)(p))
#define GPIOA 0x40020000u
#define GPIOB 0x40020400u
#define GPIOC 0x40020800u
#define BIT(i) (1u << (i))
#define BS(port) REG((port) + 0x18)
#define TICK REG(0x40000024u)
#define RED 0xf9c9
#define GREEN 0x37f2
#define SKY 0x563f
#define GOLD 0xfe04
#define INK 0x0870
#define WHITE 0xffff

#if !defined(ARCADE) || defined(ARCADE_MAIN)
void reset(void);
static void fault(void) { for (;;) {} }
__attribute__((section(".vectors"), used))
const uintptr_t vectors[16] = {
    0x20017ff8, (uintptr_t)reset, (uintptr_t)fault, (uintptr_t)fault
};
#endif

static void output(uint32_t port, unsigned n, bool hi) {
    BS(port) = BIT(n + (hi ? 0 : 16));
    REG(port) = (REG(port) & ~(3u << (2*n))) | BIT(2*n);
}
static void button(uint32_t port, unsigned n) {
    REG(port) &= ~(3u << (2*n));
    REG(port+12) = (REG(port+12) & ~(3u << (2*n))) | BIT(2*n);
}
static inline bool pressed(void) {
    update_poll();
    return !(REG(GPIOB+16) & BIT(9));
}

// On a title screen only, hold Down for 2.5 seconds to enter UF2.
static inline void update_key(bool down) {
    static bool holding;
    static uint32_t began;
    if (down && !holding) began = TICK;
    if (down && TICK-began >= 2500) update_boot();
    holding = down;
}
static void wait_ms(uint32_t n) {
    uint32_t t = TICK;
    while (TICK-t < n) update_poll();
}
static inline void led(bool red, bool green) {
    BS(GPIOB) = BIT(red ? 4 : 20) | BIT(green ? 5 : 21);
}

// Match Meowbit CF2 DISPLAY_CFG0=0x40: controller columns are screen Y.
// The panel scans a whole vertical strip before advancing to the next X.
enum { WIDTH=160, HEIGHT=128 };
#ifdef ARCADE
extern uint16_t frame[WIDTH][HEIGHT];
#else
static uint16_t frame[WIDTH][HEIGHT];
#endif
#define SPI2_CR1 REG(0x40003800u)
#define SPI2_SR  REG(0x40003808u)
#define SPI2_DR  (*(volatile uint8_t *)0x4000380cu)
static void send(uint8_t value) {
    while (!(SPI2_SR & BIT(1))) {}
    SPI2_DR=value;
    while (!(SPI2_SR & BIT(0))) {}
    (void)SPI2_DR;
}
static void finish(void) {
    while (SPI2_SR & BIT(7)) {}
    BS(GPIOB)=BIT(12);
}
static void cmd(uint8_t op) {
    finish();
    BS(GPIOA)=BIT(24);
    BS(GPIOB)=BIT(28);
    send(op);
    while (SPI2_SR & BIT(7)) {}
    BS(GPIOA)=BIT(8);
}
static inline void begin_frame_write(void) {
    cmd(0x2a); send(0); send(0); send(0); send(HEIGHT-1);
    cmd(0x2b); send(0); send(0); send(0); send(WIDTH-1);
    cmd(0x2c);
}
static void __attribute__((unused)) init_screen(void) {
    output(GPIOB,1,true);  // deselect external flash
    output(GPIOB,12,true);
    output(GPIOA,8,true);
    output(GPIOB,3,false);
    output(GPIOB,10,false);
    REG(0x40023840u) |= BIT(14);  // SPI2
    REG(0x40023820u) |= BIT(14);
    REG(0x40023820u) &= ~BIT(14);
    // PB13/PB15 AF5, SCK and MOSI. Leave flash MISO as an input.
    REG(GPIOB+0x24)=(REG(GPIOB+0x24)&~0xf0f00000u)|0x50500000u;
    REG(GPIOB+8)=(REG(GPIOB+8)&~0xcc000000u)|0x88000000u;
    REG(GPIOB)=(REG(GPIOB)&~0xfc000000u)|0x88000000u;
    SPI2_CR1=BIT(9)|BIT(8)|BIT(3)|BIT(2)|BIT(1)|BIT(0); // master, mode 3, 4 MHz
    SPI2_CR1|=BIT(6);
    wait_ms(80);
    BS(GPIOB)=BIT(10);
    wait_ms(180);
    cmd(1); finish(); wait_ms(160);
    cmd(0x11); finish(); wait_ms(500);
    cmd(0x20);
    cmd(0xb4); send(3);
    cmd(0x3a); send(5);
    cmd(0x36); send(0x40);
    cmd(0xb1); send(0); send(6); send(3);
    cmd(0x13); finish(); wait_ms(20);
    cmd(0x29); finish(); wait_ms(60);
#ifdef LCD_CONTINUOUS_WRITE
    // ST7735S 9.7.1: after the last pixel the RAM pointer wraps to the
    // window origin. Keep CS asserted and D/C high until reinitialization.
    begin_frame_write();
#endif
}
static void present(void) {
#ifndef LCD_CONTINUOUS_WRITE
    begin_frame_write();
#endif
    for (int x=0;x<WIDTH;x++) {
#ifdef SCREEN_POLL
        if ((x & 3)==0) SCREEN_POLL();
#endif
        for (int y=0;y<HEIGHT;y++) {
            uint16_t c=frame[x][y];
            send(c>>8);
            send(c);
        }
    }
#ifndef LCD_CONTINUOUS_WRITE
    finish();
#endif
    BS(GPIOB)=BIT(3);
}
static void rect(int x,int y,int w,int h,uint16_t c) {
    for (int i=x;i<x+w;i++)
        for (int j=y;j<y+h;j++)
            frame[i][j]=c;
}
static inline void board_init(void) {
    __asm volatile("cpsid i");
    extern uint32_t _idata[], _data[], _edata[], _bss[], _ebss[];
    uint32_t *src = _idata;
    for (uint32_t *p = _data; p < _edata;) *p++ = *src++;
    for (uint32_t *p = _bss; p < _ebss;) *p++ = 0;
    REG(0x40023830u) |= 7;  // GPIO A-C
    REG(0x40023840u) |= 1;  // TIM2, 32-bit millisecond counter
    (void)REG(0x40023840u);
    REG(0x40000028u)=15999;
    REG(0x40000014u)=1;
    REG(0x40000000u)=1;
    button(GPIOB,9);
    button(GPIOC,3);
}
