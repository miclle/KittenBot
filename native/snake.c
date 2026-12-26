// Meowbit Snake. One cell fits in a byte, including the final free cell.
static void sample_buttons(void);
#define SCREEN_POLL sample_buttons
#define LCD_CONTINUOUS_WRITE
#include "board.h"

enum { COLS=19, ROWS=13, CELLS=COLS*ROWS, INITIAL=4 };
enum { RIGHT, DOWN, LEFT, UP, KEY_A, KEY_B };
enum { TITLE, PLAY, PAUSE, LOST, WON };
enum { NIGHT=0x0885, FIELD=0x10e7, TILE=0x1108, EDGE=0x2430,
       LIME=0xaff0, MINT=0x37d1, TEAL=0x1d50, BERRY=0xfa48, PEACH=0xff4c };

static uint8_t body[CELLS], turns[2], food;
static unsigned length, direction, queued, state, best;
static uint32_t seed, previous, actions, changed[6];

static void turn(unsigned d) {
    unsigned last=queued?turns[queued-1]:direction;
    // Only perpendicular turns are legal, even within a two-turn buffer.
    if (queued<2 && ((last^d)&1)) turns[queued++]=d;
}

static uint32_t buttons(void) {
    uint32_t a=~REG(GPIOA+16), b=~REG(GPIOB+16), c=~REG(GPIOC+16);
    return ((b>>2)&1) | (((a>>5)&1)<<DOWN) | (((a>>7)&1)<<LEFT)
        | (((a>>6)&1)<<UP) | (((b>>9)&1)<<KEY_A) | (((c>>3)&1)<<KEY_B);
}

static void sample_buttons(void) {
    update_poll();
    uint32_t current=buttons(), edges=current & ~previous, now=TICK;
    sound_poll(now);
    update_key(state==TITLE && (current & BIT(DOWN)));
    previous=current;
    for (unsigned i=0;i<6;i++) {
        if (!(edges&BIT(i)) || now-changed[i]<35) continue;
        changed[i]=now;
        if (i>=KEY_A) actions|=BIT(i);
        else if (state==PLAY) turn(i);
    }
}

static bool occupied(unsigned pos, unsigned count) {
    for (unsigned i=0;i<count;i++) if (body[i]==pos) return true;
    return false;
}

static void place_food(void) {
    seed=seed*1664525u+1013904223u;
    unsigned skip=(seed>>8)%(CELLS-length);
    for (unsigned i=0;i<CELLS;i++) {
        if (!occupied(i,length) && skip--==0) {
            food=i;
            return;
        }
    }
}

static void start(uint32_t now) {
    silence();
    length=INITIAL;
    for (unsigned i=0;i<length;i++) body[i]=6*COLS+6-i;
    food=6*COLS+11;
    seed=now^0x751c1u;
    direction=RIGHT;
    queued=0;
    state=PLAY;
}

static void step(void) {
    if (queued) {
        direction=turns[0];
        if (--queued) turns[0]=turns[1];
    }
    int x=body[0]%COLS, y=body[0]/COLS;
    x+=(direction==RIGHT)-(direction==LEFT);
    y+=(direction==DOWN)-(direction==UP);
    if (x<0 || y<0 || x>=COLS || y>=ROWS) {
        sound_play(SFX_LOST);
        state=LOST;
        return;
    }
    unsigned next=y*COLS+x;
    bool eat=next==food;
    // Moving onto the old tail is legal when it moves away on this tick.
    if (occupied(next,length-!eat)) {
        sound_play(SFX_LOST);
        state=LOST;
        return;
    }
    if (eat) length++;
    for (unsigned i=length-1;i>0;i--) body[i]=body[i-1];
    body[0]=next;
    if (eat) {
        if (length-INITIAL>best) best=length-INITIAL;
        sound_play(length==CELLS?SFX_WON:SFX_APPLE);
        if (length==CELLS) state=WON;
        else place_food();
    }
}

static unsigned interval(void) {
    unsigned score=length-INITIAL;
    return score>=20?165:345-score*9;
}

#include "font.h"
static void number(int x,unsigned n) {
    char str[]={'0'+n/100,'0'+n/10%10,'0'+n%10,0};
    label(x,5,str,1,WHITE);
}
static void apple(int x,int y,int s) {
    rect(x+s,y+2*s,5*s,5*s,BERRY);
    rect(x,y+3*s,7*s,3*s,BERRY);
    rect(x+2*s,y+3*s,s,s,WHITE);
    rect(x+3*s,y+s,2*s,s,LIME);
    rect(x+4*s,y,2*s,s,LIME);
}
static void head(int x,int y,int s,unsigned dir) {
    rect(x+s,y,6*s,8*s,LIME);
    rect(x,y+s,8*s,6*s,LIME);
    for (int side=1;side<6;side+=4) {
        int f=(dir==LEFT || dir==UP)?1:5;
        int u=(dir&1)?side:f, v=(dir&1)?f:side;
        rect(x+u*s,y+v*s,2*s,2*s,NIGHT);
    }
}
static void segment(int x,int y,int s,uint16_t color) {
    rect(x,y+s,7*s,5*s,color);
    rect(x+s,y,5*s,7*s,color);
    rect(x+s,y+s,3*s,s,LIME);
}
static void stage(void) {
    rect(0,0,WIDTH,HEIGHT,NIGHT);
    rect(3,19,154,106,EDGE);
    for (int y=0;y<ROWS;y++)
        for (int x=0;x<COLS;x++)
            rect(4+x*8,20+y*8,8,8,((x+y)&1)?TILE:FIELD);
}
static void title(void) {
    rect(0,0,WIDTH,HEIGHT,NIGHT);
    for(int i=0;i<6;i++) {
        rect(7+i*5,9,3,2,MINT);
        rect(150-i*5,9,3,2,MINT);
    }
    center(7,"MEOWBIT",1,SKY);
    center(25,"SNAKE",4,TEAL);
    center(22,"SNAKE",4,LIME);
    for (int i=0;i<7;i++) {
        int x=12+(i-(i>=3)-(i>=6))*16;
        int y=i<3?62:(i<6?78:62);
        segment(x,y,2,i%2?TEAL:MINT);
    }
    head(92,61,2,RIGHT);
    rect(108,68,7,2,BERRY);
    apple(126,60,2);
#ifdef ARCADE
    rect(8,101,96,21,MINT);
    label(15,105,"A START",2,NIGHT);
    label(114,108,"B MENU",1,WHITE);
#else
    rect(23,101,114,21,MINT);
    center(105,"A START",2,NIGHT);
#endif
}
static void draw(void) {
    if(state==TITLE) {
        title();
    } else {
        stage();
        apple(6,4,1);
        number(18,length-INITIAL);
#ifdef ARCADE
        label(49,5,"B PAUSE",1,LIME);
#else
        label(66,5,"SNAKE",1,LIME);
#endif
        label(108,5,"BEST",1,PEACH);
        number(137,best);
        if (state!=WON) apple(4+food%COLS*8,20+food/COLS*8,1);
        for(unsigned i=length-1;i>0;i--) {
            int x=4+body[i]%COLS*8,y=20+body[i]/COLS*8;
            segment(x,y,1,i%2?MINT:TEAL);
        }
        head(4+body[0]%COLS*8,20+body[0]/COLS*8,1,direction);
        if (state!=PLAY) {
            uint16_t color=state==PAUSE?SKY:(state==WON?LIME:BERRY);
            rect(17,46,126,50,color);
            rect(19,48,122,46,NIGHT);
            center(55,state==PAUSE?"PAUSED":(state==WON?"YOU WIN":"GAME OVER"),2,color);
#ifdef ARCADE
            label(26,79,state==PAUSE?"B RESUME":"A RETRY",1,WHITE);
            label(95,79,state==PAUSE?"A MENU":"B MENU",1,LIME);
#else
            center(79,state==PAUSE?"B RESUME":"A RETRY",1,WHITE);
#endif
        }
    }
    led(state==LOST,state==WON);
    present();
}

#ifdef ARCADE
void play_snake(void) {
#else
void reset(void) {
    board_init();
    button(GPIOA,6); button(GPIOA,5); button(GPIOA,7); button(GPIOB,2);
    output(GPIOB,4,false); output(GPIOB,5,false);
    init_screen();
    update_init();
    sound_init();
#endif
    state=TITLE;
#ifndef ARCADE
    best=0;
#endif
    actions=0;
    previous=buttons();
    for (int i=0;i<6;i++) changed[i]=0;
    draw();
    uint32_t last=TICK;
    for (;;) {
        sample_buttons();
        if (leave_game()) return;
        uint32_t event=actions, now=TICK;
        actions=0;
#ifdef ARCADE
        if (state==PAUSE && (event&BIT(KEY_A))) return;
        if ((state==TITLE || state==LOST || state==WON) && (event&BIT(KEY_B))) return;
#endif
        if ((event&BIT(KEY_A)) && (state==TITLE || state==LOST || state==WON)) {
            start(now);
        } else if ((event&BIT(KEY_B)) && (state==PLAY || state==PAUSE)) {
            silence();
            state=state==PLAY?PAUSE:PLAY;
            queued=0;
#ifndef ARCADE
        } else if ((event&BIT(KEY_B)) && state==TITLE) {
            init_screen();
#endif
        } else if (state==PLAY && now-last>=interval()) {
            step();
        } else {
            continue;
        }
        last=now;
        draw();
    }
}
