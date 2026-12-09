#include "dwt.h"

DWT_t* DWT_init(void){
    return ((DWT_t*)DWT_BASE_ADDR);
}

static uint32_t dwt_CCYNCNTENA_bit = 0;


void DWT_enable_cycle_count(DWT_t* self){
    uint32_t dwt_ctrl = self->CTRL;
    dwt_ctrl |= (uint32_t)1<<dwt_CCYNCNTENA_bit;
    self->CTRL = dwt_ctrl;
}

void DWT_disable_cycle_count(DWT_t* self){
    uint32_t dwt_ctrl = self->CTRL;
    dwt_ctrl &= (uint32_t)0<<dwt_CCYNCNTENA_bit;
    self->CTRL = dwt_ctrl;   
}

void DWT_reset_cycle_count(DWT_t* self){
    self->CYCCNT = (uint32_t)0;
}

uint32_t DWT_get_cycle_count(DWT_t* self){
    return self->CYCCNT;
}
