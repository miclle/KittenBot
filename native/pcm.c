#include "io.h"
#include "pcm.h"

// TIM3 clocks a 16 kHz DMA stream into the duty register of TIM4_CH3
// (PB8). At 32 kHz carrier, the peak duty is limited to 30%.
#define T3(n) REG(0x40000400u+(n))
#define T4(n) REG(0x40000800u+(n))
#define DMA(n) REG(0x40026000u+(n))
#define CR DMA(0x40) // DMA1 stream 2, channel 5
static uint16_t samples[2][SAMPLES];

void pcm_fill(unsigned half,const uint8_t *src,unsigned level) {
    // Level 1 retains the original transfer curve. The four-sample
    // difference emphasizes 2 kHz at 16 kHz without raising the DC bias.
    int boost=(int)level-1;
    int knee=level==1 ? 10 : level==2 ? 6 : 4;
    for (unsigned i=0;i<SAMPLES;i++) {
        int v=(int)src[i]-128;
        if (i>=4) v+=boost*((int)src[i]-src[i-4]);
        int magnitude=v<0?-v:v;
        samples[half][i]=225+225*v/(knee+magnitude);
    }
}

void pcm_mute(bool mute) {
    T4(0x20)=mute?0:BIT(8);
    if (mute) output(GPIOB,8,false);
    else {
        REG(GPIOB+0x24)=(REG(GPIOB+0x24)&~15u)|2;
        REG(GPIOB)=(REG(GPIOB)&~(3u<<16))|(2u<<16);
    }
}

void pcm_stop(void) {
    T3(0)=0;
    CR&=~1u;
    while (CR&1) {}
    T4(0)=0;
    pcm_mute(true);
}

void pcm_start(void) {
    REG(0x40023840u)|=BIT(1)|BIT(2);
    (void)REG(0x40023840u);
    T4(0x28)=0;
    T4(0x2c)=1499;
    T4(0x1c)=(6u<<4)|BIT(3);
    T4(0x3c)=225;
    T4(0x14)=1;
    T4(0)=1;
    T3(0x0c)=0;
    T3(0x28)=0;
    T3(0x2c)=2999;
    T3(0x14)=1;
    DMA(8)=0x3d0000;
    DMA(0x48)=0x4000083cu;
    DMA(0x4c)=(uintptr_t)samples;
    DMA(0x44)=2*SAMPLES;
    CR=(5u<<25)|(2u<<16)|BIT(13)|BIT(11)|BIT(10)|BIT(8)|BIT(6)|1;
    T3(0x0c)=BIT(8);
    T3(0)=1;
}

uint32_t pcm_remaining(void) { return DMA(0x44); }

int pcm_boundary(unsigned playing) {
    uint32_t flags=DMA(0), expected=BIT(20+playing);
    if (flags&(BIT(18)|BIT(19)|(BIT(20+!playing)))) return -1;
    if (!(flags&expected)) return 0;
    DMA(8)=expected;
    return 1;
}

// Compare a direct 2 kHz beep with a 1 kHz square wave through the PCM path.
void pcm_test(void) {
    pcm_stop();
    REG(0x40023840u)|=BIT(1)|BIT(2);
    (void)REG(0x40023840u);
    T4(0x28)=47;
    T4(0x2c)=499;
    T4(0x1c)=(6u<<4)|BIT(3);
    T4(0x3c)=55;
    T4(0x14)=1;
    pcm_mute(false);
    T4(0)=1;
    uint32_t t=TICK;
    while (TICK-t<90) {}
    pcm_stop();
    for (unsigned i=0;i<SAMPLES;i++) samples[0][i]=(i&8)?450:0;
    while (TICK-t<190) {}
    pcm_start();
    pcm_mute(false);
    t=TICK;
    while (TICK-t<100) {}
    pcm_stop();
}
