#ifdef ARCADE
#define LCD_CONTINUOUS_WRITE
#endif
static void poll_paw(void);
#define SCREEN_POLL poll_paw
#include "board.h"

#ifdef ARCADE
#include "font.h"
#endif
// Remember B even if the whole tap occurs during a display transfer.
static bool back;
static void poll_paw(void) {
    update_poll();
    sound_poll(TICK);
#ifdef ARCADE
    if (!(REG(GPIOC+16)&BIT(3))) back=true;
#endif
}
static bool paw_exit(void) {
    poll_paw();
    return back;
}

// Three columns per glyph, five bits per column.
static const uint8_t glyph[91][3] = {
    ['A']={30,5,30}, ['E']={31,21,17}, ['G']={31,17,29},
    ['I']={17,31,17}, ['L']={31,16,16}, ['N']={31,2,31},
    ['O']={31,17,31}, ['P']={31,5,7}, ['R']={31,5,27},
    ['S']={23,21,29}, ['T']={1,31,1}, ['W']={31,8,31},
    ['Y']={3,28,3}, ['!']={0,23,0},
    ['0']={31,17,31}, ['1']={18,31,16}, ['2']={29,21,23},
    ['3']={17,21,31}, ['4']={7,4,31}, ['5']={23,21,29},
    ['6']={31,21,29}, ['7']={1,1,31}, ['8']={31,21,31}, ['9']={23,21,31}
};
static void text(const char *s,int y,int size,uint16_t color) {
    int n=0;
    while (s[n]) ++n;
    int x=80-(4*n-1)*size/2;
    while (*s) {
        const uint8_t *g=glyph[(unsigned char)*s++];
        for (int i=0; i<3; ++i)
            for (int j=0; j<5; ++j)
                if (g[i]&BIT(j)) rect(x+i*size,y+j*size,size,size,color);
        x+=4*size;
    }
}
static void face(uint16_t color) {
    for(int i=0;i<14;i++) {
        rect(48,25+i,i+1,1,color);
        rect(111-i,25+i,i+1,1,color);
    }
    rect(48,39,64,33,color);
    for(int x=61;x<=93;x+=32) {
        rect(x,45,6,11,INK);
        rect(x,45,3,3,WHITE);
    }
    rect(77,56,6,4,INK);
    for (int y=60;y<=65;y+=5) {
        rect(35,y,18,2,WHITE);
        rect(107,y,18,2,WHITE);
    }
}
static void card(const char *title,uint16_t color,unsigned streak) {
    face(color);
    for (unsigned i=0;i<5;i++) rect(23+24*i,10,18,6,i<streak?GOLD:0x3188);
    rect(8,80,144,34,color);
    text(title,90,3,INK);
#ifdef ARCADE
    center(117,"B MENU",1,WHITE);
#endif
    present();
}
static bool rest(uint32_t ms) {
    uint32_t start=TICK;
    while (TICK-start<ms) {
        if (paw_exit()) return true;
    }
    return false;
}

#ifdef ARCADE
void play_paw(void) {
    back=false;
#else
void reset(void) {
    board_init();
    output(GPIOB,4,true);
    output(GPIOB,5,true);
    button(GPIOA,5);
    init_screen();
    update_init();
    sound_init();
#endif
    rect(0,0,WIDTH,HEIGHT,INK);
    rect(0,0,WIDTH,1,WHITE);
    rect(0,HEIGHT-1,WIDTH,1,WHITE);
    rect(0,0,1,HEIGHT,WHITE);
    rect(WIDTH-1,0,1,HEIGHT,WHITE);
    unsigned streak=0, rng=0x42b179u;
    for (;;) {
        card("PRESS A",SKY,streak);
        while (pressed()) { if (paw_exit()) return; }
        while (!pressed()) {
            update_key(!(REG(GPIOA+16)&BIT(5)));
            if (paw_exit()) return;
#ifndef ARCADE
            // Retry panel initialization without power cycling the board.
            if (!(REG(GPIOC+16) & BIT(3))) {
                init_screen();
                present();
                while (!(REG(GPIOC+16) & BIT(3))) update_poll();
            }
#endif
            bool blink=(TICK/500)&1;
            led(blink,blink);
        }
        update_key(false);
        led(true,false);
        card("WAIT",RED,streak);
        while (pressed()) { if (paw_exit()) return; }
        if (rest(30)) return;
        rng=(rng ^ TICK)*1664525u+1013904223u;
        uint32_t delay=1100+rng%2600, t=TICK;
        while (!pressed() && TICK-t<delay) { if (paw_exit()) return; }
        bool early=pressed(), success=false;
        if(!early) {
            card("GO!",GREEN,streak);
            early=pressed();
        }
        if(!early) {
            led(false,true);
            // Start the cue only once GO is visible and the response counts.
            t=TICK;
            sound_play(SFX_GO);
            sound_poll(t);
            uint32_t limit=900-100*streak;
            while (!pressed() && TICK-t<limit) { if (paw_exit()) return; }
            uint32_t ms=TICK-t;
            success=ms<limit;
            if(success) {
                char score[]={'0'+ms/100,'0'+ms/10%10,'0'+ms%10,0};
#ifdef ARCADE
                label(14,117,score,1,GOLD);
#else
                rect(55,116,50,10,INK);
                text(score,116,2,WHITE);
#endif
            }
        }
        led(false,false);
        silence();
        if(success) {
            streak++;
            sound_play(streak==5?SFX_WON:SFX_SUCCESS);
            card(streak==5?"WIN!":"YES!",GREEN,streak);
        } else {
            streak=0;
            sound_play(early?SFX_EARLY:SFX_SLOW);
            card(early?"EARLY":"SLOW",RED,0);
        }
        for(unsigned i=0;i<(success?streak:3);i++) {
            led(!success,success); if (rest(145)) return;
            led(false,false); if (rest(115)) return;
        }
        if(streak==5) {
            for(int i=0;i<10;i++) { led(i%2,1-i%2); if (rest(95)) return; }
            streak=0;
        }
        if (rest(650)) return;
#ifdef ARCADE
        rect(14,117,17,7,INK);
#else
        rect(55,116,50,10,INK);
#endif
    }
}
