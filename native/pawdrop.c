// Paw Drop: short clusters and five-cell shapes, with a star every four rows.
static void sample(void);
#define SCREEN_POLL sample
#define LCD_CONTINUOUS_WRITE
#include "board.h"
#include "font.h"

enum { W=11, H=15, STAR=8 };
enum { TITLE, PLAY, PAUSED, OVER };
enum { LEFT, RIGHT, DOWN, UP, A, B };
enum { NIGHT=0x1087, DEEP=0x0844, SLATE=0x21ad, RIM=0x4a75, AQUA=0x3f78,
       PEACH=0xfc70, SUN=0xff0a, PINK=0xfa77, LILAC=0xb47f, LIME=0xbfa9 };
static const uint16_t colors[]={DEEP,AQUA,PEACH,LILAC,SKY,LIME,PINK,0x7dff,SUN};

// Rows of bits, leftmost cell in bit zero. All rotations stay top-left aligned.
typedef struct { uint8_t row[3], w,h; } Shape;
static const Shape shapes[]={
    {{0},0,0}, {{3},2,1}, {{7},3,1}, {{1,3},2,2},
    {{5,7},3,2}, {{1,1,7},3,3}, {{3,6,4},3,3}, {{3,7},3,2},
    {{1},1,1}
};
static uint8_t pile[H][W];
static Shape piece;
static int px,py;
static unsigned mode,kind,next,score,best,rows,stars;
static uint32_t rng,fall,repeat,landed;
static bool resting;
static uint32_t held,edges,changed[6];

static void sample(void) {
    update_poll();
    uint32_t a=~REG(GPIOA+16), b=~REG(GPIOB+16), c=~REG(GPIOC+16);
    unsigned keys=((a>>7)&1)|(((b>>2)&1)<<RIGHT)|(((a>>5)&1)<<DOWN)
        |(((a>>6)&1)<<UP)|(((b>>9)&1)<<A)|(((c>>3)&1)<<B);
    uint32_t t=TICK;
    sound_poll(t);
    for (unsigned k=0;k<6;k++) {
        if ((keys & ~held & BIT(k)) && t-changed[k]>=38) {
            edges|=BIT(k);
            changed[k]=t;
        }
    }
    held=keys;
    update_key(mode==TITLE && (keys&BIT(DOWN)));
}

static bool fits(Shape p,int x,int y) {
    if (x<0 || y<0 || x+p.w>W || y+p.h>H) return false;
    for (int j=0;j<p.h;j++)
        for (int i=0;i<p.w;i++)
            if ((p.row[j]&BIT(i)) && pile[y+j][x+i]) return false;
    return true;
}

static bool rotate(void) {
    Shape r={{0},piece.h,piece.w};
    for (int j=0;j<piece.h;j++)
        for (int i=0;i<piece.w;i++)
            if (piece.row[j]&BIT(i)) r.row[i]|=BIT(piece.h-1-j);
    static const int8_t shifts[]={0,-1,1,-2,2};
    for (int lift=0;lift<=1;lift++)
        for (unsigned k=0;k<sizeof shifts;k++) {
            int x=px+shifts[k];
            if (!fits(r,x,py-lift)) continue;
            piece=r; px=x; py-=lift;
            return true;
        }
    return false;
}

static unsigned pick(void) {
    // Favor small pieces so that narrow gaps are recoverable.
    static const uint8_t bag[]={1,1,2,2,3,3,3,4,5,6,7};
    rng=rng*1664525u+1013904223u;
    return bag[(rng>>16)%sizeof bag];
}

static void spawn(uint32_t now) {
    kind=next;
    piece=shapes[kind];
    px=(W-piece.w)/2;
    py=0;
    if (stars) { next=STAR; stars--; }
    else next=pick();
    fall=repeat=now;
    resting=false;
    if (!fits(piece,px,py)) mode=OVER;
}

static void start(uint32_t now) {
    silence();
    for (int j=0;j<H;j++)
        for (int i=0;i<W;i++) pile[j][i]=0;
    mode=PLAY;
    rows=score=stars=0;
    next=3;
    rng=now^0x8ec58d31u;
    spawn(now);
}

static int bottom(void) {
    int y=py;
    while (fits(piece,px,y+1)) y++;
    return y;
}

static unsigned clear_rows(void) {
    int dst=H-1;
    for (int j=H-1;j>=0;j--) {
        int i=0;
        while (i<W && pile[j][i]) i++;
        if (i==W) continue;
        for (i=0;i<W;i++) pile[dst][i]=pile[j][i];
        dst--;
    }
    unsigned n=dst+1;
    while (dst>=0) {
        for (int i=0;i<W;i++) pile[dst][i]=0;
        dst--;
    }
    return n;
}

static void settle(uint32_t now) {
    if (kind==STAR) {
        // Clear a pocket around the landing point, including two rows below.
        for (int j=py;j<py+3 && j<H;j++)
            for (int i=px-1;i<=px+1;i++)
                if (i>=0 && i<W && pile[j][i]) {
                    pile[j][i]=0;
                    score+=5;
                }
    } else {
        for (int j=0;j<piece.h;j++)
            for (int i=0;i<piece.w;i++)
                if (piece.row[j]&BIT(i)) pile[py+j][px+i]=kind;
    }
    unsigned n=clear_rows();
    stars+=((rows%4)+n)/4;
    rows+=n;
    score+=1+100*n*n;
    if (score>best) best=score;
    enum Effect effect=n?SFX_CLEAR:(kind==STAR?SFX_STAR:SFX_LAND);
    spawn(now);
    sound_play(mode==OVER?SFX_LOST:effect);
}

static unsigned speed(void) { return rows>=28?8:1+rows/4; }

static bool advance(uint32_t now,unsigned hit) {
    if (mode==TITLE || mode==OVER) {
        if (hit&BIT(A)) { start(now); return true; }
#ifndef ARCADE
        if (mode==TITLE && (hit&BIT(B))) { init_screen(); return true; }
#endif
        return false;
    }
    if (hit&BIT(B)) {
        silence();
        mode=mode==PLAY?PAUSED:PLAY;
        fall=landed=repeat=now;
        return true;
    }
    if (mode!=PLAY) return false;
    bool dirty=false;
    int dx=!!(hit&BIT(RIGHT))-!!(hit&BIT(LEFT));
    if (dx) repeat=now+240;
    else if ((int32_t)(now-repeat)>=0) {
        dx=!!(held&BIT(RIGHT))-!!(held&BIT(LEFT));
        repeat=now+105;
    }
    if (dx && fits(piece,px+dx,py)) { px+=dx; dirty=true; }
    if ((hit&BIT(A)) && rotate()) {
        dirty=true;
        if (!(hit&BIT(UP))) sound_play(SFX_ROTATE);
    }
    if (hit&BIT(UP)) {
        py=bottom();
        settle(now);
        return true;
    }
    unsigned period=(held&BIT(DOWN))?95:770-70*speed();
    if ((hit&BIT(DOWN)) || now-fall>=period) {
        fall=now;
        if (fits(piece,px,py+1)) { py++; dirty=true; resting=false; }
    }
    if (fits(piece,px,py+1)) resting=false;
    else if (!resting) { landed=now; resting=true; }
    else if (now-landed>=380) { settle(now); return true; }
    return dirty;
}

static void digits(int x,int y,unsigned n,int count,uint16_t c) {
    char s[7];
    s[count]=0;
    for (int j=count-1;j>=0;j--) { s[j]='0'+n%10; n/=10; }
    label(x,y,s,1,c);
}

static void sparkle(int x,int y,uint16_t c) {
    rect(x-2,y,5,1,c); rect(x,y-2,1,5,c);
}

static void tile(int x,int y,unsigned id) {
    uint16_t c=colors[id];
    rect(x+1,y,5,7,c); rect(x,y+1,7,5,c);
    rect(x+1,y+1,3,1,WHITE);
    rect(x+1,y+5,5,1,(c>>1)&0x7bef);
    if (id==STAR) sparkle(x+3,y+3,NIGHT);
}

static void cluster(Shape s,int x,int y,unsigned id) {
    for (int j=0;j<s.h;j++)
        for (int i=0;i<s.w;i++)
            if (s.row[j]&BIT(i)) tile(x+8*i,y+8*j,id);
}

static void kitten(int x,int y,int scale) {
    static const char art[][16]={
        "##           ##",
        "#p#         #p#",
        "#pp#########pp#",
        "#ppp##p#p##ppp#",
        "###############",
        "###..#####..###",
        "###..##p##..###",
        "#pp##w...w##pp#",
        " ###wwwwwww### ",
        "   wwwwwwwww   "
    };
    for (int j=0;j<10;j++)
        for (int i=0;i<15;i++) {
            char a=art[j][i];
            if (a==' ') continue;
            uint16_t color=a=='#'?SUN:(a=='p'?PEACH:(a=='w'?WHITE:NIGHT));
            rect(x+i*scale,y+j*scale,scale,scale,color);
        }
}

static void title(void) {
    for (int j=0;j<8;j++) rect(0,j*16,WIDTH,16,NIGHT+j);
    for (int i=0;i<18;i++) {
        int x=(i*43+17)%154+3, y=(i*31+7)%78+3;
        if ((x<49 || x>110) && (y<43 || y>73)) sparkle(x,y,i%2?LILAC:SKY);
    }
    kitten(58,10,3);
    rect(40,40,81,1,RIM);
    center(51,"PAW DROP",3,DEEP);
    center(48,"PAW DROP",3,AQUA);
    rect(32,82,96,20,DEEP);
    rect(32,80,96,20,SUN);
    center(83,"A START",2,NIGHT);
    for (int i=0;i<20;i++) {
        int h=1+(i*7%5)+(i==0 || i==19);
        if (i>3 && i<16) h=1;
        for (int j=0;j<h;j++) tile(8*i,120-8*j,1+(i+2*j)%7);
    }
#ifdef ARCADE
    label(33,108,"B MENU",1,WHITE);
    digits(88,108,best,6,SKY);
    sparkle(79,111,SUN);
#else
    label(52,108,"BEST",1,SKY);
    digits(82,108,best,6,WHITE);
#endif
}

static void field(void) {
    rect(0,0,WIDTH,HEIGHT,NIGHT);
    rect(3,2,92,124,RIM);
    rect(4,3,90,122,DEEP);
    for (int j=0;j<H;j++)
        for (int i=0;i<W;i++) {
            int x=5+8*i, y=4+8*j;
            if (pile[j][i]) tile(x,y,pile[j][i]);
            else rect(x+3,y+3,1,1,SLATE);
        }
    if (mode==PLAY) {
        int ghost=bottom();
        for (int j=0;j<piece.h;j++)
            for (int i=0;i<piece.w;i++)
                if (piece.row[j]&BIT(i)) {
                    int x=5+8*(px+i),y=4+8*(ghost+j);
                    rect(x,y,7,7,RIM); rect(x+1,y+1,5,5,DEEP);
                    rect(x+2,y+5,3,1,colors[kind]);
                }
        cluster(piece,5+8*px,4+8*py,kind);
    }
    rect(100,4,56,44,SLATE);
    label(108,8,"PREVIEW",1,AQUA);
    Shape s=shapes[next];
    cluster(s,128-4*s.w,32-4*s.h,next);
    label(103,54,"SCORE",1,SKY);
    digits(103,65,score,6,WHITE);
    label(103,79,"ROWS",1,SKY);
    digits(137,79,rows,3,WHITE);
    label(103,90,"SPEED",1,SKY);
    digits(149,90,speed(),1,WHITE);
    for (unsigned i=0;i<4;i++) rect(102+i*11,105,9,4,i<rows%4?SUN:SLATE);
    sparkle(151,107,SUN);
#ifdef ARCADE
    if (mode==PLAY) label(103,116,"B PAUSE",1,LILAC);
#else
    label(103,116,mode==PAUSED?"B RESUME":"B PAUSE",1,LILAC);
#endif
    if (mode!=PLAY) {
#ifdef ARCADE
        rect(7,39,84,55,mode==OVER?PEACH:AQUA);
        rect(9,41,80,51,NIGHT);
        label(mode==OVER?26:14,47,mode==OVER?"OVER":"PAUSED",2,WHITE);
        label(26,68,mode==OVER?"A RETRY":"B RESUME",1,WHITE);
        label(32,80,mode==OVER?"B MENU":"A MENU",1,SUN);
#else
        rect(7,44,84,40,mode==OVER?PEACH:AQUA);
        rect(9,46,80,36,NIGHT);
        label(mode==OVER?26:14,51,mode==OVER?"OVER":"PAUSED",2,WHITE);
        label(26,69,mode==OVER?"A RETRY":"B RESUME",1,SUN);
#endif
    }
}

static void draw(void) {
    if (mode==TITLE) title();
    else field();
    led(mode==OVER,mode==PLAY && kind==STAR);
    present();
}

#ifdef ARCADE
void play_drop(void) {
#else
void reset(void) {
    board_init();
    button(GPIOA,5); button(GPIOA,6); button(GPIOA,7); button(GPIOB,2);
    output(GPIOB,4,false); output(GPIOB,5,false);
    init_screen();
    update_init();
    sound_init();
#endif
    mode=TITLE;
    sample();
    edges=0;
    draw();
    for (;;) {
        sample();
        if (leave_game()) return;
        unsigned hit=edges;
        edges=0;
#ifdef ARCADE
        if (mode==PAUSED && (hit&BIT(A))) return;
        if ((mode==TITLE || mode==OVER) && (hit&BIT(B))) return;
#endif
        if (advance(TICK,hit)) draw();
    }
}
