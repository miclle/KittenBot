#define ARCADE_MAIN
#define LCD_CONTINUOUS_WRITE
static void scan_menu(void);
#define SCREEN_POLL scan_menu
#include "board.h"
#include "font.h"

uint16_t frame[WIDTH][HEIGHT];
enum { NAV_PREV=1, NAV_NEXT=2, OPEN=4, SOUND_KEY=8 };
enum { NIGHT=0x1087, CARD=0x21ad, MINT=0x47d7, PINK=0xfc31, SUN=0xff0a };
static const struct {
    const char *name;
    uint16_t color;
    void (*play)(void);
} games[]={
    {"SNAKE", MINT, play_snake},
    {"PAW DROP", SUN, play_drop},
    {"QUICK PAW", SKY, play_paw},
    {"SKY ACE", PINK, play_sky},
    {"SD VIDEO", GREEN, play_video}
};
enum { COUNT=sizeof games/sizeof games[0] };
static unsigned selected,previous,pending;
static uint32_t changed[4],b_start;
static bool b_held;

bool leave_game(void) {
    if (REG(GPIOC+16)&BIT(3)) {
        b_held=false;
        return false;
    }
    if (!b_held) {
        b_start=TICK;
        b_held=true;
    }
    return TICK-b_start>=1100;
}

static unsigned keys(void) {
    unsigned a=~REG(GPIOA+16), b=~REG(GPIOB+16), c=~REG(GPIOC+16);
    return ((a&(BIT(6)|BIT(7)))?NAV_PREV:0)
        | (((a&BIT(5)) || (b&BIT(2)))?NAV_NEXT:0)
        | ((b&BIT(9))?OPEN:0) | ((c&BIT(3))?SOUND_KEY:0);
}

static void scan_menu(void) {
    update_poll();
    unsigned down=keys();
    uint32_t now=TICK;
    for (unsigned k=0;k<4;k++) {
        if ((down & ~previous & BIT(k)) && now-changed[k]>=45) {
            pending|=BIT(k);
            changed[k]=now;
        }
    }
    previous=down;
}

// Keep held controls from crossing the boundary in either direction.
static void release_keys(void) {
    uint32_t t=TICK;
    while (TICK-t<35) {
        update_poll();
        if (keys()) t=TICK;
    }
    previous=pending=0;
    b_held=false;
}

static void icon(int x,int y,unsigned index) {
    rect(x,y+2,22,17,NIGHT);
    if (index==0) {
        rect(x+3,y+6,5,11,MINT); rect(x+3,y+13,12,4,MINT);
        rect(x+11,y+8,5,9,MINT); rect(x+10,y+5,9,7,MINT);
        rect(x+12,y+6,2,2,NIGHT); rect(x+16,y+6,2,2,NIGHT);
        rect(x+3,y+2,4,3,RED); rect(x+5,y+2,2,1,GREEN);
    } else if (index==1) {
        for (int i=0;i<3;i++) {
            rect(x+3+6*i,y+13,5,5,i==1?PINK:SKY);
            rect(x+4+6*i,y+14,2,1,WHITE);
        }
        rect(x+3,y+7,5,5,SKY); rect(x+9,y+5,5,5,SUN);
        rect(x+15,y+5,5,5,SUN); rect(x+15,y+2,5,2,SUN);
    } else if (index==2) {
        rect(x+3,y+8,16,10,SKY);
        for (int i=0;i<5;i++) {
            rect(x+3,y+3+i,1+i,1,SKY);
            rect(x+18-i,y+3+i,1+i,1,SKY);
        }
        rect(x+6,y+10,2,4,NIGHT); rect(x+14,y+10,2,4,NIGHT);
        rect(x+10,y+14,2,1,NIGHT);
        rect(x+1,y+15,4,1,WHITE); rect(x+17,y+15,4,1,WHITE);
    } else if (index==3) {
        for (int i=0;i<8;i++) rect(x+10-i,y+5+i,2+2*i,2,PINK);
        rect(x+9,y+2,4,14,WHITE); rect(x+10,y+6,2,4,SKY);
        rect(x+6,y+14,10,2,WHITE); rect(x+10,y+16,2,3,SUN);
    } else {
        rect(x+2,y+4,18,13,GREEN);
        rect(x+4,y+6,14,9,NIGHT);
        for (int i=0;i<5;i++) rect(x+9+i,y+6+i,1,9-2*i,WHITE);
    }
}

static void sound_row(void) {
    bool off=sound_muted();
    uint16_t c=off?PINK:MINT;
    // Button hint, speaker, state text and a slider readable without color.
    rect(13,114,15,11,SKY);
    label(18,116,"B",1,NIGHT);
    rect(36,118,4,4,c);
    for (int i=0;i<4;i++) rect(39+i,118-i,1,4+2*i,c);
    if (off) {
        for (int i=0;i<5;i++) {
            rect(45+i,117+i,1,1,c);
            rect(49-i,117+i,1,1,c);
        }
    } else {
        rect(45,118,1,4,c);
        rect(48,117,1,6,c);
    }
    label(56,116,"SOUND",1,WHITE);
    label(91,116,off?"OFF":"ON",1,c);
    rect(117,115,28,9,c);
    rect(119,114,24,11,c);
    rect(off?119:135,116,8,7,NIGHT);
}

// A tap changes sound on release. A hold keeps the LCD recovery shortcut.
static void menu_b(void) {
    while (keys()&SOUND_KEY) {
        update_poll();
        if (TICK-changed[3]>=1100) {
            prepare_menu_panel(true);
            begin_frame_write();
            release_keys();
            return;
        }
    }
    sound_toggle();
    changed[3]=TICK; // Ignore bounce on release as well as on press.
    previous&=~SOUND_KEY;
}

static void menu(void) {
    rect(0,0,WIDTH,HEIGHT,NIGHT);
    center(2,"MEOW ARCADE",2,WHITE);
    for (unsigned i=0;i<COUNT;i++) {
        int y=16+i*19;
        bool active=selected==i;
        uint16_t c=active?games[i].color:CARD;
        rect(6,y+4,148,13,c); rect(8,y+2,144,17,c);
        icon(10,y,i);
        label(41,y+7,games[i].name,1,active?NIGHT:WHITE);
        if (active) {
            rect(117,y+3,30,15,NIGHT);
            label(123,y+7,"A",1,c);
            for(int j=0;j<5;j++) rect(135+j,y+6+j,1,9-j*2,c);
        }
    }
    sound_row();
    present();
}

void reset(void) {
    board_init();
    button(GPIOA,6); button(GPIOA,5); button(GPIOA,7); button(GPIOB,2);
    output(GPIOB,4,false); output(GPIOB,5,false);
    init_screen();
    update_init();
    previous=keys();
    menu();
    for (;;) {
        scan_menu();
        unsigned hit=pending;
        pending=0;
        if (!hit) continue;
        if (hit&NAV_PREV) selected=(selected+COUNT-1)%COUNT;
        else if (hit&NAV_NEXT) selected=(selected+1)%COUNT;
        else if (hit&OPEN) {
            release_keys();
            if (games[selected].play==play_video) {
                play_video();
                prepare_menu_panel(false);
                begin_frame_write();
            } else {
                sound_init();
                games[selected].play();
                sound_shutdown();
            }
            led(false,false);
            // Show the menu before waiting for B to be released.
            previous=keys();
            menu();
            release_keys();
            continue;
        } else if (hit&SOUND_KEY) menu_b();
        menu();
    }
}
