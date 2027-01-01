/**
 * @file    main.c
 * @brief   Program utama Visual Memory Matrix Challenge dengan STM32F401CCU6
 *          (Implementasi I2C1, TIM3 Interrupt, EXTI0..7, TIM4 PWM, ADC1, Bare-Metal CMSIS).
 *
 * Kelompok : Kemeja Kotak
 *   1. Mafud Triyasa Amanullah       (101032400202)
 *   2. Davindra Chesta Adabi Kuncoro (101032400210)
 *   3. Nafriza Hafiid Rahadian Rusman(101032430009)
 * Dosen    : Hasbi Ash Shiddieqy, S.T., M.T.
 */

#include "mcu.h"
#include "peripherals.h"
#include "i2c_oled.h"
#include "game_fsm.h"

/* Jeda stabilisasi catu daya OLED (~50 ms pada HSI 16 MHz). Memakai loop sederhana karena
 * TIM3 belum aktif pada tahap ini (urutan inisialisasi mengikuti Gambar 4.3). */
static void Startup_Delay(void)
{
    volatile uint32_t i;
    for (i = 0UL; i < 160000UL; i++) {
        /* tunggu */
    }
}

int main(void)
{
    /* 1. Clock: aktifkan HSI 16 MHz dan clock seluruh periferal (RCC) */
    RCC_Init();

    /* 2. GPIO: 8 tombol (pull-up), 8 LED (output), PB6/PB7 AF4, PB8 AF2, PB0 analog */
    GPIO_Init();

    /* 3. I2C1 100 kHz + inisialisasi OLED SSD1306 (alamat 0x3C) */
    Startup_Delay();
    I2C1_Init();
    (void)OLED_Init();

    /* 4. Timer: TIM3 tick 1 ms (interrupt) + TIM4_CH3 PWM buzzer */
    TIM3_Init();
    TIM4_PWM_Init();

    /* 5. EXTI0..EXTI7 + prioritas NVIC (TIM3 = 1, EXTI = 2) */
    EXTI_Init();

    /* ADC1 kanal 8 (PB0) untuk seed acak, dibaca saat permainan dimulai */
    ADC1_Init();

    /* 6. state = IDLE, level = 1, score = 0, LED padam */
    Game_Init();

    /* 7. Super-loop non-blocking (Gambar 4.3): ambil event tombol, jalankan FSM,
     *    perbarui page OLED yang berubah. CPU tidur (WFI) sampai interrupt berikutnya. */
    while (1) {
        Game_Update();
        __WFI();
    }
}
