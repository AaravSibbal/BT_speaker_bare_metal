#ifndef DWT_H
#define DWT_H

#include "../../def.h"
#include <stdint.h>


#define DWT_BASE_ADDR (0xE0001000)
typedef struct {
    __IO uint32_t COMP;         /* comparator */
    __IO uint32_t MASK;         /* mask, max size 32KB */
    __IO uint32_t FUNCTION;     /* function */
         uint32_t RESERVED0;
} DWT_Comparator_t;

typedef struct DWT {
    __IO uint32_t CTRL;         /* 0x000 control */
    __IO uint32_t CYCCNT;       /* 0x004 cycle count */
    __IO uint32_t CPICNT;       /* 0x008 CPI count */
    __IO uint32_t EXCCNT;       /* 0x00C exception overhead count */
    __IO uint32_t SLEEPCNT;     /* 0x010 sleep count */
    __IO uint32_t LSUCNT;       /* 0x014 LSU count */
    __IO uint32_t FOLDCNT;      /* 0x018 folded-instruction count */
    __IO  uint32_t PCSR;         /* 0x01C program counter sample (RO) */

    DWT_Comparator_t CMP[4];    /* 0x020 - 0x05F */

         uint32_t RESERVED1[988];   /* 0x060 - 0xFCF */

    __IO  uint32_t PID4;         /* 0xFD0 peripheral ID */
    __IO  uint32_t PID5;
    __IO  uint32_t PID6;
    __IO  uint32_t PID7;
    __IO  uint32_t PID0;
    __IO  uint32_t PID1;
    __IO  uint32_t PID2;
    __IO  uint32_t PID3;
    __IO  uint32_t CID0;         /* 0xFF0 component ID */
    __IO  uint32_t CID1;
    __IO  uint32_t CID2;
    __IO  uint32_t CID3;
} DWT_t;


DWT_t* DWT_init(void);
void DWT_enable_cycle_count(DWT_t* self);
void DWT_disable_cycle_count(DWT_t* self);
uint32_t DWT_get_cycle_count(DWT_t* self);
void DWT_reset_cycle_count(DWT_t* self);


#endif