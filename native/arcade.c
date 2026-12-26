#define ARCADE_MAIN
#define LCD_CONTINUOUS_WRITE
static void scan_menu(void);
#define SCREEN_POLL scan_menu
#include "board.h"
#include "font.h"

uint16_t frame[WIDTH][HEIGHT];
enum { NAV_PREV=1, NAV_NEXT=2, OPEN=4, REFRESH=8 };
enum { NIGHT=0x1087, CARD=0x21ad, MINT=0x47d7, PINK=0xfc31, SUN=0xff0a };
static const struct {
    const char *name;
    uint16_t color;
    void (*play)(void);
} games[]={
    {"SNAKE", MINT, play_snake},
    {"PAW DROP", SUN, play_drop},
    {"QUICK PAW", SKY, play_paw}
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
        | ((b&BIT(9))?OPEN:0) | ((c&BIT(3))?REFRESH:0);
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
    rect(x,y,22,21,NIGHT);
    if (index==0) {
        rect(x+3,y+6,5,11,MINT); rect(x+3,y+13,12,4,MINT);
        rect(x+11,y+8,5,9,MINT); rect(x+10,y+5,9,7,MINT);
        rect(x+12,y+6,2,2,NIGHT); rect(x+16,y+6,2,2,NIGHT);
        rect(x+3,y+2,4,3,RED); rect(x+5,y+1,2,1,GREEN);
    } else if (index==1) {
        for (int i=0;i<3;i++) {
            rect(x+3+6*i,y+13,5,5,i==1?PINK:SKY);
            rect(x+4+6*i,y+14,2,1,WHITE);
        }
        rect(x+3,y+7,5,5,SKY); rect(x+9,y+5,5,5,SUN);
        rect(x+15,y+5,5,5,SUN); rect(x+15,y+1,5,3,SUN);
    } else {
        rect(x+3,y+8,16,10,SKY);
        for (int i=0;i<5;i++) {
            rect(x+3,y+3+i,1+i,1,SKY);
            rect(x+18-i,y+3+i,1+i,1,SKY);
        }
        rect(x+6,y+10,2,4,NIGHT); rect(x+14,y+10,2,4,NIGHT);
        rect(x+10,y+14,2,1,NIGHT);
        rect(x+1,y+15,4,1,WHITE); rect(x+17,y+15,4,1,WHITE);
    }
}

static void menu(void) {
    rect(0,0,WIDTH,HEIGHT,NIGHT);
    center(6,"MEOW ARCADE",2,WHITE);
    for (unsigned i=0;i<COUNT;i++) {
        int y=26+i*28;
        bool active=selected==i;
        uint16_t c=active?games[i].color:CARD;
        rect(6,y+2,148,21,c); rect(8,y,144,25,c);
        icon(10,y+2,i);
        label(41,y+9,games[i].name,1,active?NIGHT:WHITE);
        if (active) {
            rect(117,y+5,30,15,NIGHT);
            label(123,y+9,"A",1,c);
            for(int j=0;j<5;j++) rect(135+j,y+8+j,1,9-j*2,c);
        }
    }
    center(115,"HOLD B   MENU",1,SKY);
    for (int i=0;i<4;i++) rect(83+i,115+i,1,7-2*i,SKY);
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
            games[selected].play();
            led(false,false);
            // Show the menu before waiting for B to be released.
            previous=keys();
            menu();
            release_keys();
            continue;
        } else if (hit&REFRESH) init_screen();
        menu();
    }
}
