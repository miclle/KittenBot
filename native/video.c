// USB-only version loops its built-in clip. The SD player releases LCD
// chip select during SDIO traffic and resumes on a fresh pixel boundary.
#ifdef ARCADE
// Only this translation unit uses the movie panel driver in the arcade.
#define SD_PLAYER
#endif
#ifndef SD_PLAYER
#define LCD_CONTINUOUS_WRITE
#endif
#include "board.h"
#include "tusb.h"
#include <string.h>

#ifndef ARCADE
static uint32_t used, last_rx, sequence;
static bool receiving, complete;
#endif

#ifdef SD_PLAYER
#include "player.h"
#include "storage.h"
#include "font.h"
void volume_overlay(unsigned level) {
    rect(54,112,52,14,__builtin_bswap16(INK));
    label(58,116,"SND",1,WHITE);
    for (unsigned i=0;i<3;i++)
        rect(80+i*8,119-i*3,6,4+i*3,__builtin_bswap16(i<level?GREEN:0x4208));
}

void player_message(const char *title,const char *action) {
    rect(0,0,WIDTH,HEIGHT,__builtin_bswap16(INK));
    center(43,title,2,WHITE);
    center(76,action,1,__builtin_bswap16(SKY));
#ifdef ARCADE
    center(96,"HOLD B MENU",1,WHITE);
#endif
    display();
}
#else
__asm__(".pushsection .rodata.clip,\"a\"\n"
        ".balign 4\nclip:\n.incbin \"clip.bin\"\n.popsection");
enum { FRAMES=18, FRAME_MS=125, PACKED_SIZE=WIDTH*HEIGHT/8 };
typedef struct {
    uint16_t palette[16];  // already in wire byte order
    uint8_t pixels[PACKED_SIZE];
} Packed;
extern const Packed clip[FRAMES];

static void expand(const Packed *p) {
    // Each nibble represents a 2x2 block, stored in panel scan order.
    for (unsigned x=0;x<WIDTH;x+=2)
        for (unsigned y=0;y<HEIGHT;y+=2) {
            unsigned i=x/2*(HEIGHT/2)+y/2;
            uint16_t c=p->palette[(p->pixels[i/2]>>(4*(i&1)))&15];
            frame[x][y]=frame[x+1][y]=frame[x][y+1]=frame[x+1][y+1]=c;
        }
}

#endif

// RM0368, DMA1 stream 4, channel 0: SPI2_TX. Use one-line transmit
// after the panel setup so no unread receive data can overrun SPI2.
#define SPI2_CR2 REG(0x40003804u)
#define DMA1_REG(n) REG(0x40026000u+(n))
#define S4_CR DMA1_REG(0x70)
static void video_init(void) {
    // update_init configures the USB PLL: 12 MHz / 12 * 192 / 4.
    // Select it for the CPU only in the player. APB1 /2 keeps TIM2 at
    // 48 MHz and puts SPI2 at 12 MHz after its own /2 prescaler.
    if (REG(0x40023800u)&BIT(25)) {
        REG(0x40023c00u)=BIT(9)|BIT(10)|2; // I/D caches, two wait states
        while ((REG(0x40023c00u)&15)!=2) {}
        REG(0x40023808u)=(REG(0x40023808u)&~0x1cf3u)|BIT(12)|2;
        while ((REG(0x40023808u)&12)!=8) {}
#ifdef ARCADE
        uint32_t now=TICK;
#endif
        REG(0x40000028u)=47999;
        REG(0x40000014u)=1;
#ifdef ARCADE
        TICK=now; // updating the prescaler clears TIM2
#endif
    }
    REG(0x40023830u)|=BIT(21);
#ifndef SD_PLAYER
    SPI2_CR1 &= ~BIT(6);
    SPI2_CR1=(SPI2_CR1&~(7u<<3))|BIT(15)|BIT(14); // PCLK1 / 2
    SPI2_CR1|=BIT(6);
#endif
    DMA1_REG(0x78)=0x4000380c;
    DMA1_REG(0x7c)=(uintptr_t)frame;
}

#ifdef SD_PLAYER
// ST7735S 9.4.4: on a readable four-wire panel, SDA (PB15) reverses
// direction for the eight response bits. Switch pins only with CS high.
static uint8_t lcd_read(uint8_t reg) {
    const uint32_t clk=BIT(13), sda=BIT(15);
    uint32_t mode=REG(GPIOB);
    uint32_t pins=(mode&~(3u<<26|3u<<30))|clk<<13|sda<<15;
    BS(GPIOB)=clk;
    REG(GPIOB)=pins;
    BS(GPIOA)=BIT(24);
    BS(GPIOB)=BIT(28);
    for (unsigned bit=128;bit;bit>>=1) {
        BS(GPIOB)=(clk<<16)|((reg&bit)?sda:sda<<16);
        __asm volatile(".rept 12; nop; .endr");
        BS(GPIOB)=clk;
        __asm volatile(".rept 12; nop; .endr");
    }
    REG(GPIOB)=pins&~(3u<<30); // release SDA before the first falling edge
    BS(GPIOA)=BIT(8);
    uint8_t value=0;
    for (unsigned i=0;i<8;i++) {
        BS(GPIOB)=clk<<16;
        __asm volatile(".rept 16; nop; .endr");
        BS(GPIOB)=clk;
        value=(value<<1)|((REG(GPIOB+16)>>15)&1);
        __asm volatile(".rept 12; nop; .endr");
    }
    BS(GPIOB)=BIT(12);
    __asm volatile(".rept 16; nop; .endr");
    REG(GPIOB)=mode;
    return value;
}

static uint32_t lcd_state, recoveries, last_recovery;
static unsigned bad_reads;
static bool readable;

static bool panel_ok(void) {
    uint8_t power=lcd_read(0x0a);
    uint8_t direction=lcd_read(0x0b);
    lcd_state=(power<<8)|direction;
    return (power&0x7c)==0x1c && direction==0x40;
}

static void panel_setup(void) {
    init_screen();
    set_frame_window();
    finish();
    readable=panel_ok() && panel_ok();
    bad_reads=0;
}

bool panel_fault(void) {
    // Repeat only the normal-mode/display-on commands, not the window.
    // A floating or write-only SDA must never trigger a reset loop.
    cmd(0x13);
    cmd(0x20);
    cmd(0x29);
    finish();
    if (!readable) return false;
    if (panel_ok()) bad_reads=0;
    else bad_reads++;
    if (bad_reads<2 || (recoveries && TICK-last_recovery<15000)) return false;
    recoveries++;
    last_recovery=TICK;
    return true;
}
#endif

void display(void) {
#ifdef SD_PLAYER
    // ST7735S RAMWR restarts at the saved window origin. Keep the
    // address and scan direction fixed until the next panel reset.
    cmd(0x2c);
#endif
    DMA1_REG(0x0c)=0x3d; // clear stream 4 flags
    DMA1_REG(0x74)=sizeof frame;
    S4_CR=BIT(10)|BIT(6)|BIT(0); // increment memory, memory to peripheral
    SPI2_CR2=BIT(1);
    uint32_t start=TICK;
    while (!(DMA1_REG(4)&BIT(5)) || !(SPI2_SR&BIT(1)) || (SPI2_SR&BIT(7))) {
        if ((DMA1_REG(4)&(BIT(3)|BIT(2))) || TICK-start>150) update_boot();
    }
    SPI2_CR2=0;
#ifdef SD_PLAYER
    finish();
#endif
    BS(GPIOB)=BIT(3);
}

#ifdef SD_PLAYER
void panel_reset(bool test) {
    // Keep the LCD deselected during clock changes. Enable its backlight
    // only once the first known frame has completely left SPI2.
    panel_setup();
    // wait_ms() services USB during setup. Once a header arrives, USB owns
    // frame until the main loop displays it or abandons the transfer.
    if (!test) return;
#ifndef ARCADE
    if (receiving || complete) return;
#endif
    rect(0,0,WIDTH,HEIGHT,__builtin_bswap16(INK));
    center(34,"SD VIDEO",2,WHITE);
    const uint16_t bars[]={RED,GOLD,GREEN,SKY};
    for (int i=0;i<4;i++) rect(24+28*i,64,28,14,__builtin_bswap16(bars[i]));
#ifdef ARCADE
    center(93,"HOLD B MENU",1,__builtin_bswap16(SKY));
#else
    center(93,"READY",1,__builtin_bswap16(SKY));
#endif
    display();
    wait_ms(650);
}
#endif

// A separate short packet starts or restarts a frame. Only a whole
// image is displayed. The host waits for an acknowledgement before reuse.
void tud_vendor_rx_cb(uint8_t itf,const uint8_t *data,uint16_t n) {
    (void)itf;
#ifndef ARCADE
    if (complete) return;
#endif
#ifdef SD_PLAYER
    if (n==16 && data[0]=='R' && data[1]=='E' && data[2]=='S' && data[3]=='M') {
        uint32_t resume[3];
        memcpy(resume,data+4,sizeof resume);
        player_resume(resume[0],resume[1],resume[2]);
        return;
    }
    if (n==4 && data[0]=='C' && data[1]=='A' && data[2]=='R' && data[3]=='D') {
        tud_vendor_write(sd_status,sizeof sd_status);
        tud_vendor_write_flush();
        return;
    }
    if (n==4 && data[0]=='S' && data[1]=='T' && data[2]=='A' && data[3]=='T') {
        uint32_t status[12];
        player_status(status);
        status[9]=lcd_state;
        status[10]=readable;
        status[11]=recoveries;
        tud_vendor_write(status,sizeof status);
        tud_vendor_write_flush();
        return;
    }
#endif
#ifndef ARCADE
    if (n==8 && data[0]=='M' && data[1]=='B' && data[2]=='V' && data[3]=='1') {
#ifdef SD_PLAYER
        player_suspend();
#endif
        memcpy(&sequence,data+4,4);
        receiving=true;
        used=0;
    } else if (receiving && n==64 && used<=sizeof frame-64) {
        memcpy((uint8_t *)frame+used,data,64);
        used+=64;
        complete=used==sizeof frame;
    } else {
        receiving=false;
        return;
    }
    last_rx=TICK;
#endif
}

#ifdef ARCADE
// Called with the game clock restored. Both renderers use the same
// panel orientation and pixel format, so keep a working panel awake.
void prepare_menu_panel(bool force_reset) {
    finish();
    if (!force_reset) {
        readable=panel_ok();
        if (!readable) {
            wait_ms(20);
            readable=panel_ok();
        }
    }
    if (force_reset || !readable) {
        if (!force_reset) recoveries++;
        init_screen();
        readable=panel_ok();
    }
    // Leave CS high while switching SPI2 from movie TX-only mode to
    // full duplex. The menu opens a fresh window before sending pixels.
    SPI2_CR1&=~BIT(6);
    SPI2_CR1&=~(BIT(15)|BIT(14));
    SPI2_CR1|=BIT(6);
}

void play_video(void) {
    // The games use HSI and continuous LCD writes. Leave the USB PLL
    // running throughout, but use it as the CPU clock only for movies.
    finish();
    video_init();
    player_init();
    panel_reset(false);
    update_key(false);
    while (!leave_game()) {
        update_poll();
        update_key(!(REG(GPIOA+16)&BIT(5)));
        player_poll(frame);
    }
    player_exit();
    REG(0x40023808u)&=~3u;
    while (REG(0x40023808u)&12) {}
    REG(0x40023808u)&=~0x1cf0u;
    uint32_t now=TICK;
    REG(0x40000028u)=15999;
    REG(0x40000014u)=1;
    TICK=now;
}
#else
void reset(void) {
    board_init();
    button(GPIOA,5);
#ifdef SD_PLAYER
    output(GPIOB,3,false);
    output(GPIOB,12,true);
    output(GPIOB,10,false);
#else
    init_screen();
#endif
    update_init();
    video_init();
#ifdef SD_PLAYER
    player_init();
    panel_reset(true);
#else
    unsigned index=0;
#endif
    uint32_t next=TICK;
    for (;;) {
        update_poll();
        update_key(!(REG(GPIOA+16)&BIT(5)));
        if (complete) {
            display();
            uint32_t ack[]={sequence,TICK};
            tud_vendor_write(ack,sizeof ack);
            tud_vendor_write_flush();
            receiving=complete=false;
            next=TICK+1500;
        } else if (receiving) {
            if (TICK-last_rx>1000) receiving=false;
        } else if ((int32_t)(TICK-next)>=0) {
#ifdef SD_PLAYER
            player_poll(frame);
#else
            next=TICK+FRAME_MS;
            expand(&clip[index]);
            display();
            index=(index+1)%FRAMES;
#endif
        }
    }
}
#endif
