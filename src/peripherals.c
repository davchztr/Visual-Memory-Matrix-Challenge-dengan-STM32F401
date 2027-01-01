/**
 * @file    peripherals.c
 * @brief   Implementasi konfigurasi periferal tingkat register murni (CMSIS)
 *          berdasarkan Reference Manual RM0368 (STM32F401xB/C).
 */

#include "mcu.h"
#include "peripherals.h"

/* ---------------- Variabel Volatile Bersama ISR & Main Loop ---------------- */
volatile uint32_t sys_tick_ms                 = 0UL;
volatile uint8_t  debounce_cnt[NUM_CHANNELS]  = {0U};
volatile uint8_t  btn_event_mask              = 0U;
volatile uint16_t buzzer_timer_ms             = 0U;

/* Status latch internal untuk memastikan satu tekan = satu event (FSM Gambar 2.6) */
static volatile uint8_t btn_pressed_latch     = 0U;

/* ============================================================================
 * 1. KONFIGURASI RCC (RM0368 Section 6.3 - HSI 16 MHz, Semua Prescaler = /1)
 * ============================================================================ */
#if !defined(TARGET_F103)   /* Versi F103 (simulasi): sim_f103/peripherals_f103.c */
void RCC_Init(void)
{
    /* Pastikan osilator internal HSI 16 MHz aktif dan tunggu hingga stabil */
    RCC->CR |= RCC_CR_HSION;
    while ((RCC->CR & RCC_CR_HSIRDY) == 0UL) {
        /* Menunggu flag HSIRDY = 1 */
    }

    /* Kalibrasi halus frekuensi HSI agar tick 1 ms, PWM, dan SCL tepat (HSITRIM) */
    RCC->CR = (RCC->CR & ~RCC_CR_HSITRIM) | (HSI_TRIM_VALUE << RCC_CR_HSITRIM_Pos);

    /* Pilih HSI sebagai SYSCLK (SW = 00) dan set prescaler AHB, APB1, APB2 = /1 */
    RCC->CFGR &= ~(RCC_CFGR_SW | RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2);

    /* Aktifkan clock port GPIOA dan GPIOB pada bus AHB1 */
    RCC->AHB1ENR |= (RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN);

    /* Aktifkan clock TIM3 (tick 1 ms), TIM4 (PWM buzzer), dan I2C1 pada bus APB1 */
    RCC->APB1ENR |= (RCC_APB1ENR_TIM3EN | RCC_APB1ENR_TIM4EN | RCC_APB1ENR_I2C1EN);

    /* Aktifkan clock ADC1 (random seed) dan SYSCFG (routing EXTI) pada bus APB2 */
    RCC->APB2ENR |= (RCC_APB2ENR_ADC1EN | RCC_APB2ENR_SYSCFGEN);

    /* Dummy read untuk sinkronisasi pipeline bus setelah pengaktifan clock periferal */
    (void)RCC->APB2ENR;
}
#endif /* !TARGET_F103 */

/* ============================================================================
 * 2. KONFIGURASI GPIO & BSRR LED (RM0368 Section 8.4)
 * ============================================================================ */
#if !defined(TARGET_F103)   /* Versi F103 (simulasi): sim_f103/peripherals_f103.c */
void GPIO_Init(void)
{
    uint32_t i;

    /* --- a. Tombol 1..8 pada PA0..PA7: Input (MODER=00) + Pull-Up (PUPDR=01) --- */
    for (i = 0UL; i < 8UL; i++) {
        GPIOA->MODER &= ~(3UL << (i * 2UL));        /* 00: Input mode             */
        GPIOA->PUPDR &= ~(3UL << (i * 2UL));
        GPIOA->PUPDR |=  (1UL << (i * 2UL));        /* 01: Internal pull-up       */
    }

    /* --- b. LED 1..4 pada PB12..PB15: Output Push-Pull (MODER=01, OTYPER=0) --- */
    for (i = 12UL; i <= 15UL; i++) {
        GPIOB->MODER   &= ~(3UL << (i * 2UL));
        GPIOB->MODER   |=  (1UL << (i * 2UL));      /* 01: General purpose output */
        GPIOB->OTYPER  &= ~(1UL << i);              /* 0 : Output push-pull       */
        GPIOB->OSPEEDR &= ~(3UL << (i * 2UL));      /* 00: Low speed              */
        GPIOB->PUPDR   &= ~(3UL << (i * 2UL));      /* 00: No pull-up/pull-down   */
    }

    /* --- c. LED 5..7 pada PA8..PA10: Output Push-Pull (MODER=01, OTYPER=0) --- */
    for (i = 8UL; i <= 10UL; i++) {
        GPIOA->MODER   &= ~(3UL << (i * 2UL));
        GPIOA->MODER   |=  (1UL << (i * 2UL));      /* 01: General purpose output */
        GPIOA->OTYPER  &= ~(1UL << i);              /* 0 : Output push-pull       */
        GPIOA->OSPEEDR &= ~(3UL << (i * 2UL));
        GPIOA->PUPDR   &= ~(3UL << (i * 2UL));
    }

    /* --- d. LED 8 pada PB5: Output Push-Pull (MODER=01, OTYPER=0) --- */
    GPIOB->MODER   &= ~(3UL << (5UL * 2UL));
    GPIOB->MODER   |=  (1UL << (5UL * 2UL));
    GPIOB->OTYPER  &= ~(1UL << 5UL);
    GPIOB->OSPEEDR &= ~(3UL << (5UL * 2UL));
    GPIOB->PUPDR   &= ~(3UL << (5UL * 2UL));

    /* Pastikan seluruh 8 LED padam saat awal sistem menyala */
    LED_WriteMask(0x00U);

    /* --- e. I2C1 pada PB6 (SCL) & PB7 (SDA): AF4, Open-Drain, Pull-Up --- */
    for (i = 6UL; i <= 7UL; i++) {
        GPIOB->MODER   &= ~(3UL << (i * 2UL));
        GPIOB->MODER   |=  (2UL << (i * 2UL));      /* 10: Alternate function     */
        GPIOB->OTYPER  |=  (1UL << i);              /* 1 : Open-drain (wajib I2C) */
        GPIOB->OSPEEDR &= ~(3UL << (i * 2UL));
        GPIOB->OSPEEDR |=  (2UL << (i * 2UL));      /* 10: Fast speed             */
        GPIOB->PUPDR   &= ~(3UL << (i * 2UL));
        GPIOB->PUPDR   |=  (1UL << (i * 2UL));      /* 01: Pull-up internal       */
    }
    /* Pilih AF4 (I2C1) pada GPIOB->AFR[0] (AFRL) untuk pin 6 (bit 27:24) & pin 7 (bit 31:28) */
    GPIOB->AFR[0] &= ~((0xFUL << 24U) | (0xFUL << 28U));
    GPIOB->AFR[0] |=  ((0x4UL << 24U) | (0x4UL << 28U));

    /* --- f. Passive Buzzer pada PB8: AF2 (TIM4_CH3), Push-Pull --- */
    GPIOB->MODER   &= ~(3UL << (BUZZER_PORT_PIN * 2UL));
    GPIOB->MODER   |=  (2UL << (BUZZER_PORT_PIN * 2UL)); /* 10: Alternate function */
    GPIOB->OTYPER  &= ~(1UL << BUZZER_PORT_PIN);         /* 0 : Push-pull          */
    GPIOB->OSPEEDR &= ~(3UL << (BUZZER_PORT_PIN * 2UL));
    GPIOB->OSPEEDR |=  (1UL << (BUZZER_PORT_PIN * 2UL)); /* 01: Medium speed       */
    GPIOB->PUPDR   &= ~(3UL << (BUZZER_PORT_PIN * 2UL));
    /* Pilih AF2 (TIM4_CH3) pada GPIOB->AFR[1] (AFRH) untuk pin 8 (bit 3:0) */
    GPIOB->AFR[1]  &= ~(0xFUL << 0U);
    GPIOB->AFR[1]  |=  (0x2UL << 0U);

    /* --- g. Kanal Entropi Seed pada PB0: Analog Mode (MODER=11), Floating --- */
    GPIOB->MODER |=  (3UL << (ADC_SEED_PIN * 2UL));      /* 11: Analog mode        */
    GPIOB->PUPDR &= ~(3UL << (ADC_SEED_PIN * 2UL));      /* 00: Floating (tanpa R) */

#if ENABLE_LA_DIAG_PINS
    /* Pin probe Logic Analyzer Bab VI: PB9 (tick TIM3) dan PB1 (durasi/latensi EXTI) */
    GPIOB->MODER  &= ~((3UL << (LA_TICK_PIN * 2UL)) | (3UL << (LA_EXTI_PIN * 2UL)));
    GPIOB->MODER  |=  ((1UL << (LA_TICK_PIN * 2UL)) | (1UL << (LA_EXTI_PIN * 2UL)));
    GPIOB->OTYPER &= ~((1UL << LA_TICK_PIN) | (1UL << LA_EXTI_PIN));
    GPIOB->BSRR    =  ((1UL << (LA_TICK_PIN + 16U)) | (1UL << (LA_EXTI_PIN + 16U)));

    /* PB10: probe perubahan LED atau tekanan sah (LA_PB10_BUTTON_EVENT) */
    GPIOB->MODER  &= ~(3UL << (LA_LED_PIN * 2UL));
    GPIOB->MODER  |=  (1UL << (LA_LED_PIN * 2UL));
    GPIOB->OTYPER &= ~(1UL << LA_LED_PIN);
    GPIOB->BSRR    =  (1UL << (LA_LED_PIN + 16U));
#endif
}
#endif /* !TARGET_F103 */

/**
 * @brief Menuliskan bitmask 8-bit ke 8 LED secara atomik menggunakan register BSRR.
 *        Bit 0..3 -> PB12..PB15 | Bit 4..6 -> PA8..PA10 | Bit 7 -> PB5
 */
void LED_WriteMask(uint8_t mask)
{
    uint32_t b_set = 0UL;
    uint32_t b_rst = 0UL;
    uint32_t a_set = 0UL;
    uint32_t a_rst = 0UL;
    uint8_t  i;

    /* Posisi 1..4 (bit 0..3) pada PB12..PB15 */
    for (i = 0U; i < 4U; i++) {
        if ((mask & (1U << i)) != 0U) {
            b_set |= (1UL << (12U + i));
        } else {
            b_rst |= (1UL << (12U + i));
        }
    }

    /* Posisi 5..7 (bit 4..6) pada PA8..PA10 */
    for (i = 0U; i < 3U; i++) {
        if ((mask & (1U << (4U + i))) != 0U) {
            a_set |= (1UL << (8U + i));
        } else {
            a_rst |= (1UL << (8U + i));
        }
    }

    /* Posisi 8 (bit 7) pada PB5 */
    if ((mask & (1U << 7U)) != 0U) {
        b_set |= (1UL << 5U);
    } else {
        b_rst |= (1UL << 5U);
    }

#if defined(TARGET_F103)
    /* Simulasi Wokwi: PA9 dipakai TX USART1 (log), jadi LED6 dipindah ke PA11.
     * USART3 (PB10) tidak dimodelkan Wokwi. Firmware F401 asli tetap PA9. */
    a_set = (a_set & ~(1UL << 9U)) | ((a_set & (1UL << 9U)) << 2U);
    a_rst = (a_rst & ~(1UL << 9U)) | ((a_rst & (1UL << 9U)) << 2U);
#endif

    /* Bit [15:0] = Set (BSy), Bit [31:16] = Reset (BRy) secara atomik */
    GPIOB->BSRR = (b_rst << 16U) | b_set;
    GPIOA->BSRR = (a_rst << 16U) | a_set;

#if ENABLE_LA_DIAG_PINS && !defined(TARGET_F103) && !LA_PB10_BUTTON_EVENT
    {
        static uint8_t last_mask = 0U;

        if (mask != last_mask) {
            last_mask = mask;
            if ((GPIOB->ODR & (1UL << LA_LED_PIN)) != 0UL) {
                GPIOB->BSRR = (1UL << (LA_LED_PIN + 16U));
            } else {
                GPIOB->BSRR = (1UL << LA_LED_PIN);
            }
        }
    }
#endif
}

/* ============================================================================
 * 3. KONFIGURASI TIM3 - TICK INTERRUPT 1 MS (RM0368 Section 13.4 & Subbab 4.4.2)
 *    f_CNT = 16 MHz / (15 + 1) = 1 MHz (1 us) | T_UEV = (999 + 1) * 1 us = 1,000 ms
 * ============================================================================ */
void TIM3_Init(void)
{
    TIM3->CR1  = 0UL;               /* Matikan counter selama konfigurasi         */
    TIM3->PSC  = TIM_PSC_1MHZ;              /* Prescaler 15 -> 16 MHz / 16 = 1 MHz        */
    TIM3->ARR  = 999UL;             /* Auto-reload 999 -> overflow tiap 1.000 us  */
    TIM3->CNT  = 0UL;               /* Reset nilai pencacah                       */
    TIM3->EGR  = TIM_EGR_UG;        /* Update generation agar PSC/ARR termuat     */
    TIM3->SR   = 0UL;               /* Bersihkan flag UIF akibat penulisan UG     */
    TIM3->DIER = TIM_DIER_UIE;      /* Aktifkan Update Interrupt Enable (UIE)     */
    TIM3->CR1  = TIM_CR1_CEN;       /* Jalankan counter TIM3                      */
}

/* ============================================================================
 * 4. KONFIGURASI TIM4 KANAL 3 - PWM BUZZER PB8 (RM0368 Section 13.4 & Subbab 4.4.5)
 * ============================================================================ */
void TIM4_PWM_Init(void)
{
    TIM4->CR1   = 0UL;
    TIM4->PSC   = TIM_PSC_1MHZ;             /* Basis frekuensi pencacah 1 MHz             */
    TIM4->ARR   = 999UL;            /* Default periode awal 1 kHz                 */
    TIM4->CCR3  = 0UL;              /* Duty cycle 0% saat diam (buzzer tidak bunyi)*/

    /* Kanal 3 sebagai output (CC3S=00), Preload aktif (OC3PE=1), PWM Mode 1 (OC3M=110) */
    TIM4->CCMR2 &= ~(0xFFUL << 0U);
    TIM4->CCMR2 |=  ((6UL << 4U) | TIM_CCMR2_OC3PE);

    /* Aktifkan sinyal keluaran Kanal 3 ke pin fisik PB8 */
    TIM4->CCER  |= TIM_CCER_CC3E;

    /* Muat shadow register lalu jalankan TIM4 dengan Auto-Reload Preload (ARPE) */
    TIM4->EGR   = TIM_EGR_UG;
    TIM4->SR    = 0UL;
    TIM4->CR1   = (TIM_CR1_ARPE | TIM_CR1_CEN);
}

void Buzzer_PlayTone(uint16_t freq_hz, uint16_t duration_ms)
{
    uint32_t arr_val;

    if ((freq_hz == 0U) || (duration_ms == 0U)) {
        Buzzer_Stop();
        return;
    }

    /* Rumus (2.7) & (2.8) dengan pembulatan terdekat:
     * ARR = round(1.000.000 / f_PWM) - 1, CCR3 = (ARR + 1) / 2 */
    arr_val = ((TIM_CNT_HZ + ((uint32_t)freq_hz / 2UL)) / (uint32_t)freq_hz) - 1UL;
    if (arr_val > 0xFFFFUL) {
        arr_val = 0xFFFFUL;
    }

    __disable_irq();
    TIM4->ARR       = arr_val;
    TIM4->CCR3      = (arr_val + 1UL) / 2UL;
    TIM4->EGR       = TIM_EGR_UG;   /* Terapkan frekuensi nada baru segera        */
    buzzer_timer_ms = duration_ms;
    __enable_irq();
}

void Buzzer_Stop(void)
{
    __disable_irq();
    TIM4->CCR3      = 0UL;          /* Duty cycle 0% -> keluaran PB8 logika 0     */
    buzzer_timer_ms = 0U;
    __enable_irq();
}

/* ============================================================================
 * 5. KONFIGURASI ADC1 KANAL 8 (PB0) - PEMBANGKIT SEED ACAK (RM0368 Section 11.13)
 * ============================================================================ */
#if !defined(TARGET_F103)   /* Versi F103 (simulasi): sim_f103/peripherals_f103.c */
void ADC1_Init(void)
{
    /* Prescaler ADC = /2 (ADCPRE = 00) -> f_ADC = 16 MHz / 2 = 8 MHz */
    ADC->CCR &= ~ADC_CCR_ADCPRE;

    /* Resolusi 12-bit (RES = 00), mode konversi tunggal */
    ADC1->CR1 = 0UL;

    /* Waktu sampling kanal 8 (SMP8 bit [26:24]) = 100 (84 siklus -> t_konv = 12 us) */
    ADC1->SMPR2 &= ~(7UL << 24U);
    ADC1->SMPR2 |=  (4UL << 24U);

    /* Panjang urutan reguler = 1 konversi (L[3:0] = 0000), urutan ke-1 = kanal 8 */
    ADC1->SQR1 = 0UL;
    ADC1->SQR3 = (uint32_t)ADC_SEED_CHANNEL;

    /* Nyalakan modul ADC1 (ADON = 1) */
    ADC1->CR2 = ADC_CR2_ADON;
}

uint16_t ADC1_ReadRaw(void)
{
    uint32_t timeout = 10000UL;

    /* Mulai konversi tunggal perangkat lunak (SWSTART = 1) */
    ADC1->CR2 |= ADC_CR2_SWSTART;

    /* Tunggu hingga konversi selesai (flag EOC = 1) dengan batas timeout */
    while (((ADC1->SR & ADC_SR_EOC) == 0UL) && (timeout > 0UL)) {
        timeout--;
    }

    /* Membaca ADC1->DR sekaligus membersihkan flag EOC secara otomatis */
    return (uint16_t)(ADC1->DR & 0x0FFFU);
}
#endif /* !TARGET_F103 */

/**
 * @brief Menggabungkan 4 bit LSB dari 16 konversi derau analog PB0 lalu
 *        mencampurnya (XOR) dengan waktu penekanan tombol pertama pemain (Subbab 2.6).
 */
uint32_t ADC1_GenerateSeed(uint32_t tick_entropy)
{
    uint32_t seed = 0UL;
    uint8_t  i;

    /* Gabungkan 4 bit terendah (paling berderau) dari 16 kali konversi */
    for (i = 0U; i < 16U; i++) {
        seed = (seed << 2U) ^ (uint32_t)(ADC1_ReadRaw() & 0x000FU);
    }

    /* Campur (XOR) dengan sys_tick_ms saat pemain pertama menekan tombol */
    return seed ^ tick_entropy;
}

/* ============================================================================
 * 6. KONFIGURASI EXTI0..EXTI7 & NVIC (RM0368 Section 7.2 & 10.3)
 * ============================================================================ */
#if !defined(TARGET_F103)   /* Versi F103 (simulasi): sim_f103/peripherals_f103.c */
void EXTI_Init(void)
{
    /* Hubungkan jalur EXTI0..3 (EXTICR[0]) dan EXTI4..7 (EXTICR[1]) ke Port A (0000) */
    SYSCFG->EXTICR[0] = 0x0000UL;
    SYSCFG->EXTICR[1] = 0x0000UL;

    /* Nonaktifkan pemicu tepi naik, aktifkan pemicu tepi turun (tombol aktif-rendah) */
    EXTI->RTSR &= ~BTN_PORT_MASK;
    EXTI->FTSR |=  BTN_PORT_MASK;

    /* Bersihkan seluruh pending flag EXTI0..7 sebelum membuka mask interupsi */
    EXTI->PR    =  BTN_PORT_MASK;
    EXTI->IMR  |=  BTN_PORT_MASK;

    /* Atur prioritas NVIC: TIM3 = 1 (tertinggi agar tick 1 ms presisi), EXTI = 2 */
    NVIC_SetPriority(TIM3_IRQn, 1U);
    NVIC_EnableIRQ(TIM3_IRQn);

    NVIC_SetPriority(EXTI0_IRQn, 2U);
    NVIC_SetPriority(EXTI1_IRQn, 2U);
    NVIC_SetPriority(EXTI2_IRQn, 2U);
    NVIC_SetPriority(EXTI3_IRQn, 2U);
    NVIC_SetPriority(EXTI4_IRQn, 2U);
    NVIC_SetPriority(EXTI9_5_IRQn, 2U);

    NVIC_EnableIRQ(EXTI0_IRQn);
    NVIC_EnableIRQ(EXTI1_IRQn);
    NVIC_EnableIRQ(EXTI2_IRQn);
    NVIC_EnableIRQ(EXTI3_IRQn);
    NVIC_EnableIRQ(EXTI4_IRQn);
    NVIC_EnableIRQ(EXTI9_5_IRQn);
}
#endif /* !TARGET_F103 */

/* ============================================================================
 * 7. HELPER CRITICAL SECTION & PEWAKTUAN SISTEM
 * ============================================================================ */
uint8_t Buttons_ConsumeEvents(void)
{
    uint8_t events;

    /* Critical section singkat agar tidak terjadi race condition dengan TIM3 ISR */
    __disable_irq();
    events         = btn_event_mask;
    btn_event_mask = 0U;
    __enable_irq();

    return events;
}

void Buttons_ClearEvents(void)
{
    __disable_irq();
    btn_event_mask = 0U;
    __enable_irq();
}

uint32_t System_Millis(void)
{
    return sys_tick_ms;
}

void System_DelayMs(uint32_t delay_ms)
{
    uint32_t start = sys_tick_ms;
    while ((sys_tick_ms - start) < delay_ms) {
        /* Menunggu non-blocking terhadap ISR di latar belakang */
    }
}

/* ============================================================================
 * 8. INTERRUPT SERVICE ROUTINES (Gambar 4.3 & Subbab 2.4 / 4.4.1)
 *    Kedua jenis ISR bebas dari pemanggilan I2C maupun delay pemblokir.
 * ============================================================================ */
static inline void EXTI_HandleLine(uint8_t line)
{
    uint32_t mask = (1UL << line);

    if ((EXTI->PR & mask) != 0UL) {
        EXTI->PR = mask;                    /* Hapus pending flag dengan menulis 1 */
        if (debounce_cnt[line] == 0U) {
            debounce_cnt[line] = DEBOUNCE_STABLE_MS;
        }
    }
}

void EXTI0_IRQHandler(void)
{
#if ENABLE_LA_DIAG_PINS
    GPIOB->BSRR = (1UL << LA_EXTI_PIN);
#endif
    EXTI_HandleLine(0U);
#if ENABLE_LA_DIAG_PINS
    GPIOB->BSRR = (1UL << (LA_EXTI_PIN + 16U));
#endif
}

void EXTI1_IRQHandler(void)
{
#if ENABLE_LA_DIAG_PINS
    GPIOB->BSRR = (1UL << LA_EXTI_PIN);
#endif
    EXTI_HandleLine(1U);
#if ENABLE_LA_DIAG_PINS
    GPIOB->BSRR = (1UL << (LA_EXTI_PIN + 16U));
#endif
}

void EXTI2_IRQHandler(void)
{
#if ENABLE_LA_DIAG_PINS
    GPIOB->BSRR = (1UL << LA_EXTI_PIN);
#endif
    EXTI_HandleLine(2U);
#if ENABLE_LA_DIAG_PINS
    GPIOB->BSRR = (1UL << (LA_EXTI_PIN + 16U));
#endif
}

void EXTI3_IRQHandler(void)
{
#if ENABLE_LA_DIAG_PINS
    GPIOB->BSRR = (1UL << LA_EXTI_PIN);
#endif
    EXTI_HandleLine(3U);
#if ENABLE_LA_DIAG_PINS
    GPIOB->BSRR = (1UL << (LA_EXTI_PIN + 16U));
#endif
}

void EXTI4_IRQHandler(void)
{
#if ENABLE_LA_DIAG_PINS
    GPIOB->BSRR = (1UL << LA_EXTI_PIN);
#endif
    EXTI_HandleLine(4U);
#if ENABLE_LA_DIAG_PINS
    GPIOB->BSRR = (1UL << (LA_EXTI_PIN + 16U));
#endif
}

void EXTI9_5_IRQHandler(void)
{
#if ENABLE_LA_DIAG_PINS
    GPIOB->BSRR = (1UL << LA_EXTI_PIN);
#endif
    /* Jalur EXTI5, EXTI6, dan EXTI7 berbagi satu handler (Subbab 2.4) */
    EXTI_HandleLine(5U);
    EXTI_HandleLine(6U);
    EXTI_HandleLine(7U);
#if ENABLE_LA_DIAG_PINS
    GPIOB->BSRR = (1UL << (LA_EXTI_PIN + 16U));
#endif
}

void TIM3_IRQHandler(void)
{
    uint8_t  i;
    uint32_t idr_snapshot;

    if ((TIM3->SR & TIM_SR_UIF) == 0UL) {
        return;
    }

    /* Hapus update interrupt flag (rc_w0: tulis 0 pada bit UIF, 1 pada bit lain) */
    TIM3->SR = (uint32_t)(~TIM_SR_UIF);

#if ENABLE_LA_DIAG_PINS
    /* Toggle PB9 setiap 1 ms (frekuensi gelombang kotak = 500 Hz, setengah periode = 1,000 ms) */
    if ((GPIOB->ODR & (1UL << LA_TICK_PIN)) != 0UL) {
        GPIOB->BSRR = (1UL << (LA_TICK_PIN + 16U));
    } else {
        GPIOB->BSRR = (1UL << LA_TICK_PIN);
    }
#endif

    /* 1. Basis waktu utama sistem 1 ms */
    sys_tick_ms++;

    /* 2. Pengatur durasi nada PWM passive buzzer secara non-blocking */
    if (buzzer_timer_ms > 0U) {
        buzzer_timer_ms--;
        if (buzzer_timer_ms == 0U) {
            TIM4->CCR3 = 0UL;               /* Matikan sinyal PWM saat durasi habis */
        }
    }

    /* 3. FSM non-blocking debounce untuk 8 tombol pada PA0..PA7 (Gambar 2.6) */
    idr_snapshot = GPIOA->IDR;
    for (i = 0U; i < NUM_CHANNELS; i++) {
        uint8_t bit_mask   = (uint8_t)(1U << i);
        uint8_t pin_is_low = ((idr_snapshot & (1UL << i)) == 0UL) ? 1U : 0U;

        if (debounce_cnt[i] > 0U) {
            debounce_cnt[i]--;
            if (debounce_cnt[i] == 0U) {
                if (pin_is_low != 0U) {
                    /* Pin stabil LOW selama 20 ms -> nyatakan Pressed bila belum ter-latch */
                    if ((btn_pressed_latch & bit_mask) == 0U) {
                        btn_pressed_latch |= bit_mask;
                        btn_event_mask    |= bit_mask;
#if ENABLE_LA_DIAG_PINS && !defined(TARGET_F103) && LA_PB10_BUTTON_EVENT
                        /* PB10 toggle = satu tekanan sah setelah debounce 20 ms */
                        if ((GPIOB->ODR & (1UL << LA_LED_PIN)) != 0UL) {
                            GPIOB->BSRR = (1UL << (LA_LED_PIN + 16U));
                        } else {
                            GPIOB->BSRR = (1UL << LA_LED_PIN);
                        }
#endif
                    }
                } else {
                    /* Pin kembali HIGH -> tombol telah dilepas (Released) */
                    btn_pressed_latch &= (uint8_t)(~bit_mask);
                }
            }
        } else {
            /* Saat tidak sedang debouncing, pantau pelepasan tombol agar siap tekan berikutnya */
            if ((pin_is_low == 0U) && ((btn_pressed_latch & bit_mask) != 0U)) {
                /* Jadwalkan verifikasi stabil pelepasan 20 ms (1 ms sudah berjalan di tick ini) */
                debounce_cnt[i] = (uint8_t)(DEBOUNCE_STABLE_MS - 1U);
            }
        }
    }
}
