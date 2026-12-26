#pragma once
// STM32F401 OTG FS subset used by TinyUSB's DWC2 driver. Both the
// controller handler and device task run serially in the game loop.
#define USB_OTG_FS_PERIPH_BASE 0x50000000u
#define USB_OTG_FS_MAX_IN_ENDPOINTS 4
#define USB_OTG_FS_TOTAL_FIFO_SIZE 1280
#define SystemCoreClock 16000000u
#define __NOP() __asm volatile("nop")
typedef enum { OTG_FS_IRQn = 67 } IRQn_Type;
static inline void NVIC_EnableIRQ(IRQn_Type n) { (void)n; }
static inline void NVIC_DisableIRQ(IRQn_Type n) { (void)n; }
