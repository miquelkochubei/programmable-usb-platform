#include "boot.h"

.syntax unified
.cpu cortex-m33
.fpu softvfp
.thumb

/* All images keep a full 1 KiB vector block. */
.section .isr_vector,"a",%progbits
.balign 1024
.word _estack, Reset_Handler
.rept 6                         /* NMI through SecureFault */
    .word Default_Handler
.endr
.word 0, 0, 0
.word Default_Handler, Default_Handler, 0
#if defined(USB_DIAG) || defined(HID_LAB_IMAGE) || defined(COMPOSITE_LAB_IMAGE) || defined(MSC_LAB_IMAGE)
#include "usb_irq.h"
#define DEVICE_IRQ REV0_OTG_IRQ
#define DEVICE_HANDLER OTG_HS_IRQHandler
#elif defined(IO_DIAG)
#include "io_board.h"
#define DEVICE_IRQ REV0_TIM1_UP_IRQ
#define DEVICE_HANDLER TIM1_UP_IRQHandler
#endif
#ifdef DEVICE_IRQ
.word Default_Handler, SysTick_Handler
.rept DEVICE_IRQ
    .word Default_Handler
.endr
.word DEVICE_HANDLER
.rept 239 - DEVICE_IRQ
    .word Default_Handler
.endr
#else
.word Default_Handler, Default_Handler
.rept 240                       /* External slots, including unused capacity */
    .word Default_Handler
.endr
#endif

.section .text.startup,"ax",%progbits
.global Reset_Handler
.thumb_func
Reset_Handler:
    /* Hardware loaded MSP from vector 0. Copy initialized words from Flash. */
    ldr r0, =_sidata
    ldr r1, =_sdata
    ldr r2, =_edata
1:
    cmp r1, r2
    bhs 2f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 1b
2:
    ldr r1, =_sbss
    ldr r2, =_ebss
    movs r3, #0
3:
    cmp r1, r2
    bhs 4f
    str r3, [r1], #4
    b 3b
4:
    bl main
.size Reset_Handler, .-Reset_Handler

.global Idle_Loop
.thumb_func
Idle_Loop:
    wfi
    b Idle_Loop
.size Idle_Loop, .-Idle_Loop

.global Default_Handler
.thumb_func
Default_Handler:
    /* Preserve the boot stage. Avoid using more stack on a fault. */
    mrs r0, ipsr
    orr r0, r0, #BOOT_EXCEPTION_FLAG
    ldr r1, =g_boot
    str r0, [r1, #BOOT_ERROR_OFFSET]
.size Default_Handler, .-Default_Handler

.global Fault_Loop
.thumb_func
Fault_Loop:
    b Fault_Loop
.size Fault_Loop, .-Fault_Loop
.section .note.GNU-stack,"",%progbits
