#include "io.h"
#include "sound.h"

// MeowBit BUZZ = PB8, AF2 = TIM4_CH3. TIM2 continues to time the game.
// One pending bit per effect avoids a backlog when SPI spans several steps.
#define TIM4_REG(offset) REG(0x40000800u+(offset))
// Short pitch sweeps: duration (ms), initial Hz, change in Hz/ms,
// duty percentage and optional alternating pitch offset.
typedef struct { int ms,hz,slope,duty,roughness; } Sweep;
static const Sweep effects[]={
    [SFX_FIRE]   ={ 26,2450,-52, 6,  0},
    [SFX_HIT]    ={ 56, 900,-11,11,130},
    [SFX_APPLE]  ={ 75, 910, 18, 9,  0},
    [SFX_ROTATE] ={ 18,1350, 12, 5,  0},
    [SFX_LAND]   ={ 38, 620,-10, 9,  0},
    [SFX_CLEAR]  ={125, 800, 13, 9,  0},
    [SFX_STAR]   ={115,2200,-15, 8,160},
    [SFX_GO]     ={ 85,1800,  0,10,  0},
    [SFX_SUCCESS]={ 90, 850,  9, 8,  0},
    [SFX_EARLY]  ={135, 540, -2,10,110},
    [SFX_SLOW]   ={175, 970, -4, 9,  0},
    [SFX_LOST]   ={175, 950, -4,10, 55},
    [SFX_WON]    ={200, 660,  8, 9,  0},
};
// This setting survives game changes, not power cycles. The menu only
// changes it while the game timer is off.
static bool muted;
#ifdef ARCADE
bool sound_muted(void) { return muted; }
void sound_toggle(void) { muted=!muted; }
#endif

static unsigned pending_sfx;
static const Sweep *active_sfx;
static uint32_t sound_start,sound_step;

static void stop_pwm(void) {
    TIM4_REG(0x00)=0;
    TIM4_REG(0x3c)=0;       // CCR3 = 0 keeps the speaker low
    TIM4_REG(0x14)=1;       // load buffered values immediately
}

void silence(void) {
    pending_sfx=0;
    active_sfx=0;
    if (!muted) stop_pwm();
}

void sound_init(void) {
    if (muted) {
        output(GPIOB,8,false);
        return;
    }
    REG(0x40023840u)|=BIT(2);
    (void)REG(0x40023840u);
    REG(0x40023820u)|=BIT(2);
    REG(0x40023820u)&=~BIT(2);
    TIM4_REG(0x28)=15;      // 16 MHz / 16 = 1 MHz
    TIM4_REG(0x1c)=(6u<<4)|BIT(3); // PWM mode 1, preload CCR3
    silence();
    TIM4_REG(0x20)=BIT(8);  // enable channel 3
    REG(GPIOB+0x24)=(REG(GPIOB+0x24)&~15u)|2u;
    REG(GPIOB)=(REG(GPIOB)&~(3u<<16))|(2u<<16);
}

void sound_shutdown(void) {
    silence();
    output(GPIOB,8,false);
    REG(0x40023840u)&=~BIT(2);
}

void sound_play(enum Effect effect) {
    if (!muted) pending_sfx|=BIT(effect);
}

// Called during LCD transfers as well as between frames. Never wait for a tone.
void sound_poll(uint32_t now) {
    if (!active_sfx) {
        if (!pending_sfx) return;
        unsigned id=31u-__builtin_clz(pending_sfx);
        active_sfx=&effects[id];
        pending_sfx&=~BIT(id);
        sound_start=now;
        sound_step=0;
    }
    uint32_t ms=now-sound_start;
    unsigned duration=active_sfx->ms;
    if (ms>=duration) {
        if (TIM4_REG(0x00)&1) stop_pwm();
        if (ms>=duration+5) active_sfx=0;
        return;
    }
    if (ms<sound_step) return;
    int hz=active_sfx->hz+active_sfx->slope*(int)ms;
    if (ms&4) hz+=active_sfx->roughness;
    unsigned period=1000000u/hz;
    TIM4_REG(0x2c)=period-1;
    TIM4_REG(0x3c)=period*active_sfx->duty/100;
    if (!sound_step) {
        TIM4_REG(0x14)=1;
        TIM4_REG(0x00)=BIT(7)|1; // buffer period changes until the next cycle
    }
    sound_step=ms+3;
}
