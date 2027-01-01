/**
 * @file    test_firmware.c
 * @brief   Unit test otomatis untuk memverifikasi seluruh konfigurasi register,
 *          LED_WriteMask (BSRR), timer TIM3 & TIM4 PWM, I2C1 + SSD1306, ADC1 seed,
 *          debounce non-blocking 20 ms, dan alur lengkap FSM permainan.
 */

#include <stdio.h>
#include <string.h>
#include <assert.h>

#include "stm32f401xc.h"
#include "board_pins.h"
#include "peripherals.h"
#include "i2c_oled.h"
#include "game_fsm.h"

RCC_TypeDef        mock_rcc;
GPIO_TypeDef       mock_gpioa;
GPIO_TypeDef       mock_gpiob;
SYSCFG_TypeDef     mock_syscfg;
EXTI_TypeDef       mock_exti;
TIM_TypeDef        mock_tim3;
TIM_TypeDef        mock_tim4;
ADC_TypeDef        mock_adc1;
ADC_Common_TypeDef mock_adc_common;
I2C_TypeDef        mock_i2c1;

uint32_t           mock_nvic_enabled = 0UL;
uint8_t            mock_nvic_prio[64];
uint8_t            mock_irq_disabled = 0U;

/* Helper: mengambil status 8-bit LED dari nilai BSRR terakhir yang ditulis */
static uint8_t Decode_LED_State(uint8_t prev_state)
{
    uint8_t  out   = prev_state;
    uint32_t b_bsr = GPIOB->BSRR;
    uint32_t a_bsr = GPIOA->BSRR;
    uint8_t  i;

    for (i = 0U; i < 4U; i++) {
        if (b_bsr & (1UL << (12U + i)))        out |=  (uint8_t)(1U << i);
        if (b_bsr & (1UL << (12U + i + 16U)))  out &= (uint8_t)~(1U << i);
    }
    for (i = 0U; i < 3U; i++) {
        if (a_bsr & (1UL << (8U + i)))         out |=  (uint8_t)(1U << (4U + i));
        if (a_bsr & (1UL << (8U + i + 16U)))   out &= (uint8_t)~(1U << (4U + i));
    }
    if (b_bsr & (1UL << 5U))                   out |=  (uint8_t)(1U << 7U);
    if (b_bsr & (1UL << (5U + 16U)))           out &= (uint8_t)~(1U << 7U);

    return out;
}

static void Sim_AdvanceTicks(uint32_t ms)
{
    uint32_t t;
    for (t = 0UL; t < ms; t++) {
        TIM3->SR |= TIM_SR_UIF;
        TIM3_IRQHandler();
    }
}

/* EXTI_PR di hardware bersifat rc_w1 (tulis 1 = hapus). Mock hanya variabel biasa, jadi
 * pending flag diset tepat untuk satu jalur lalu dibersihkan setelah ISR selesai. */
static void Sim_TriggerEXTI(uint8_t pin)
{
    EXTI->PR = (1UL << pin);
    if (pin == 0U)      EXTI0_IRQHandler();
    else if (pin == 1U) EXTI1_IRQHandler();
    else if (pin == 2U) EXTI2_IRQHandler();
    else if (pin == 3U) EXTI3_IRQHandler();
    else if (pin == 4U) EXTI4_IRQHandler();
    else                EXTI9_5_IRQHandler();
    EXTI->PR = 0UL;
}

static void Sim_ValidButtonClick(uint8_t pin)
{
    /* Tekan tombol (aktif-rendah -> bit IDR = 0) + picu EXTI falling edge */
    GPIOA->IDR &= ~(1UL << pin);
    Sim_TriggerEXTI(pin);
    /* Tahan stabil 20 ms */
    Sim_AdvanceTicks(20UL);
    /* Lepas tombol (bit IDR kembali 1) dan tunggu stabil 20 ms */
    GPIOA->IDR |= (1UL << pin);
    Sim_AdvanceTicks(20UL);
}

static void Reset_Mocks(void)
{
    memset(&mock_rcc, 0, sizeof(mock_rcc));
    memset(&mock_gpioa, 0, sizeof(mock_gpioa));
    memset(&mock_gpiob, 0, sizeof(mock_gpiob));
    memset(&mock_syscfg, 0, sizeof(mock_syscfg));
    memset(&mock_exti, 0, sizeof(mock_exti));
    memset(&mock_tim3, 0, sizeof(mock_tim3));
    memset(&mock_tim4, 0, sizeof(mock_tim4));
    memset(&mock_adc1, 0, sizeof(mock_adc1));
    memset(&mock_adc_common, 0, sizeof(mock_adc_common));
    memset(&mock_i2c1, 0, sizeof(mock_i2c1));
    memset(mock_nvic_prio, 0xFF, sizeof(mock_nvic_prio));

    mock_nvic_enabled = 0UL;
    mock_irq_disabled = 0U;

    /* Kondisi perangkat keras siap setelah reset */
    mock_rcc.CR    = RCC_CR_HSION | RCC_CR_HSIRDY;
    mock_gpioa.IDR = 0x00FFUL;  /* PA0..PA7 HIGH (dilepas, pull-up) */
    mock_adc1.SR   = ADC_SR_EOC;
    mock_adc1.DR   = 0x07ADUL;
    mock_i2c1.SR1  = I2C_SR1_SB | I2C_SR1_ADDR | I2C_SR1_TXE | I2C_SR1_BTF;
    mock_i2c1.SR2  = 0UL;
}

int main(void)
{
    uint16_t m;
    const GameContext_t *ctx;

    printf("=== [1/6] Uji Konfigurasi Register RCC & GPIO ===\n");
    Reset_Mocks();
    RCC_Init();
    assert((RCC->AHB1ENR & (RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN)) ==
           (RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIOBEN));
    assert((RCC->APB1ENR & (RCC_APB1ENR_TIM3EN | RCC_APB1ENR_TIM4EN | RCC_APB1ENR_I2C1EN)) ==
           (RCC_APB1ENR_TIM3EN | RCC_APB1ENR_TIM4EN | RCC_APB1ENR_I2C1EN));
    assert((RCC->APB2ENR & (RCC_APB2ENR_ADC1EN | RCC_APB2ENR_SYSCFGEN)) ==
           (RCC_APB2ENR_ADC1EN | RCC_APB2ENR_SYSCFGEN));

    GPIO_Init();
    /* PA0..PA7 wajib Input (MODER=00) + Pull-Up (PUPDR=01 -> 0x5555 pada 16 bit bawah) */
    assert((GPIOA->MODER & 0xFFFFUL) == 0x0000UL);
    assert((GPIOA->PUPDR & 0xFFFFUL) == 0x5555UL);
    /* PB6 & PB7 wajib AF4 Open-Drain */
    assert(((GPIOB->MODER >> 12U) & 0xFUL) == 0xAUL);
    assert(((GPIOB->OTYPER >> 6U) & 0x3UL) == 0x3UL);
    assert(((GPIOB->AFR[0] >> 24U) & 0xFFUL) == 0x44UL);
    /* PB8 wajib AF2 Push-Pull (TIM4_CH3) */
    assert(((GPIOB->MODER >> 16U) & 0x3UL) == 0x2UL);
    assert((GPIOB->OTYPER & (1UL << 8U)) == 0UL);
    assert((GPIOB->AFR[1] & 0xFUL) == 0x2UL);
    /* PB0 wajib Analog Floating (MODER=11, PUPDR=00) */
    assert((GPIOB->MODER & 0x3UL) == 0x3UL);
    assert((GPIOB->PUPDR & 0x3UL) == 0x0UL);

    printf("=== [2/6] Uji Atomik LED_WriteMask (256 Kombinasi BSRR) ===\n");
    for (m = 0U; m < 256U; m++) {
        LED_WriteMask((uint8_t)m);
        assert(Decode_LED_State(0x5AU) == (uint8_t)m);
    }

    printf("=== [3/6] Uji Register TIM3 (Tick 1 ms) & TIM4 PWM Buzzer ===\n");
    TIM3_Init();
    assert(TIM3->PSC == 15UL);
    assert(TIM3->ARR == 999UL);
    assert((TIM3->DIER & TIM_DIER_UIE) != 0UL);
    assert((TIM3->CR1 & TIM_CR1_CEN) != 0UL);

    TIM4_PWM_Init();
    assert(TIM4->PSC == 15UL);
    assert(TIM4->CCR3 == 0UL);
    assert((TIM4->CCER & TIM_CCER_CC3E) != 0UL);

    /* Verifikasi nilai ARR & CCR3 tepat sesuai perhitungan Subbab 4.4.5 */
    Buzzer_PlayTone(1000U, 40U);
    assert(TIM4->ARR == 999UL && TIM4->CCR3 == 500UL);
    Buzzer_PlayTone(1500U, 50U);
    assert(TIM4->ARR == 666UL && TIM4->CCR3 == 333UL);
    Buzzer_PlayTone(2000U, 180U);
    assert(TIM4->ARR == 499UL && TIM4->CCR3 == 250UL);
    Buzzer_PlayTone(300U, 500U);
    assert(TIM4->ARR == 3332UL && TIM4->CCR3 == 1666UL);
    /* Pastikan buzzer mati otomatis setelah 500 tick TIM3 */
    Sim_AdvanceTicks(500UL);
    assert(TIM4->CCR3 == 0UL);

    printf("=== [4/6] Uji Register I2C1 (100 kHz), Proteksi NACK, & OLED Dirty Page ===\n");
    I2C1_Init();
    assert(I2C1->CR2 == 16UL);
    assert(I2C1->CCR == 80UL);
    assert(I2C1->TRISE == 17UL);
    assert((I2C1->CR1 & I2C_CR1_PE) != 0UL);

    assert(OLED_Init() == 0);
    assert(OLED_GetDirtyMask() == 0x00U);
    OLED_DrawString(2U, 0U, "LVL:1");
    assert(OLED_GetDirtyMask() == (1U << 2U)); /* Hanya page 2 yang ditandai dirty! */
    assert(OLED_FlushDirtyPages() == 0);
    assert(OLED_GetDirtyMask() == 0x00U);

    /* Simulasi NACK (AF = 1): wajib membangkitkan STOP dan menghapus AF tanpa hang */
    mock_i2c1.SR1 = I2C_SR1_SB | I2C_SR1_AF;
    {
        uint8_t dummy = 0xAFU;
        assert(I2C1_WriteStream(OLED_I2C_ADDR7, 0x00U, &dummy, 1U) == -3);
        assert((I2C1->SR1 & I2C_SR1_AF) == 0UL);
        assert((I2C1->CR1 & I2C_CR1_STOP) != 0UL);
    }
    mock_i2c1.SR1 = I2C_SR1_SB | I2C_SR1_ADDR | I2C_SR1_TXE | I2C_SR1_BTF;

    printf("=== [5/6] Uji EXTI0..7, Prioritas NVIC, & Non-Blocking Debounce 20 ms ===\n");
    ADC1_Init();
    assert(((ADC1->SMPR2 >> 24U) & 0x7UL) == 0x4UL); /* SMP8 = 100 (84 siklus) */
    assert(ADC1->SQR3 == 8UL);

    EXTI_Init();
    assert(mock_nvic_prio[TIM3_IRQn] == 1U);
    assert(mock_nvic_prio[EXTI0_IRQn] == 2U);
    assert(mock_nvic_prio[EXTI9_5_IRQn] == 2U);
    assert((EXTI->FTSR & 0xFFUL) == 0xFFUL);
    assert((EXTI->IMR & 0xFFUL) == 0xFFUL);

    Buttons_ClearEvents();
    /* Uji pantulan singkat (glitch 10 ms lalu kembali HIGH): HARUS DIABAIKAN */
    GPIOA->IDR &= ~(1UL << 3U);
    Sim_TriggerEXTI(3U);
    Sim_AdvanceTicks(10UL);
    GPIOA->IDR |= (1UL << 3U);
    Sim_AdvanceTicks(15UL);
    assert(Buttons_ConsumeEvents() == 0x00U);

    /* Uji penekanan dengan 5x bouncing di awal lalu stabil 20 ms: TEPAT 1 EVENT */
    GPIOA->IDR &= ~(1UL << 6U);
    Sim_TriggerEXTI(6U);
    Sim_AdvanceTicks(2UL);
    Sim_TriggerEXTI(6U);
    Sim_AdvanceTicks(3UL);
    Sim_TriggerEXTI(6U);
    Sim_AdvanceTicks(15UL); /* Total 20 ms sejak edge pertama */
    assert(Buttons_ConsumeEvents() == (1U << 6U));
    /* Ditahan terus 50 ms lagi tidak boleh memicu event ganda */
    Sim_AdvanceTicks(50UL);
    assert(Buttons_ConsumeEvents() == 0x00U);
    /* Lepas tombol */
    GPIOA->IDR |= (1UL << 6U);
    Sim_AdvanceTicks(25UL);

    /* Tombol 6, 7, 8 berbagi EXTI9_5_IRQHandler: penekanan berurutan harus terbaca semua */
    Buttons_ClearEvents();
    Sim_ValidButtonClick(5U);
    Sim_ValidButtonClick(6U);
    Sim_ValidButtonClick(7U);
    assert(Buttons_ConsumeEvents() == 0xE0U);

    printf("=== [6/6] Uji End-to-End FSM Permainan (Level 1..7, Skor, Wrong, Timeout) ===\n");
    Game_Init();
    ctx = Game_GetContext();
    assert(ctx->state == STATE_IDLE);

    /* Mulai permainan dengan klik tombol PA0 */
    Sim_ValidButtonClick(0U);
    Game_Update();
    assert(ctx->state == STATE_SHOW_PATTERN);
    assert(ctx->level == 1U && ctx->target_count == 2U);
    assert(Game_Popcount8(ctx->target_mask) == 2U); /* Bebas duplikasi posisi! */

    /* Selesaikan SHOW_PATTERN (2 LED x 500 ms) -> ALL_ON_MASK (600 ms) -> INPUT_PHASE */
    Sim_AdvanceTicks(250UL); Game_Update();
    Sim_AdvanceTicks(250UL); Game_Update(); /* Masuk LED target ke-2 */
    assert(ctx->state == STATE_SHOW_PATTERN && ctx->show_index == 1U);
    Sim_AdvanceTicks(250UL); Game_Update();
    Sim_AdvanceTicks(250UL); Game_Update(); /* Masuk ALL_ON_MASK (0xFF) */
    assert(ctx->state == STATE_ALL_ON_MASK);
    assert(Decode_LED_State(0U) == 0xFFU);

    Sim_AdvanceTicks(250UL); Game_Update();
    Sim_AdvanceTicks(250UL); Game_Update();
    Sim_AdvanceTicks(100UL); Game_Update(); /* 600 ms habis -> INPUT_PHASE */
    assert(ctx->state == STATE_INPUT_PHASE);
    assert(Decode_LED_State(0xFFU) == 0x00U);
    assert(ctx->countdown_ms == 5000U);

    /* Uji fitur toggle (pilih tombol 0 lalu batalkan lagi tombol 0) */
    Sim_ValidButtonClick(0U);
    Game_Update();
    assert(ctx->player_mask == 0x01U);
    Sim_ValidButtonClick(0U);
    Game_Update();
    assert(ctx->player_mask == 0x00U && ctx->state == STATE_INPUT_PHASE);

    /* Pilih semua bit yang ada pada target_mask (jawaban BENAR) */
    {
        uint8_t target = ctx->target_mask;
        uint8_t b;
        for (b = 0U; b < 8U; b++) {
            if (target & (1U << b)) {
                Sim_ValidButtonClick(b);
                Game_Update();
            }
        }
    }
    /* Game_Update terakhir menaruh state = STATE_CHECK; panggil sekali lagi untuk evaluasi */
    assert(ctx->state == STATE_CHECK);
    {
        uint32_t expected_score = 10UL * 2UL + ((uint32_t)ctx->countdown_ms / 100UL);
        Game_Update();
        assert(ctx->state == STATE_SHOW_PATTERN);
        assert(ctx->level == 2U);
        assert(ctx->target_count == 3U);
        assert(ctx->time_limit_ms == 4600U);
        assert(ctx->score == expected_score);
        assert(ctx->high_score == expected_score);
        assert(Game_Popcount8(ctx->target_mask) == 3U);
    }

    /* Lewati SHOW_PATTERN (3 x 500 ms) dan ALL_ON_MASK (600 ms) pada Level 2 */
    {
        int step;
        for (step = 0; step < 9; step++) {
            Sim_AdvanceTicks(250UL);
            Game_Update();
        }
    }
    assert(ctx->state == STATE_INPUT_PHASE);

    /* Uji Timeout (habiskan sisa waktu Level 2 tanpa menyelesaikan pilihan) */
    {
        int step;
        for (step = 0; step < 20; step++) {
            Sim_AdvanceTicks(250UL);
            Game_Update();
        }
    }
    assert(ctx->state == STATE_GAME_OVER);
    assert(ctx->countdown_ms == 0U);
    assert(ctx->time_up == 1U);                     /* Game Over karena waktu habis    */
    assert(ctx->warn_played == 1U);                 /* Peringatan < 25% sekali saja    */
    assert(Decode_LED_State(0xFFU) == 0x00U);       /* Waktu habis: semua LED padam    */
    assert(ctx->high_score > 0UL);

    /* Tekan tombol untuk restart -> kembali ke STATE_IDLE dengan high_score tetap tersimpan */
    {
        uint32_t saved_high = ctx->high_score;
        Sim_ValidButtonClick(2U);
        Game_Update();
        assert(ctx->state == STATE_IDLE);
        assert(ctx->high_score == saved_high);
        assert(ctx->score == 0UL);                  /* Variabel lain di-reset (Tabel 4.2) */
        assert(ctx->level == 1U && ctx->target_count == 2U);
    }

    /* Jawaban SALAH: posisi target ditampilkan di LED lalu Game Over */
    Sim_ValidButtonClick(1U);
    Game_Update();
    {
        int step;
        for (step = 0; step < 9; step++) { Sim_AdvanceTicks(250UL); Game_Update(); }
    }
    assert(ctx->state == STATE_INPUT_PHASE);
    {
        uint8_t wrong = (uint8_t)(~ctx->target_mask);
        uint8_t b, picked = 0U;
        for (b = 0U; (b < 8U) && (picked < ctx->target_count); b++) {
            if (wrong & (1U << b)) { Sim_ValidButtonClick(b); Game_Update(); picked++; }
        }
    }
    Game_Update();
    assert(ctx->state == STATE_GAME_OVER && ctx->time_up == 0U);
    assert(Decode_LED_State(0x00U) == ctx->target_mask);

    /* OLED: render ulang dengan isi sama tidak boleh memicu pengiriman page */
    (void)OLED_FlushDirtyPages();
    OLED_ClearPage(7U);
    OLED_DrawString(7U, 4U, "SAME");
    (void)OLED_FlushDirtyPages();
    OLED_ClearPage(7U);
    OLED_DrawString(7U, 4U, "SAME");
    assert(OLED_GetDirtyMask() == 0x00U);

    printf("\nALL 6 TEST SUITES PASSED SUCCESSFULLY (0 ERRORS, 0 WARNINGS)!\n");
    return 0;
}
