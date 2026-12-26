// Sky Ace. Fixed 50 ms simulation steps, independent of LCD transfer time.
static void scan_sky(void);
#define SCREEN_POLL scan_sky
#define LCD_CONTINUOUS_WRITE
#include "board.h"
#include "font.h"

enum { LEFT, RIGHT, UP, DOWN, FIRE, BACK };
enum { TITLE, FLY, PAUSED, LOST, WON };
enum { BLUE=0x1cff, MINT=0x47fc, DARK=0x0866, CORAL=0xf9ce, SUN=0xff0a,
       VIOLET=0xab1e, ORANGE=0xfc64, ICE=0xaeff };
enum { N_DRONES=8, N_BOLTS=24, N_SHOTS=18, N_FX=6, STEP_MS=50 };
enum { JET_STEP=4, BOLT_STEP=7, FIRE_INTERVAL=3, SHOT_STEP=2 };
typedef struct { int x,y; } Point;
typedef struct { int x,y,dx; } Bullet;
typedef struct { int x,y,dx,hp,age,type; } Drone;
typedef struct { int x,y,t; } Burst;
static struct {
    unsigned time, wave, age, score, lives, cooldown, shield, power, kills;
    Point jet,crate;
    Drone drones[N_DRONES];
    Bullet bolts[N_BOLTS],shots[N_SHOTS];
    Burst fx[N_FX];
    int boss_x,boss_hp;
} sky;
static unsigned scene,record,held,edges;
static uint32_t changed[6];

static void scan_sky(void) {
    update_poll();
    unsigned a=~REG(GPIOA+16),b=~REG(GPIOB+16),c=~REG(GPIOC+16);
    unsigned keys=((a>>7)&1)|(((b>>2)&1)<<RIGHT)|(((a>>6)&1)<<UP)
        |(((a>>5)&1)<<DOWN)|(((b>>9)&1)<<FIRE)|(((c>>3)&1)<<BACK);
    uint32_t now=TICK;
    sound_poll(now);
    for (int k=0;k<6;k++) {
        if ((keys & ~held & BIT(k)) && now-changed[k]>=35) {
            edges|=BIT(k);
            changed[k]=now;
        }
    }
    held=keys;
    update_key(scene==TITLE && (held&BIT(DOWN)));
}

static int clamp(int n,int lo,int hi) { return n<lo?lo:(n>hi?hi:n); }
static bool near(int a,int b,int r) { return a-b<=r && b-a<=r; }
static void burst(int x,int y) {
    for (int i=0;i<N_FX;i++) if (!sky.fx[i].t) {
        sky.fx[i]=(Burst){x,y,6};
        return;
    }
}
static void hurt(void) {
    if (sky.shield) return;
    sky.shield=40;
    burst(sky.jet.x,sky.jet.y);
    if (!--sky.lives) scene=LOST;
}
static void fire(Bullet *pool,int count,int x,int y,int dx) {
    for (int i=0;i<count;i++) if (!pool[i].y) {
        pool[i]=(Bullet){x,y,dx};
        if (pool==sky.bolts) sound_play(SFX_FIRE);
        return;
    }
}

static void launch(void) {
    static const int lanes[]={80,42,118,59,101,22,138,80,46,110};
    unsigned n=sky.age/(23-3*sky.wave);
    int x=lanes[(n+3*(sky.wave-1))%10];
    int type=(n+sky.wave-1)%3;
    for (int i=0;i<N_DRONES;i++) if (!sky.drones[i].hp) {
        sky.drones[i]=(Drone){x,17,x<80?1:-1,type==2?2:1,0,type};
        return;
    }
}

static void enemies(void) {
    if (sky.wave<=3) {
        unsigned gap=23-3*sky.wave;
        if (sky.age<10*gap && sky.age%gap==0) launch();
        bool active=false;
        for (int i=0;i<N_DRONES;i++) {
            Drone *d=&sky.drones[i];
            if (!d->hp) continue;
            d->age++;
            d->y+=1+(sky.wave==3 && d->age%3==0);
            if (d->y>124) { d->hp=0; continue; }
            active=true;
            if (d->type==1) {
                if (d->age%28==0) d->dx=-d->dx;
                d->x+=d->dx;
                if (d->x<10 || d->x>149) d->dx=-d->dx;
            }
            if (d->age==19 || (d->type==2 && d->age==38)) {
                int dx=clamp((sky.jet.x-d->x)/22,-1,1);
                fire(sky.shots,N_SHOTS,d->x,d->y+5,dx);
            }
            if (near(sky.jet.x,d->x,9) && near(sky.jet.y,d->y,8)) {
                burst(d->x,d->y);
                d->hp=0;
                hurt();
            }
        }
        if (!active && sky.age>=10*gap) {
            if (sky.lives<3) sky.lives++;
            sky.wave++;
            sky.age=0;
            if (sky.wave==4) { sky.boss_hp=32; sky.boss_x=80; }
            return;
        }
    } else {
        // A triangular sweep, with staggered three-way volleys.
        int t=sky.age%212;
        sky.boss_x=t<53?80+t:(t<159?186-t:t-132);
        if (sky.age%21==12)
            for (int dx=-1;dx<=1;dx++)
                fire(sky.shots,N_SHOTS,sky.boss_x+9*dx,40,dx);
    }
    sky.age++;
}

static void projectiles(void) {
    for (int i=0;i<N_SHOTS;i++) {
        Bullet *b=&sky.shots[i];
        if (!b->y) continue;
        b->x+=b->dx; b->y+=SHOT_STEP;
        if (b->y>126 || b->x<1 || b->x>158) { b->y=0; continue; }
        // Enemy shot has moved, player bolt has not. Test their swept
        // vertical paths so faster bolts still intercept between ticks.
        for (int j=0;j<N_BOLTS;j++) {
            Bullet *bolt=&sky.bolts[j];
            if (bolt->y && near(bolt->x,b->x,3) &&
                bolt->y>=b->y-SHOT_STEP && bolt->y<=b->y+BOLT_STEP) {
                burst(b->x,b->y);
                bolt->y=b->y=0;
                break;
            }
        }
        if (b->y && near(sky.jet.x,b->x,4) && near(sky.jet.y,b->y,5)) {
            b->y=0;
            hurt();
        }
    }
    if (scene==LOST) return;
    for (int i=0;i<N_BOLTS;i++) {
        Bullet *b=&sky.bolts[i];
        if (!b->y) continue;
        b->x+=b->dx; b->y-=BOLT_STEP;
        if (b->y<13 || b->x<1 || b->x>158) { b->y=0; continue; }
        if (sky.boss_hp && near(b->x,sky.boss_x,18) && near(b->y,29,10)) {
            burst(b->x,b->y);
            b->y=0;
            sound_play(SFX_HIT);
            if (!--sky.boss_hp) {
                sky.score+=1000;
                scene=WON;
                return;
            }
            continue;
        }
        for (int j=0;j<N_DRONES;j++) {
            Drone *d=&sky.drones[j];
            if (!d->hp || !near(b->x,d->x,7) || !near(b->y,d->y,6)) continue;
            b->y=0;
            sound_play(SFX_HIT);
            if (!--d->hp) {
                burst(d->x,d->y);
                sky.score+=100+50*d->type;
                if (++sky.kills%4==0) sky.crate=(Point){d->x,d->y};
            }
            break;
        }
    }
}

static void simulate(unsigned keys) {
    sky.time++;
    if (sky.shield) sky.shield--;
    if (sky.power) sky.power--;
    if (sky.cooldown) sky.cooldown--;
    for (int i=0;i<N_FX;i++) if (sky.fx[i].t) sky.fx[i].t--;
    Point *p=&sky.jet;
    p->x=clamp(p->x+JET_STEP*(!!(keys&BIT(RIGHT))-!!(keys&BIT(LEFT))),9,150);
    p->y=clamp(p->y+JET_STEP*(!!(keys&BIT(DOWN))-!!(keys&BIT(UP))),50,117);
    if ((keys&BIT(FIRE)) && !sky.cooldown) {
        fire(sky.bolts,N_BOLTS,p->x,p->y-6,0);
        if (sky.power) {
            fire(sky.bolts,N_BOLTS,p->x-4,p->y-3,-1);
            fire(sky.bolts,N_BOLTS,p->x+4,p->y-3,1);
        }
        sky.cooldown=FIRE_INTERVAL;
    }
    if (sky.crate.y) {
        sky.crate.y++;
        if (near(p->x,sky.crate.x,12) && near(p->y,sky.crate.y,10)) {
            sky.power=140;
            sky.crate.y=0;
        } else if (sky.crate.y>122) sky.crate.y=0;
    }
    enemies();
    projectiles();
    if (sky.score>record) record=sky.score;
}

static void begin_flight(void) {
    sky=(__typeof__(sky)){.jet={80,107},.lives=3,.wave=1};
    scene=FLY;
    simulate(BIT(FIRE));
}

// Moving effects can cross the edges. Keep the shared framebuffer bounded.
static void box(int x,int y,int w,int h,uint16_t c) {
    int l=clamp(x,0,WIDTH), r=clamp(x+w,0,WIDTH);
    int t=clamp(y,0,HEIGHT), b=clamp(y+h,0,HEIGHT);
    if (l<r && t<b) rect(l,t,r-l,b-t,c);
}

static void digits(int x,int y,unsigned n,uint16_t c) {
    char s[6]={0};
    for (int i=4;i>=0;i--) { s[i]='0'+n%10; n/=10; }
    label(x,y,s,1,c);
}

static void skyfield(unsigned t) {
    static const uint16_t bands[]={0x0845,0x1089,0x18ab,0x190d,0x212e,0x294f,0x3190,0x39b1};
    for (int i=0;i<8;i++) rect(0,16*i,WIDTH,16,bands[i]);
    for (unsigned i=0;i<52;i++) {
        int x=(i*79+i*i*3)%158;
        int y=(i*53+t*(1+i%3))%128;
        box(x,y,1,i%4==0?3:1,i%3?0x6377:ICE);
    }
    for (int i=0;i<6;i++) {
        int x=i%2?149:0, y=(i*43+t/2)%149-10;
        box(x,y,11,6,0x31d2);
        box(x-5,y+4,21,5,0x31d2);
        box(x-9,y+7,29,3,0x4214);
    }
}

static void fighter(int x,int y,int s) {
    static const char jet[][18]={
        "        W        ",
        "       WWW       ",
        "       WAW       ",
        "      WWBWW      ",
        "    R WWBWW R    ",
        "    RWWWBWWWR    ",
        "  WWRWWWAWWWRWW  ",
        " RWWWWAWWWAWWWWR ",
        "RRRRRAAWRWAARRRRR",
        "R   AWWWRWWWA   R",
        "    A  RRR  A    ",
        "   RWWWWWWWWWR   ",
        "   RR  YYY  RR   ",
        "       YOY       ",
        "        O        "
    };
    for (int j=0;j<15;j++)
        for (int i=0;i<17;i++) {
            char p=jet[j][i];
            if (p==' ') continue;
            uint16_t c=p=='W'?WHITE:p=='A'?ICE:p=='B'?BLUE:p=='R'?CORAL:p=='Y'?SUN:ORANGE;
            rect(x+(i-8)*s,y+(j-7)*s,s,s,c);
        }
}

static void drone(int x,int y,int type) {
    uint16_t c=type==0?CORAL:(type==1?ORANGE:VIOLET);
    for (int k=-1;k<=1;k+=2) {
        box(x+6*k-1,y-4,3,7,c);
        box(x+4*k-1,y-2,3,4,c);
        box(x+6*k,y+2,1,2,SUN);
    }
    box(x-3,y-4,7,8,c);
    box(x-2,y-2,5,4,DARK);
    box(x-1,y,3,2,SUN);
    box(x-1,y+4,3,2,c);
}

static void boss(void) {
    int x=sky.boss_x;
    for (int k=-1;k<=1;k+=2) {
        box(x+13*k-7,23,15,10,CORAL);
        box(x+17*k-2,19,5,16,VIOLET);
        box(x+12*k-3,26,7,6,DARK);
        box(x+12*k-2,28,5,2,SUN);
        box(x+9*k-2,32,5,6,ORANGE);
    }
    box(x-8,20,17,17,VIOLET);
    box(x-6,24,13,10,DARK);
    box(x-4,26,9,6,CORAL);
    box(x-2,27,5,4,WHITE);
    box(x-3,35,7,5,ORANGE);
    rect(16,13,128,3,DARK);
    rect(16,13,4*sky.boss_hp,3,CORAL);
}

static void hud(void) {
    rect(0,0,WIDTH,12,DARK);
    digits(4,2,sky.score,WHITE);
    if (sky.wave==4) label(63,2,"BOSS",1,SUN);
    else {
        char s[]="WAVE 1";
        s[5]='0'+sky.wave;
        label(58,2,s,1,ICE);
    }
    for (unsigned i=0;i<sky.lives;i++) {
        int x=122+12*i;
        rect(x,2,3,2,CORAL); rect(x+4,2,3,2,CORAL);
        for (int j=0;j<4;j++) rect(x+j,4+j,7-2*j,1,CORAL);
    }
    if (sky.power) rect(0,10,sky.power*WIDTH/140,2,MINT);
}

static void battle(void) {
    skyfield(sky.time);
    for (int i=0;i<N_DRONES;i++) {
        Drone *d=&sky.drones[i];
        if (d->hp) drone(d->x,d->y,d->type);
    }
    if (sky.boss_hp) boss();
    for (int i=0;i<N_BOLTS;i++) {
        Bullet b=sky.bolts[i];
        if (b.y) {
            box(b.x-1,b.y-1,3,6,BLUE);
            box(b.x,b.y-1,1,5,WHITE);
        }
    }
    for (int i=0;i<N_SHOTS;i++) {
        Bullet b=sky.shots[i];
        if (b.y) {
            box(b.x-2,b.y-2,5,5,CORAL);
            box(b.x-1,b.y-1,3,3,SUN);
        }
    }
    if (sky.crate.y) {
        int x=sky.crate.x, y=sky.crate.y;
        box(x-5,y-5,11,11,MINT);
        box(x-3,y-1,7,3,DARK); box(x-1,y-3,3,7,DARK);
    }
    fighter(sky.jet.x,sky.jet.y,1);
    if (sky.shield && sky.shield%6<4) {
        int x=sky.jet.x,y=sky.jet.y;
        box(x-6,y-10,13,1,MINT); box(x-6,y+10,13,1,MINT);
        box(x-10,y-5,1,11,MINT); box(x+10,y-5,1,11,MINT);
    }
    for (int i=0;i<N_FX;i++) {
        Burst f=sky.fx[i];
        if (!f.t) continue;
        int d=8-f.t;
        for (int a=-1;a<=1;a++)
            for (int b=-1;b<=1;b++)
                if (a||b) box(f.x+a*d-1,f.y+b*d-1,3,3,f.t>3?SUN:ORANGE);
    }
    hud();
    if (scene==FLY) return;
    uint16_t c=scene==PAUSED?ICE:(scene==WON?MINT:CORAL);
    rect(14,40,132,56,c); rect(16,42,128,52,DARK);
    center(48,scene==PAUSED?"PAUSED":scene==WON?"SKY CLEAR":"GAME OVER",2,c);
    label(47,68,"BEST",1,ICE); digits(83,68,record,WHITE);
    label(25,82,scene==PAUSED?"B RESUME":"A RETRY",1,WHITE);
    label(97,82,scene==PAUSED?"A MENU":"B MENU",1,SUN);
}

static void title(void) {
    skyfield(10);
    rect(12,6,136,28,DARK);
    center(11,"SKY ACE",3,CORAL);
    center(8,"SKY ACE",3,WHITE);
    drone(27,48,1); drone(133,48,2);
    drone(38,64,0); drone(122,64,0);
    fighter(79,56,3);
    center(84,"HOLD A TO FIRE",1,ICE);
    rect(8,100,94,21,SUN);
    label(14,103,"A START",2,DARK);
    label(113,107,"B MENU",1,WHITE);
}

static void render(void) {
    if (scene==TITLE) title();
    else battle();
    led(scene==LOST,scene==WON);
    present();
}

void play_sky(void) {
    scene=TITLE;
    scan_sky();
    edges=0;
    render();
    uint32_t last=TICK;
    for (;;) {
        scan_sky();
        if (leave_game()) break;
        uint32_t now=TICK;
        unsigned hit=edges;
        if (scene==FLY && !(hit&BIT(BACK))) {
            if (now-last<STEP_MS) continue;
            // Catch up after SPI transfers without skipping collision checks.
            unsigned n=(now-last)/STEP_MS;
            if (n>6) { n=6; last=now-n*STEP_MS; }
            for (unsigned i=0;i<n && scene==FLY;i++) {
                simulate(held|(i==0?hit:0));
                last+=STEP_MS;
            }
        } else if (hit&BIT(BACK)) {
            silence();
            if (scene==FLY) scene=PAUSED;
            else if (scene==PAUSED) scene=FLY;
            else break;
            last=now;
        } else if (hit&BIT(FIRE)) {
            if (scene==PAUSED) break;
            begin_flight();
            last=now;
        } else {
            continue;
        }
        edges=0;
        render();
    }
}
