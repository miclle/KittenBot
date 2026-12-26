#include "tusb.h"

#define REG(p) (*(volatile uint32_t *)(p))
#define BIT(i) (1u << (i))
#define RCC 0x40023800u
#define PA 0x40020000u
#define TICK REG(0x40000024u)

static bool online, detaching;
static uint32_t requested_at;

// Local prototype ID. Only DFU runtime DETACH, no flash access in game.
static const tusb_desc_device_t device = {
    .bLength = sizeof(tusb_desc_device_t), .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200, .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0xcafe, .idProduct = 0x40f1, .bcdDevice = 0x0100,
    .iProduct = 1, .iSerialNumber = 2, .bNumConfigurations = 1
};
static const uint8_t config[] = {
#if CFG_TUD_VENDOR
    TUD_CONFIG_DESCRIPTOR(1, 2, 0, TUD_CONFIG_DESC_LEN + TUD_DFU_RT_DESC_LEN +
                          TUD_VENDOR_DESC_LEN, 0, 100),
    TUD_DFU_RT_DESCRIPTOR(0, 1, DFU_ATTR_WILL_DETACH, 1000, 64),
#ifdef ARCADE
    // Vendor protocol 1 supports SD control/status only. Protocol 0 accepts MBV1.
    9, TUSB_DESC_INTERFACE, 1, 0, 2, TUSB_CLASS_VENDOR_SPECIFIC, 0, 1, 0,
    7, TUSB_DESC_ENDPOINT, 0x01, TUSB_XFER_BULK, U16_TO_U8S_LE(64), 0,
    7, TUSB_DESC_ENDPOINT, 0x81, TUSB_XFER_BULK, U16_TO_U8S_LE(64), 0
#else
    TUD_VENDOR_DESCRIPTOR(1, 0, 0x01, 0x81, 64)
#endif
#else
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, TUD_CONFIG_DESC_LEN + TUD_DFU_RT_DESC_LEN, 0, 100),
    TUD_DFU_RT_DESCRIPTOR(0, 1, DFU_ATTR_WILL_DETACH, 1000, 64)
#endif
};
const uint8_t *tud_descriptor_device_cb(void) { return (const uint8_t *)&device; }
const uint8_t *tud_descriptor_configuration_cb(uint8_t i) { return i ? NULL : config; }
const uint16_t *tud_descriptor_string_cb(uint8_t i, uint16_t lang) {
    (void)lang;
    static uint16_t desc[32];
    unsigned n = 0;
    if (!i) desc[++n] = 0x0409;
    else if (i == 1) {
        const char *p = "MeowBit XUEERSI UF2";
        while (*p) desc[++n] = *p++;
    } else if (i == 2) {
        const char *p = "MBX-";
        while (*p) desc[++n] = *p++;
        for (unsigned k=0; k<3; k++) {
            uint32_t uid = REG(0x1fff7a10u + 4*k);
            for (int j=28; j>=0; j-=4) desc[++n] = "0123456789ABCDEF"[(uid>>j)&15];
        }
    } else return NULL;
    desc[0] = (TUSB_DESC_STRING << 8) | (2*n+2);
    return desc;
}

uint32_t tusb_time_millis_api(void) { return TICK; }
void tud_dfu_runtime_reboot_to_dfu_cb(void) {
    requested_at = TICK;
    detaching = true;
}

static bool ready(unsigned bit, bool high) {
    uint32_t t = TICK;
    while (!!(REG(RCC) & BIT(bit)) != high)
        if (TICK-t >= 50) return false;
    return true;
}

void update_init(void) {
    // Boot settings specify 12 MHz HSE. Keep HSI for TIM2, CPU and SPI2.
    REG(RCC) |= BIT(16);
    if (!ready(17,true) || (REG(RCC+8) & 0xc)) return;
    REG(RCC) &= ~BIT(24);
    if (!ready(25,false)) return;
    REG(RCC+4) = (4u<<24) | BIT(22) | BIT(16) | (192u<<6) | 12;
    REG(RCC) |= BIT(24);
    if (!ready(25,true)) return;
    REG(PA+0x24) = (REG(PA+0x24) & ~0xff000u) | 0xaa000u;
    REG(PA+8) |= 15u<<22;
    REG(PA+12) &= ~(15u<<22);
    REG(PA) = (REG(PA) & ~(15u<<22)) | (10u<<22);
    REG(RCC+0x34) |= BIT(7);
    REG(RCC+0x14) |= BIT(7);
    REG(RCC+0x14) &= ~BIT(7);
    REG(0x50000038u) |= BIT(21); // F401 GCCFG.NOVBUSSENS
    const tusb_rhport_init_t init = { .role=TUSB_ROLE_DEVICE, .speed=TUSB_SPEED_FULL };
    online = tusb_init(0, &init);
}

void update_boot(void) {
    if (online) tud_disconnect();
    uint32_t t = TICK;
    while (TICK-t < 100) {}
    REG(RCC+0x40) |= BIT(28);
    (void)REG(RCC+0x40);
    REG(0x40007000u) |= BIT(8);
    (void)REG(0x40007000u);
    REG(RCC+0x70) |= BIT(15);
    // XUEERSI UF2 v2.8 checks this signature even when A is released.
    REG(0x40002850u) = 0x63617e6eu;
    (void)REG(0x40002850u);
    REG(0x40007000u) &= ~BIT(8);
    __asm volatile("dsb" ::: "memory");
    REG(0xe000ed0cu) = 0x05fa0004;
    __asm volatile("dsb" ::: "memory");
    for (;;) {}
}

void update_poll(void) {
    if (!online) return;
    tud_int_handler(0);
    tud_task_ext(0, false);
    // Allow the status stage to finish before taking the pull-up down.
    if (detaching && TICK-requested_at >= 80) update_boot();
}
