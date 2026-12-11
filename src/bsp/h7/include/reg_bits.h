#ifndef REG_BITS_H
#define REG_BITS_H

/*
 * Small helpers shared by the board's register-level code (stm32h743xx.h, cortexm7.h, gpio_pins.c,
 * hal_*.c and drv/hal_*.c): ENABLE/DISABLE, SET/RESET and the register bit macros below.
 * Board-only; the application doesn't include it.
 *
 * Docs: RM0433 "Documentation conventions" (register access types: rw, rc_w1, w1c...).
 */


#include <stdint.h>

//Short volatile for register struct fields: hardware can change them, so every access must reach memory
#define __vol volatile

//On/off values
#define ENABLE                              1
#define DISABLE                             0

//Flag states
#define SET                                 ENABLE
#define RESET                               DISABLE

//Register bit helpers. offset = bit position; mask = field width as a right-aligned
//mask (0x3 for a 2-bit field). WRITE_REG clears the field, then sets it to value.
//All are read-modify-write (not atomic), and READ_BIT/READ_BITS return the bits in place
//(not shifted down), so test them as zero / non-zero.
//Unsigned shifts: 1 << 31 on an int is undefined behaviour.
#define SET_BIT(reg,offset)                 ((reg) |=  (1UL << (offset)))
#define CLEAR_BIT(reg,offset)               ((reg) &=  ~(1UL << (offset)))
#define SET_BITS(reg,offset,value,mask)     ((reg) |=  ((uint32_t)((mask)&(value)) << (offset)))
#define CLEAR_BITS(reg,offset,mask)         ((reg) &= ~((uint32_t)(mask)       << (offset)))
#define WRITE_REG(reg,offset,value,mask)    do { CLEAR_BITS(reg,offset,mask); SET_BITS(reg,offset,value,mask);}while(0)
#define READ_BIT(reg,offset)                ((reg) & (1UL << (offset)))
#define READ_BITS(reg,offset,mask)          ((reg) & ((uint32_t)(mask) << (offset)))



#endif // REG_BITS_H
