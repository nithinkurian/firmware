#ifndef HAL_PROCESSOR_FAULTS_H
#define HAL_PROCESSOR_FAULTS_H

//Enables the separate MemManage, BusFault and UsageFault handlers (otherwise every fault is a
//HardFault) and divide-by-zero trapping. Each handler prints a fault report and blinks the red LED.
//The pc version does nothing: the host OS reports crashes.
void enable_processor_faults(void);

#endif // HAL_PROCESSOR_FAULTS_H
