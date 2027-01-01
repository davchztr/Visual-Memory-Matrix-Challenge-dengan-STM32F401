/**
 * @file    stm32f401xc.h (Host Mock Header for Automated Unit Testing)
 * @brief   Simulasi struktur register memory-mapped CMSIS STM32F401xC di RAM host
 *          agar seluruh kode produksi (peripherals.c, i2c_oled.c, game_fsm.c)
 *          dapat diuji secara otomatis di macOS/Linux tanpa mengubah 1 baris kode pun.
 */

#ifndef MOCK_STM32F401XC_H
#define MOCK_STM32F401XC_H

#include <stdint.h>

#define __IO volatile

typedef enum {
    EXTI0_IRQn   = 6,
    EXTI1_IRQn   = 7,
    EXTI2_IRQn   = 8,
    EXTI3_IRQn   = 9,
    EXTI4_IRQn   = 10,
    EXTI9_5_IRQn = 23,
    TIM3_IRQn    = 29
} IRQn_Type;

typedef struct {
    __IO uint32_t CR;
    __IO uint32_t PLLCFGR;
    __IO uint32_t CFGR;
    __IO uint32_t CIR;
    __IO uint32_t AHB1RSTR;
    __IO uint32_t AHB2RSTR;
    uint32_t      RESERVED0[2];
    __IO uint32_t APB1RSTR;
    __IO uint32_t APB2RSTR;
    uint32_t      RESERVED1[2];
    __IO uint32_t AHB1ENR;
    __IO uint32_t AHB2ENR;
    uint32_t      RESERVED2[2];
    __IO uint32_t APB1ENR;
    __IO uint32_t APB2ENR;
} RCC_TypeDef;

typedef struct {
    __IO uint32_t MODER;
    __IO uint32_t OTYPER;
    __IO uint32_t OSPEEDR;
    __IO uint32_t PUPDR;
    __IO uint32_t IDR;
    __IO uint32_t ODR;
    __IO uint32_t BSRR;
    __IO uint32_t LCKR;
    __IO uint32_t AFR[2];
} GPIO_TypeDef;

typedef struct {
    __IO uint32_t MEMRMP;
    __IO uint32_t PMC;
    __IO uint32_t EXTICR[4];
    uint32_t      RESERVED[2];
    __IO uint32_t CMPCR;
} SYSCFG_TypeDef;

typedef struct {
    __IO uint32_t IMR;
    __IO uint32_t EMR;
    __IO uint32_t RTSR;
    __IO uint32_t FTSR;
    __IO uint32_t SWIER;
    __IO uint32_t PR;
} EXTI_TypeDef;

typedef struct {
    __IO uint32_t CR1;
    __IO uint32_t CR2;
    __IO uint32_t SMCR;
    __IO uint32_t DIER;
    __IO uint32_t SR;
    __IO uint32_t EGR;
    __IO uint32_t CCMR1;
    __IO uint32_t CCMR2;
    __IO uint32_t CCER;
    __IO uint32_t CNT;
    __IO uint32_t PSC;
    __IO uint32_t ARR;
    uint32_t      RESERVED1;
    __IO uint32_t CCR1;
    __IO uint32_t CCR2;
    __IO uint32_t CCR3;
    __IO uint32_t CCR4;
    uint32_t      RESERVED2;
    __IO uint32_t DCR;
    __IO uint32_t DMAR;
} TIM_TypeDef;

typedef struct {
    __IO uint32_t SR;
    __IO uint32_t CR1;
    __IO uint32_t CR2;
    __IO uint32_t SMPR1;
    __IO uint32_t SMPR2;
    __IO uint32_t JOFR1;
    __IO uint32_t JOFR2;
    __IO uint32_t JOFR3;
    __IO uint32_t JOFR4;
    __IO uint32_t HTR;
    __IO uint32_t LTR;
    __IO uint32_t SQR1;
    __IO uint32_t SQR2;
    __IO uint32_t SQR3;
    __IO uint32_t JSQR;
    __IO uint32_t JDR1;
    __IO uint32_t JDR2;
    __IO uint32_t JDR3;
    __IO uint32_t JDR4;
    __IO uint32_t DR;
} ADC_TypeDef;

typedef struct {
    __IO uint32_t CSR;
    __IO uint32_t CCR;
    __IO uint32_t CDR;
} ADC_Common_TypeDef;

typedef struct {
    __IO uint32_t CR1;
    __IO uint32_t CR2;
    __IO uint32_t OAR1;
    __IO uint32_t OAR2;
    __IO uint32_t DR;
    __IO uint32_t SR1;
    __IO uint32_t SR2;
    __IO uint32_t CCR;
    __IO uint32_t TRISE;
    __IO uint32_t FLTR;
} I2C_TypeDef;

/* Bit Masks sesuai CMSIS stm32f401xc.h resmi */
#define RCC_CR_HSION            (1UL << 0)
#define RCC_CR_HSIRDY           (1UL << 1)
#define RCC_CR_HSITRIM_Pos  (3U)
#define RCC_CR_HSITRIM      (0x1FUL << RCC_CR_HSITRIM_Pos)
#define RCC_CFGR_SW             (3UL << 0)
#define RCC_CFGR_HPRE           (0xFUL << 4)
#define RCC_CFGR_PPRE1          (7UL << 10)
#define RCC_CFGR_PPRE2          (7UL << 13)
#define RCC_AHB1ENR_GPIOAEN     (1UL << 0)
#define RCC_AHB1ENR_GPIOBEN     (1UL << 1)
#define RCC_APB1ENR_TIM3EN      (1UL << 1)
#define RCC_APB1ENR_TIM4EN      (1UL << 2)
#define RCC_APB1ENR_I2C1EN      (1UL << 21)
#define RCC_APB2ENR_ADC1EN      (1UL << 8)
#define RCC_APB2ENR_SYSCFGEN    (1UL << 14)

#define TIM_CR1_CEN             (1UL << 0)
#define TIM_CR1_ARPE            (1UL << 7)
#define TIM_DIER_UIE            (1UL << 0)
#define TIM_SR_UIF              (1UL << 0)
#define TIM_EGR_UG              (1UL << 0)
#define TIM_CCMR2_OC3PE         (1UL << 3)
#define TIM_CCER_CC3E           (1UL << 8)

#define ADC_CCR_ADCPRE          (3UL << 16)
#define ADC_SR_EOC              (1UL << 1)
#define ADC_CR2_ADON            (1UL << 0)
#define ADC_CR2_SWSTART         (1UL << 30)

#define I2C_CR1_PE              (1UL << 0)
#define I2C_CR1_START           (1UL << 8)
#define I2C_CR1_STOP            (1UL << 9)
#define I2C_CR1_SWRST           (1UL << 15)
#define I2C_SR1_SB              (1UL << 0)
#define I2C_SR1_ADDR            (1UL << 1)
#define I2C_SR1_BTF             (1UL << 2)
#define I2C_SR1_TXE             (1UL << 7)
#define I2C_SR1_AF              (1UL << 10)
#define I2C_SR2_BUSY            (1UL << 1)

/* Instance periferal mock di RAM */
extern RCC_TypeDef        mock_rcc;
extern GPIO_TypeDef       mock_gpioa;
extern GPIO_TypeDef       mock_gpiob;
extern SYSCFG_TypeDef     mock_syscfg;
extern EXTI_TypeDef       mock_exti;
extern TIM_TypeDef        mock_tim3;
extern TIM_TypeDef        mock_tim4;
extern ADC_TypeDef        mock_adc1;
extern ADC_Common_TypeDef mock_adc_common;
extern I2C_TypeDef        mock_i2c1;

extern uint32_t           mock_nvic_enabled;
extern uint8_t            mock_nvic_prio[64];
extern uint8_t            mock_irq_disabled;

#define RCC     (&mock_rcc)
#define GPIOA   (&mock_gpioa)
#define GPIOB   (&mock_gpiob)
#define SYSCFG  (&mock_syscfg)
#define EXTI    (&mock_exti)
#define TIM3    (&mock_tim3)
#define TIM4    (&mock_tim4)
#define ADC1    (&mock_adc1)
#define ADC     (&mock_adc_common)
#define I2C1    (&mock_i2c1)

static inline void NVIC_SetPriority(IRQn_Type irqn, uint32_t priority)
{
    if ((int)irqn >= 0 && (int)irqn < 64) {
        mock_nvic_prio[(int)irqn] = (uint8_t)priority;
    }
}

static inline void NVIC_EnableIRQ(IRQn_Type irqn)
{
    if ((int)irqn >= 0 && (int)irqn < 32) {
        mock_nvic_enabled |= (1UL << (uint32_t)irqn);
    }
}

static inline void __disable_irq(void) { mock_irq_disabled = 1U; }
static inline void __enable_irq(void)  { mock_irq_disabled = 0U; }
static inline void __WFI(void)         { }

#endif /* MOCK_STM32F401XC_H */
