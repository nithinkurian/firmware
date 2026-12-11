#ifndef REG_BITS_H
#define REG_BITS_H

/*
 * Small helpers shared by the board's register-level code (stm32h743xx.h, cortexm7.h and the
 * drivers): ENABLE/DISABLE, SET/RESET and the register bit macros below. Board-only; the
 * application doesn't include it.
 *
 * Docs: RM0433 "Documentation conventions" (register access types: rw, rc_w1, w1c...).
 */


//Short volatile for register struct fields: hardware can change them, so every access must reach memory
#define __vol volatile

//en_or_di argument of the *_peri_clk_control and *_irq_interrupt_config driver functions
#define ENABLE                              1
#define DISABLE                             0

//Flag states
#define SET                                 ENABLE
#define RESET                               DISABLE

//pin_value of gpio_pin_write(): output high / low
#define GPIO_PIN_SET                        SET
#define GPIO_PIN_RESET                      RESET

//Register bit helpers for the drivers. offset = bit position; mask = field width as a right-aligned
//mask (0x3 for a 2-bit field). WRITE_REG clears the field, then sets it to value.
//All are read-modify-write (not atomic), and READ_BIT/READ_BITS return the bits in place
//(not shifted down), so test them as zero / non-zero.
#define SET_BIT(reg,offset)                 ((reg) |=  (1 << (offset)))
#define CLEAR_BIT(reg,offset)               ((reg) &=  ~(1 << (offset)))
#define SET_BITS(reg,offset,value,mask)     ((reg) |=  (((mask)&(value)) << (offset)))
#define CLEAR_BITS(reg,offset,mask)         ((reg) &= ~((mask)         << (offset)))
#define WRITE_REG(reg,offset,value,mask)    do { CLEAR_BITS(reg,offset,mask); SET_BITS(reg,offset,value,mask);}while(0)
#define READ_BIT(reg,offset)                ((reg) & (1 << (offset)))
#define READ_BITS(reg,offset,mask)          ((reg) & ((mask) << (offset)))



#endif // REG_BITS_H
