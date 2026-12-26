#include "io.h"
#include "storage.h"
#include "pcm.h"
#include "player.h"
#ifdef ARCADE
#include "sound.h"
#endif

enum { OPEN, RUN, PAUSE, END, NO_CARD, NO_FILE, BAD_FILE, READ_ERROR, AUDIO_ERROR, USB, MENU };
enum { A=1, B=2, LEFT=4, RIGHT=8, UP=16 };
#ifdef ARCADE
static uint32_t state=MENU;
#else
static uint32_t state;
#endif
static uint32_t total, position, shown, underruns;
static uint32_t audio[512], began, last_key;
static unsigned playing, previous;
static bool muted,down_held;
static uint32_t down_start;
static unsigned volume, indicator;
static bool resume_pending;

// Restore the SD playback position after a firmware update. Never seek
// outside the open movie, or start playback from pause/error/USB states.
void player_resume(uint32_t frame,uint32_t count,uint32_t level) {
#ifdef ARCADE
    // Queue a bookmark only. A physical button must open the player.
    if (state==MENU && frame<count && level>=1 && level<=3) {
        position=frame;
        total=count;
        volume=level;
        return;
    }
#endif
    if (state!=RUN || total!=count || frame>=total || level<1 || level>3) return;
    position=frame;
    volume=level;
    resume_pending=true;
}

#ifdef ARCADE
void player_exit(void) {
    pcm_stop();
    REG(0x4000083c)=0;
    REG(0x40023840u)&=~(BIT(1)|BIT(2)); // TIM3 and TIM4
    card_stop();
    state=MENU;
}
#endif

void player_init(void) {
#ifdef ARCADE
    state=OPEN;
    muted=sound_muted();
    previous=indicator=0;
    down_held=resume_pending=false;
    last_key=TICK-70;
    if (!volume) volume=2;
#else
    volume=2;
#endif
    REG(GPIOA)&=~(15u<<12);
    REG(GPIOA+12)=(REG(GPIOA+12)&~(15u<<12))|BIT(14)|BIT(12);
    REG(GPIOB)&=~(3u<<4);
    REG(GPIOB+12)=(REG(GPIOB+12)&~(3u<<4))|BIT(4);
    output(GPIOB,8,false);
}

static unsigned keys(void) {
    uint32_t b=~REG(GPIOB+16);
    unsigned now=((b&BIT(9))?A:0)|((REG(GPIOC+16)&BIT(3))?0:B)
        | ((REG(GPIOA+16)&BIT(7))?0:LEFT)|((b&BIT(2))?RIGHT:0)
        | ((REG(GPIOA+16)&BIT(6))?0:UP);
    unsigned edges=now&~previous;
#ifdef ARCADE
    // A long B exits without briefly unmuting a silent movie.
    edges=(edges&~B)|(previous&~now&B);
#endif
    previous=now;
    if (!edges || TICK-last_key<70) return 0;
    last_key=TICK;
    return edges;
}

static void stop(unsigned reason,const char *title) {
    pcm_stop();
    state=reason;
    player_message(title,reason==END?"A REPLAY":"A RETRY");
}

static bool open_file(void) {
    if (!card_init()) { stop(NO_CARD,"SD CARD"); return false; }
    uint32_t sectors=movie_open();
    if (!sectors) { stop(NO_FILE,"NO MARS"); return false; }
    if (!movie_read(0,1,audio) || audio[0]!=0x3256424d || audio[1]!=160 ||
        audio[2]!=128 || audio[3]!=8 || audio[4]!=16000 || !audio[5] ||
        (sectors-1)%84 || audio[5]!=(sectors-1)/84) {
        stop(BAD_FILE,"BAD FILE");
        return false;
    }
#ifdef ARCADE
    // Resume only the same length movie, never seek beyond a new file.
    if (total!=audio[5] || position>=total) position=0;
#endif
    total=audio[5];
#ifndef ARCADE
    position=0;
#endif
    return true;
}

static bool load(uint32_t n,void *pixels) {
    uint32_t base=1+n*84;
    if (!movie_read(base,4,audio) || !movie_read(base+4,80,pixels)) {
        stop(READ_ERROR,"READ ERROR");
        return false;
    }
    return true;
}

// One display buffer, two half-buffers of audio. The SPI transfer ends
// before we reuse the pixels. Only refill the inactive half of DMA audio.
static void start(void *pixels) {
    pcm_stop();
    if (!load(position,pixels)) return;
    playing=0;
    pcm_fill(0,(uint8_t *)audio,volume);
    pcm_start();
    pcm_mute(muted);
    began=TICK;
    state=RUN;
    display();
    shown++;
}

static void queue_next(void *pixels) {
    if (position+1==total) {
        for (unsigned i=0;i<512;i++) audio[i]=0x80808080;
    } else if (!load(position+1,pixels)) return;
    if (pcm_boundary(playing)!=0) {
        underruns++;
        stop(READ_ERROR,"SD SLOW");
        return;
    }
    pcm_fill(playing^1,(uint8_t *)audio,volume);
}

void player_suspend(void) {
    pcm_stop();
    resume_pending=false;
    state=USB;
}

void player_status(uint32_t *reply) {
    reply[0]=state;
    reply[1]=position;
    reply[2]=total;
    reply[3]=shown;
    reply[4]=underruns;
    reply[5]=pcm_remaining();
    reply[6]=REG(0x4000083c);
    reply[7]=muted;
    reply[8]=volume;
}

// Act on release only, leaving the existing long press for UF2.
static void volume_key(void) {
    bool down=!(REG(GPIOA+16)&BIT(5));
    if (down && !down_held) down_start=TICK;
    if (!down && down_held && TICK-down_start>=25 && TICK-down_start<900) {
        volume=volume%3+1;
        indicator=8;
    }
    down_held=down;
}

void player_poll(void *pixels) {
    unsigned key=keys();
    if (state==USB) {
        player_message("USB","A SD");
        state=NO_CARD;
        return;
    }
    if (state==RUN || state==PAUSE) {
        volume_key();
        if (key&B) {
            muted=!muted;
            if (state==RUN) pcm_mute(muted);
        }
        if (resume_pending) {
            resume_pending=false;
            start(pixels);
        } else if (key&UP) {
            bool paused=state==PAUSE;
            pcm_stop();
            panel_reset(true);
            if (state==USB) return;
            pcm_test();
            muted=false;
            if (paused) {
                if (load(position,pixels)) display();
                return;
            }
            start(pixels);
        } else if (key&(LEFT|RIGHT)) {
            if (key&LEFT) position=position>240 ? position-240 : 0;
            else position=position+240<total ? position+240 : total-1;
            start(pixels);
        } else if (key&A) {
            if (state==RUN) { pcm_stop(); state=PAUSE; return; }
            start(pixels);
        } else {
            if (state==PAUSE) return;
            int change=pcm_boundary(playing);
            if (change<0 || TICK-began>200) { stop(AUDIO_ERROR,"AUDIO"); return; }
            if (!change) return;
            if (++position==total) { stop(END,"END"); return; }
            if ((shown%8)==0 && panel_fault()) {
                pcm_stop();
                panel_reset(false);
                if (state!=USB) {
                    start(pixels);
                    if (state==RUN) queue_next(pixels);
                }
                return;
            }
            playing^=1;
            began=TICK;
            if (indicator) {
                volume_overlay(volume);
                indicator--;
            }
            display();
            shown++;
        }
    } else {
        if (state!=OPEN && !(key&A)) return;
        if (!open_file()) return;
#ifndef ARCADE
        if (!muted) pcm_test();
#endif
        start(pixels);
    }
    if (state==RUN) queue_next(pixels);
}
