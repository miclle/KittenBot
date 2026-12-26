// STM32F401 RM0368, SDIO in 1-bit mode. SDHC/SDXC block addressing.
// No write commands. The display has its own SPI bus and DMA controller.
#include "io.h"
#include "storage.h"

#define SD(n) REG(0x40012c00u+(n))
#define STA SD(0x34)
#define RESP SD(0x14)
#define FIFO SD(0x80)
#define PD 0x40020c00u
static uint32_t rca;
uint32_t sd_status[8];

static void delay(unsigned ms) {
    uint32_t t=TICK;
    while (TICK-t<ms) {}
}

static bool command(unsigned cmd,uint32_t arg,unsigned response) {
    sd_status[7]=cmd;
    SD(0x38)=0xc5; // clear command flags only
    SD(8)=arg;
    SD(0x0c)=BIT(10)|(response<<6)|cmd;
    uint32_t t=TICK;
    while (!(STA & (BIT(0)|BIT(2)|BIT(6)|BIT(7))))
        if (TICK-t>100) return false;
    // ACMD41 returns an R3 response without a CRC.
    return !(STA&BIT(2)) && (cmd==41 || !(STA&BIT(0)));
}

static bool ready(void) {
    uint32_t t=TICK;
    do {
        if (!command(13,rca,1)) return false;
        if ((RESP&0x1f00)==0x900) return true; // TRAN and ready for data
    } while (TICK-t<100);
    return false;
}

static void pin(uint32_t port,unsigned n) {
    unsigned shift=4*(n%8);
    uint32_t afr=port+0x20+4*(n/8);
    REG(afr)=(REG(afr)&~(15u<<shift))|(12u<<shift);
    REG(port+8)|=3u<<(2*n);
    REG(port+12)=(REG(port+12)&~(3u<<(2*n)))|((n==12?0u:1u)<<(2*n));
    REG(port)=(REG(port)&~(3u<<(2*n)))|(2u<<(2*n));
}

void card_stop(void) {
    SD(4)=0; // stop CLK before gating the SDIO peripheral
    SD(0)=0;
    REG(0x40023844u)&=~BIT(11);
}

bool card_init(void) {
    REG(0x40023830u)|=BIT(3);
    REG(0x40023844u)|=BIT(11);
    REG(0x40023824u)|=BIT(11);
    REG(0x40023824u)&=~BIT(11);
    pin(GPIOC,8); // DAT0
    pin(GPIOC,12); // CLK
    pin(PD,2); // CMD
    SD(0)=3;
    SD(4)=BIT(8)|118; // 48 MHz / 120
    delay(5);
    if (!command(0,0,0)) return false;
    delay(2);
    if (!command(8,0x1aa,1) || (RESP&0xfff)!=0x1aa) return false;
    uint32_t t=TICK;
    do {
        if (!command(55,0,1) || !command(41,0x40ff8000,1)) return false;
        if (TICK-t>1500) return false;
    } while (!(RESP&BIT(31)));
    if (!(RESP&BIT(30)) || !command(2,0,3) || !command(3,0,1)) return false;
    rca=RESP&0xffff0000u;
    if (!rca || !command(9,rca,3) || !command(7,rca,1) || !ready()) return false;
    SD(4)=BIT(8)|2; // 12 MHz
    return true;
}

bool card_read(uint32_t lba,uint32_t sectors,void *dst) {
    sd_status[1]=lba;
    if (!sectors || sectors>128 || ((uintptr_t)dst&3) || !ready()) return false;
    SD(0x2c)=0;
    SD(0x38)=0x7ff;
    uint32_t *out=dst;
    uint32_t words=sectors*128;
    SD(0x24)=6000000;
    SD(0x28)=sectors*512;
    SD(0x2c)=(9u<<4)|BIT(1)|BIT(0);
    bool ok=command(sectors==1?17:18,lba,1) && !(RESP&0xfdffe008u);
    uint32_t t=TICK;
    // At one bit per 12 MHz clock the CPU has 128 cycles per word.
    // Drain the tail even after DATAEND: the SDIO FIFO can still hold data.
    while (ok) {
        uint32_t flags=STA;
        if (flags&0x22a || TICK-t>200) { ok=false; break; }
        if ((flags&BIT(15)) && words>=8) {
            for (unsigned i=0;i<8;i++) *out++=FIFO;
            words-=8;
        } else if ((flags&BIT(21)) && words) {
            *out++=FIFO;
            words--;
        } else if ((flags&BIT(8)) && !words) break;
    }
    sd_status[2]=STA;
    sd_status[3]=RESP;
    sd_status[4]=SD(0x30);
    sd_status[5]=words;
    SD(0x2c)=0;
    if (sectors>1 && !command(12,0,1)) ok=false;
    return ok;
}
