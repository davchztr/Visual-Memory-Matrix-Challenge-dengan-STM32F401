/**
 * @file    peripherals.h
 * @brief   Antarmuka konfigurasi register periferal STM32F401CCU6:
 *          RCC, GPIO, BSRR LED, TIM3 (tick 1 ms), TIM4_CH3 (PWM), ADC1, EXTI, dan NVIC.
 */

#ifndef PERIPHERALS_H
#define PERIPHERALS_H

#include <stdint.h>
#include "board_pins.h"

/* Variabel bersama antara ISR dan loop utama (wajib volatile - Subbab 2.4) */
extern volatile uint32_t sys_tick_ms;
extern volatile uint8_t  debounce_cnt[NUM_CHANNELS];
extern volatile uint8_t  btn_event_mask;
extern volatile uint16_t buzzer_timer_ms;

/* Inisialisasi periferal berbasis register CMSIS (tanpa HAL/LL) */
void RCC_Init(void);
void GPIO_Init(void);
void TIM3_Init(void);
void TIM4_PWM_Init(void);
void ADC1_Init(void);
void EXTI_Init(void);

/* Fungsi kontrol I/O dan periferal */
void     LED_WriteMask(uint8_t mask);
void     Buzzer_PlayTone(uint16_t freq_hz, uint16_t duration_ms);
void     Buzzer_Stop(void);
uint16_t ADC1_ReadRaw(void);
uint32_t ADC1_GenerateSeed(uint32_t tick_entropy);

/* Pembacaan & penghapusan event tombol secara atomik (critical section) */
uint8_t  Buttons_ConsumeEvents(void);
void     Buttons_ClearEvents(void);

/* Pembacaan waktu milidetik saat ini */
uint32_t System_Millis(void);
void     System_DelayMs(uint32_t delay_ms);

/* Deklarasi prototipe ISR (dipetakan ke vector table startup_stm32f401xc.s) */
void TIM3_IRQHandler(void);
void EXTI0_IRQHandler(void);
void EXTI1_IRQHandler(void);
void EXTI2_IRQHandler(void);
void EXTI3_IRQHandler(void);
void EXTI4_IRQHandler(void);
void EXTI9_5_IRQHandler(void);

#endif /* PERIPHERALS_H */
