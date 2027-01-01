/**
 * @file    peripherals_f103.c
 * @brief   Lapisan periferal KHUSUS SIMULASI Wokwi (STM32F103C8 Blue Pill).
 *
 * Wokwi belum menyimulasikan STM32F4, sehingga firmware yang SAMA (main.c, game_fsm.c,
 * i2c_oled.c, serta LED_WriteMask/Buzzer/TIM3/TIM4/ISR EXTI di peripherals.c) dikompilasi
 * untuk STM32F103. Register I2C, TIM, EXTI, dan BSRR pada F103 identik dengan F401, jadi
 * hanya fungsi berikut yang berbeda dan diimplementasikan di file ini:
 *   - RCC_Init   : bus F103 (APB2ENR IOPAEN/IOPBEN/AFIOEN/ADC1EN), HSI 8 MHz
 *   - GPIO_Init  : CRL/CRH 4 bit per pin (bukan MODER/OTYPER/PUPDR/AFR)
 *   - ADC1_Init / ADC1_ReadRaw : ADC F1 (kalibrasi + EXTSEL=SWSTART)
 *   - EXTI_Init  : routing pin lewat AFIO->EXTICR (bukan SYSCFG->EXTICR)
 * Ditambah log USART1 (TX PA9, 115200 baud) ke Serial Monitor Wokwi untuk uji otomatis.
 * Wokwi tidak memodelkan USART3, dan PA9 adalah LED6 di rangkaian asli, sehingga pada
 * simulasi LED6 dipindah ke PA11 (lihat LED_WriteMask dan diagram.json).
 *
 * Pemetaan pin SAMA dengan perangkat asli (Tabel 3.3): tombol PA0..PA7, LED PB12..PB15,
 * PA8..PA10, PB5, I2C1 PB6/PB7, buzzer PB8 (TIM4_CH3), seed PB0 (ADC1_IN8).
 * File ini TIDAK ikut dikompilasi pada build perangkat asli (env blackpill_f401cc).
 */

#include "mcu.h"
#include "peripherals.h"
#include "game_fsm.h"

/* Mode pin F1 (nibble CNF[1:0]:MODE[1:0]) */
#define F1_IN_ANALOG        0x0U    /* CNF=00 MODE=00                         */
#define F1_IN_FLOAT         0x4U    /* CNF=01 MODE=00                         */
#define F1_IN_PULL          0x8U    /* CNF=10 MODE=00 (+ODR=1 -> pull-up)     */
#define F1_OUT_PP_2MHZ      0x2U    /* CNF=00 MODE=10                         */
#define F1_AF_PP_2MHZ       0xAU    /* CNF=10 MODE=10                         */
#define F1_AF_OD_2MHZ       0xEU    /* CNF=11 MODE=10 (I2C wajib open-drain)  */

static void F1_PinMode(GPIO_TypeDef *port, uint32_t pin, uint32_t nibble)
{
    volatile uint32_t *cr = (pin < 8UL) ? &port->CRL : &port->CRH;
    uint32_t shift = (pin & 7UL) * 4UL;
    *cr = (*cr & ~(0xFUL << shift)) | (nibble << shift);
}

/* ---------------- Log USART1 (TX = PA9) ---------------- */
static void Uart_Putc(char c)
{
    uint32_t timeout = 20000UL;   /* jangan sampai log membuat program macet */
    while (((USART1->SR & USART_SR_TXE) == 0UL) && (--timeout > 0UL)) {
    }
    USART1->DR = (uint32_t)(uint8_t)c;
}

static void Uart_Puts(const char *s)
{
    while (*s != '\0') {
        Uart_Putc(*s++);
    }
}

static void Uart_PutU32(uint32_t v)
{
    char buf[11];
    int  n = 0;
    if (v == 0UL) {
        Uart_Putc('0');
        return;
    }
    while (v > 0UL) {
        buf[n++] = (char)('0' + (v % 10UL));
        v /= 10UL;
    }
    while (n > 0) {
        Uart_Putc(buf[--n]);
    }
}

static void Uart_PutHex8(uint8_t v)
{
    static const char hx[] = "0123456789ABCDEF";
    Uart_Puts("0x");
    Uart_Putc(hx[(v >> 4) & 0xFU]);
    Uart_Putc(hx[v & 0xFU]);
}

/**
 * @brief Dipanggil game_fsm.c (SIM_TRACE) setiap state atau pilihan pemain berubah.
 *        Contoh: "VMM state=INPUT_PHASE level=1 target=0x05 pick=0x01 score=0 high=0 time=4980"
 */
void Sim_TraceGame(const GameContext_t *g)
{
    static const char *const names[] = {
        "IDLE", "SHOW_PATTERN", "ALL_ON_MASK", "INPUT_PHASE", "CHECK", "GAME_OVER"
    };
    Uart_Puts("VMM state=");
    Uart_Puts(((uint32_t)g->state < 6UL) ? names[g->state] : "?");
    Uart_Puts(" level=");   Uart_PutU32(g->level);
    Uart_Puts(" target=");  Uart_PutHex8(g->target_mask);
    Uart_Puts(" pick=");    Uart_PutHex8(g->player_mask);
    Uart_Puts(" score=");   Uart_PutU32(g->score);
    Uart_Puts(" high=");    Uart_PutU32(g->high_score);
    Uart_Puts(" time=");    Uart_PutU32(g->countdown_ms);
    Uart_Puts(" timeup=");  Uart_PutU32(g->time_up);
    Uart_Puts("\r\n");
}

/* ============================================================================
 * RCC (RM0008): HSI 8 MHz sebagai SYSCLK, AHB/APB1/APB2 = /1, ADCPRE = /2 (4 MHz)
 * ============================================================================ */
void RCC_Init(void)
{
    /* Nilai reset F103 sudah sesuai: HSI 8 MHz sebagai SYSCLK, AHB/APB1/APB2 = /1,
     * ADCPRE = /2. RCC->CR dan RCC->CFGR sengaja TIDAK ditulis: Wokwi tidak
     * memodelkan bit status RCC (HSIRDY selalu 0), dan menulis register itu
     * membuat clock USART/ADC di simulator kacau (TXE tidak pernah aktif). */
    RCC->APB2ENR |= (RCC_APB2ENR_IOPAEN | RCC_APB2ENR_IOPBEN | RCC_APB2ENR_AFIOEN | RCC_APB2ENR_ADC1EN | RCC_APB2ENR_USART1EN);
    RCC->APB1ENR |= (RCC_APB1ENR_TIM3EN | RCC_APB1ENR_TIM4EN | RCC_APB1ENR_I2C1EN);
    (void)RCC->APB1ENR;
}

/* ============================================================================
 * GPIO (RM0008 CRL/CRH) + USART1 log
 * ============================================================================ */
void GPIO_Init(void)
{
    uint32_t i;

    /* Tombol PA0..PA7: input pull-up (CNF=10, ODR=1) */
    for (i = 0UL; i < 8UL; i++) {
        F1_PinMode(GPIOA, i, F1_IN_PULL);
    }
    GPIOA->ODR |= BTN_PORT_MASK;

    /* LED: PB12..PB15, PA8..PA10, PB5 sebagai output push-pull */
    for (i = 12UL; i <= 15UL; i++) {
        F1_PinMode(GPIOB, i, F1_OUT_PP_2MHZ);
    }
    F1_PinMode(GPIOA, 8UL,  F1_OUT_PP_2MHZ);   /* LED5 */
    F1_PinMode(GPIOA, 11UL, F1_OUT_PP_2MHZ);   /* LED6 (simulasi: PA11, asli: PA9) */
    F1_PinMode(GPIOA, 10UL, F1_OUT_PP_2MHZ);   /* LED7 */
    F1_PinMode(GPIOB, 5UL, F1_OUT_PP_2MHZ);
    LED_WriteMask(0x00U);

    /* I2C1 PB6/PB7: alternate function open-drain (pemetaan default, tanpa remap) */
    F1_PinMode(GPIOB, 6UL, F1_AF_OD_2MHZ);
    F1_PinMode(GPIOB, 7UL, F1_AF_OD_2MHZ);

    /* Buzzer PB8: TIM4_CH3 alternate function push-pull */
    F1_PinMode(GPIOB, BUZZER_PORT_PIN, F1_AF_PP_2MHZ);

    /* Seed PB0: analog (ADC1_IN8) */
    F1_PinMode(GPIOB, ADC_SEED_PIN, F1_IN_ANALOG);

#if ENABLE_LA_DIAG_PINS
    F1_PinMode(GPIOB, LA_TICK_PIN, F1_OUT_PP_2MHZ);
    F1_PinMode(GPIOB, LA_EXTI_PIN, F1_OUT_PP_2MHZ);
    GPIOB->BSRR = ((1UL << (LA_TICK_PIN + 16U)) | (1UL << (LA_EXTI_PIN + 16U)));
#endif

    /* USART1: PA9 TX (AF push-pull), hanya kirim, 115200 baud @ 8 MHz (APB2) */
    F1_PinMode(GPIOA, 9UL, F1_AF_PP_2MHZ);
    USART1->BRR = (SYSCLK_HZ + 57600UL) / 115200UL;   /* = 69 (0x45) */
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE;
    Uart_Puts("\r\nVMM boot: Visual Memory Matrix (simulasi STM32F103 Blue Pill, HSI 8 MHz)\r\n");
}

/* ============================================================================
 * ADC1 kanal 8 (PB0), konversi tunggal software trigger (RM0008 11.x)
 * ============================================================================ */
void ADC1_Init(void)
{
    volatile uint32_t d;

    ADC1->CR1   = 0UL;
    ADC1->SMPR2 = (ADC1->SMPR2 & ~(7UL << 24U)) | (4UL << 24U);  /* SMP8 = 41,5 siklus */
    ADC1->SQR1  = 0UL;                                          /* 1 konversi          */
    ADC1->SQR3  = (uint32_t)ADC_SEED_CHANNEL;                   /* kanal 8             */
    ADC1->CR2   = ADC_CR2_EXTSEL | ADC_CR2_EXTTRIG | ADC_CR2_ADON;   /* trigger = SWSTART */
    for (d = 0UL; d < 100UL; d++) {
    }
    ADC1->CR2 |= ADC_CR2_CAL;                                   /* kalibrasi           */
    for (d = 0UL; (d < 100000UL) && ((ADC1->CR2 & ADC_CR2_CAL) != 0UL); d++) {
    }
}

uint16_t ADC1_ReadRaw(void)
{
    uint32_t timeout = 10000UL;

    ADC1->CR2 |= ADC_CR2_SWSTART;
    while (((ADC1->SR & ADC_SR_EOC) == 0UL) && (timeout > 0UL)) {
        timeout--;
    }
    return (uint16_t)(ADC1->DR & 0x0FFFU);
}

/* ============================================================================
 * EXTI0..7 dari Port A lewat AFIO->EXTICR + prioritas NVIC (sama dengan F401)
 * ============================================================================ */
void EXTI_Init(void)
{
    AFIO->EXTICR[0] = 0x0000UL;     /* EXTI0..3 <- PA0..PA3 */
    AFIO->EXTICR[1] = 0x0000UL;     /* EXTI4..7 <- PA4..PA7 */

    EXTI->RTSR &= ~BTN_PORT_MASK;
    EXTI->FTSR |=  BTN_PORT_MASK;
    EXTI->PR    =  BTN_PORT_MASK;
    EXTI->IMR  |=  BTN_PORT_MASK;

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
