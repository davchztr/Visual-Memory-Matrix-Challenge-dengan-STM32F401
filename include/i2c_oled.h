/**
 * @file    i2c_oled.h
 * @brief   Driver tingkat register I2C1 (Standard Mode 100 kHz) dan layar OLED
 *          0,96 inci SSD1306 (128x64 piksel, alamat 0x3C) dengan partial page update.
 */

#ifndef I2C_OLED_H
#define I2C_OLED_H

#include <stdint.h>

#define OLED_WIDTH              128U
#define OLED_HEIGHT             64U
#define OLED_PAGES              8U

/* Inisialisasi dan pengiriman transaksi I2C1 tingkat register */
void    I2C1_Init(void);
int8_t  I2C1_WriteStream(uint8_t slave_addr7, uint8_t ctrl_byte,
                         const uint8_t *data, uint16_t len);

/* Driver tampilan OLED SSD1306 berbasis framebuffer & dirty-page mask */
int8_t  OLED_Init(void);
void    OLED_ClearBuffer(void);
void    OLED_ClearPage(uint8_t page);
void    OLED_DrawString(uint8_t page, uint8_t col_px, const char *str);
void    OLED_DrawProgressBar(uint8_t page, uint16_t current_val, uint16_t max_val);
void    OLED_DrawBitmaskBoxes(uint8_t page, uint8_t mask);
uint8_t OLED_GetDirtyMask(void);
int8_t  OLED_FlushDirtyPages(void);

#endif /* I2C_OLED_H */
