#ifndef REV0_IO_BOARD_H
#define REV0_IO_BOARD_H

/* Shared with startup.S and checked against the CMSIS device definition. */
#define REV0_TIM1_UP_IRQ 42

#ifndef __ASSEMBLER__
void io_run(void);
#endif
#endif
