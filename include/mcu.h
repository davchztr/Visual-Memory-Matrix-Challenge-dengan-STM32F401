/**
 * @file    mcu.h
 * @brief   Pemilih header CMSIS perangkat sesuai target build.
 *
 *  - Target utama (default)        : STM32F401CCU6 BlackPill -> stm32f401xc.h
 *  - Target simulasi (TARGET_F103) : STM32F103C8 Blue Pill di Wokwi -> stm32f1xx.h
 *
 * Seluruh logika permainan (game_fsm.c) dan driver I2C/OLED (i2c_oled.c) dipakai
 * bersama oleh kedua target; hanya lapisan periferal (RCC, GPIO, ADC, routing EXTI)
 * yang berbeda: src/peripherals.c (F401) dan src/sim_f103/peripherals_f103.c (F103).
 */

#ifndef MCU_H
#define MCU_H

#if defined(TARGET_F103)
#include "stm32f1xx.h"
#else
#include "stm32f401xc.h"
#endif

#endif /* MCU_H */
