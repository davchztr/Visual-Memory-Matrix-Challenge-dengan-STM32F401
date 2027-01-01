/**
 * @file    board_pins.h
 * @brief   Pemetaan pin perangkat keras dan konstanta parameter permainan
 *          Visual Memory Matrix Challenge (STM32F401CCU6 BlackPill - HSI 16 MHz).
 *
 * Selaras dengan Tabel 3.3, Skematik KiCad (Gambar 4.2), dan Subbab 4.4 Laporan Tugas Besar.
 */

#ifndef BOARD_PINS_H
#define BOARD_PINS_H

#include <stdint.h>

/* Mode pin diagnostik Logic Analyzer untuk pengujian Bab VI (0 = nonaktif, 1 = aktif) */
#ifndef ENABLE_LA_DIAG_PINS
#define ENABLE_LA_DIAG_PINS     0
#endif

/* ---------------- Konfigurasi Clock Sistem (Subbab 2.1 & 4.4.2) ---------------- */
#if defined(TARGET_F103)
/* Target simulasi Wokwi (STM32F103C8 Blue Pill): HSI 8 MHz, semua prescaler = /1 */
#define SYSCLK_HZ               8000000UL
#define PCLK1_HZ                8000000UL
#define PCLK1_MHZ               8U
#else
#define SYSCLK_HZ               16000000UL  /* Osilator internal HSI 16 MHz           */
#define PCLK1_HZ                16000000UL  /* Prescaler APB1 = /1 -> 16 MHz          */
#define PCLK1_MHZ               16U         /* Nilai FREQ pada I2C1->CR2              */
#endif
/* Kalibrasi HSI (RCC_CR HSITRIM[4:0], bawaan 16). Pada board ini HSI bawaan terukur
 * ~2,2% lebih lambat dari 16 MHz (tick 1,0224 ms); nilai 21 membuatnya ~16,0 MHz.
 * Nilai ini khusus untuk satu board: ukur ulang tick PB9 bila board diganti. */
#ifndef HSI_TRIM_VALUE
#define HSI_TRIM_VALUE          21UL
#endif
#define TIM_CNT_HZ              1000000UL   /* Frekuensi counter TIM3 & TIM4 (1 MHz)  */

/* Nilai register turunan (prescaler APB = /1 sehingga TIMCLK = PCLK1):
 *   PSC   = TIMCLK / 1 MHz - 1          (F401: 15, F103: 7)
 *   CCR   = PCLK1 / (2 x 100 kHz)       (F401: 80, F103: 40)   Persamaan (2.2)
 *   TRISE = 1000 ns x PCLK1 + 1         (F401: 17, F103: 9)    Persamaan (2.3) */
#define TIM_PSC_1MHZ            ((SYSCLK_HZ / TIM_CNT_HZ) - 1UL)
#define I2C_CCR_STD_100K        (PCLK1_HZ / (2UL * 100000UL))
#define I2C_TRISE_STD           ((uint32_t)PCLK1_MHZ + 1UL)

/* ---------------- Pemetaan Pin Hardware (Tabel 3.3 & Gambar 4.2) ---------------
 * Tombol 1..8 (aktif-rendah, pull-up internal) : PA0 .. PA7  -> EXTI0 .. EXTI7
 * LED 1..4    (aktif-tinggi, resistor 220 Ohm) : PB12 .. PB15 (bitmask 0..3)
 * LED 5..7    (aktif-tinggi, resistor 220 Ohm) : PA8 .. PA10  (bitmask 4..6)
 * LED 8       (aktif-tinggi, resistor 220 Ohm) : PB5          (bitmask 7)
 * OLED SSD1306 I2C1 (100 kHz, AF4 Open-Drain)  : PB6 (SCL), PB7 (SDA)
 * Passive Buzzer PWM (TIM4_CH3, AF2 Push-Pull) : PB8
 * Entropi Seed Acak (ADC1_IN8, Analog Floating): PB0
 * Pin Diagnostik Logic Analyzer (opsional)     : PB9 (probe TIM3), PB1 (probe EXTI)
 * ------------------------------------------------------------------------------- */
#define BTN_PORT_MASK           0x00FFUL    /* PA0..PA7                               */
#define NUM_CHANNELS            8U          /* 8 pasangan tombol dan LED              */

#define OLED_I2C_ADDR7          0x3CU       /* Alamat 7-bit SSD1306 (0x78 saat tulis) */

#define BUZZER_PORT_PIN         8U          /* PB8 -> TIM4_CH3 (AF2)                  */
#define ADC_SEED_PIN            0U          /* PB0 -> ADC1_IN8                        */
#define ADC_SEED_CHANNEL        8U          /* Kanal 8 ADC1                           */

#define LA_TICK_PIN             9U          /* PB9: toggle tiap 1 ms di TIM3 ISR      */
#define LA_EXTI_PIN             1U          /* PB1: pulsa selama eksekusi EXTI ISR    */
#define LA_LED_PIN              10U         /* PB10: probe serbaguna, lihat di bawah  */
/* Sumber sinyal PB10: 0 = toggle tiap nyala LED berubah (uji durasi 500/600 ms),
 *                     1 = toggle tiap tekanan tombol sah (uji debounce)          */
#ifndef LA_PB10_BUTTON_EVENT
#define LA_PB10_BUTTON_EVENT    1
#endif

/* ---------------- Parameter Pewaktuan & Permainan (Bab III & IV) --------------- */
#define DEBOUNCE_STABLE_MS      20U         /* Waktu stabil non-blocking debounce     */
#define SHOW_PATTERN_LED_MS     500U        /* Durasi nyala per LED target (FR-01)    */
#define ALL_ON_MASK_MS          600U        /* Durasi nyala 8 LED pengecoh (FR-02)    */

#define LEVEL_INIT              1U          /* Level awal permainan                   */
#define TARGET_COUNT_INIT       2U          /* Jumlah target LED pada Level 1         */
#define TARGET_COUNT_MAX        7U          /* Batas maksimum jumlah target LED       */

#define TIME_LIMIT_INIT_MS      5000U       /* Batas waktu memilih Level 1 (5.000 ms) */
#define TIME_LIMIT_STEP_MS      400U        /* Pengurangan waktu tiap naik level      */
#define TIME_LIMIT_MIN_MS       2000U       /* Batas waktu minimum memilih (2.000 ms) */

/* ---------------- Frekuensi & Durasi Nada Buzzer PWM (Subbab 4.4.5) ------------ */
#define TONE_CLICK_HZ           1000U       /* ARR = 999,  CCR3 = 500                 */
#define TONE_WARN_HZ            1500U       /* ARR = 666,  CCR3 = 333 (waktu < 25%)   */
#define TONE_LEVELUP_HZ         2000U       /* ARR = 499,  CCR3 = 250                 */
#define TONE_GAMEOVER_HZ        300U        /* ARR = 3332, CCR3 = 1666                */

#define TONE_CLICK_MS           40U
#define TONE_WARN_MS            50U
#define TONE_LEVELUP_MS         180U
#define TONE_GAMEOVER_MS        500U

#endif /* BOARD_PINS_H */
