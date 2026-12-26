#include "storage.h"

// The file may be fragmented. Cache one FAT sector and the last file cluster.
static uint8_t block[512] __attribute__((aligned(4)));
static uint32_t fat[128];
static uint32_t fat_lba, cached, data_lba, spc, clusters;
static uint32_t first, current, index_in_file, length;

static uint32_t u16(const uint8_t *b) { return b[0]|(b[1]<<8); }
static uint32_t u32(const uint8_t *b) { return u16(b)|(u16(b+2)<<16); }
static bool valid(uint32_t c) { return c>=2 && c-2<clusters; }
static uint32_t sector_of(uint32_t c) { return data_lba+(c-2)*spc; }

static uint32_t next(uint32_t c) {
    if (!valid(c)) return 0;
    uint32_t lba=fat_lba+c/128;
    if (cached!=lba) {
        if (!card_read(lba,1,fat)) return 0;
        cached=lba;
    }
    return fat[c%128]&0x0fffffff;
}

static bool boot_sector(void) {
    return u16(block+510)==0xaa55 && u16(block+11)==512 && !u16(block+17)
        && !u16(block+22) && u32(block+36) && block[16] && block[16]<=2;
}

uint32_t movie_open(void) {
    cached=length=0;
    sd_status[0]=1;
    if (!card_read(0,1,block) || u16(block+510)!=0xaa55) return 0;
    sd_status[0]=2;
    sd_status[6]=block[450];
    uint32_t start=0;
    if (!boot_sector()) {
        for (unsigned i=446;i<510;i+=16)
            if (block[i+4]==11 || block[i+4]==12) { start=u32(block+i+8); break; }
        if (!start || !card_read(start,1,block) || !boot_sector()) return 0;
    }
    sd_status[0]=3;
    spc=block[13];
    uint32_t total=u32(block+32), size=u32(block+36), reserved=u16(block+14);
    if (!spc || spc>128 || (spc&(spc-1)) || !reserved || total>UINT32_MAX-start
        || reserved>=total || size>=(total-reserved)/block[16]) return 0;
    fat_lba=start+reserved;
    data_lba=fat_lba+size*block[16];
    clusters=(start+total-data_lba)/spc;
    if (clusters>0x0fffffee || (clusters+1)/128>=size) return 0;
    sd_status[0]=4;
    uint32_t root=u32(block+44);
    for (unsigned n=0;n<256 && valid(root);n++,root=next(root)) {
        for (unsigned i=0;i<spc;i++) {
            if (!card_read(sector_of(root)+i,1,block)) return 0;
            sd_status[0]=5;
            for (uint8_t *p=block;p<block+512;p+=32) {
                if (!*p) return 0;
                if (*p==0xe5 || (p[11]&0x18)) continue;
                unsigned j=0;
                while (j<11 && p[j]=="MARS    MBV"[j]) j++;
                if (j!=11) continue;
                sd_status[0]=6;
                current=first=(u16(p+20)<<16)|u16(p+26);
                index_in_file=0;
                uint32_t bytes=u32(p+28);
                if (!valid(first) || bytes%512) return 0;
                length=bytes/512;
                sd_status[0]=7;
                return length;
            }
        }
    }
    return 0;
}

bool movie_read(uint32_t sector,uint32_t sectors,void *dst) {
    if (sector>=length || sectors>length-sector) return false;
    if (sector/spc<index_in_file) {
        current=first;
        index_in_file=0;
    }
    uint8_t *out=dst;
    while (sectors) {
        while (index_in_file<sector/spc) {
            current=next(current);
            if (!valid(current)) return false;
            index_in_file++;
        }
        unsigned offset=sector%spc, count=spc-offset;
        if (count>sectors) count=sectors;
        if (!card_read(sector_of(current)+offset,count,out)) return false;
        out+=count*512;
        sector+=count;
        sectors-=count;
    }
    return true;
}
