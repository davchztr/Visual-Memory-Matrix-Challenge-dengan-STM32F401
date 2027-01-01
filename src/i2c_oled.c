/**
 * @file    i2c_oled.c
 * @brief   Implementasi komunikasi I2C1 Standard Mode (100 kHz) pada tingkat register
 *          (RM0368 Section 18.6) dan driver OLED SSD1306 128x64 (Datasheet SSD1306).
 */

#include "mcu.h"
#include "board_pins.h"
#include "i2c_oled.h"

#define I2C_CTRL_CMD            0x00U       /* Co = 0, D/C# = 0 -> byte perintah     */
#define I2C_CTRL_DATA           0x40U       /* Co = 0, D/C# = 1 -> byte data GDDRAM  */
#define I2C_TIMEOUT_CYCLES      25000UL     /* Batas tunggu flag agar bebas deadlock */

/* Framebuffer 128 x 8 page = 1.024 byte di SRAM (Subbab 2.2.1) */
static uint8_t oled_fb[OLED_PAGES][OLED_WIDTH];
/* Salinan isi GDDRAM yang terakhir benar-benar terkirim ke SSD1306. Sebuah page hanya
 * dikirim bila isinya berbeda dari salinan ini (partial page update, Subbab 2.2.1). */
static uint8_t oled_sent[OLED_PAGES][OLED_WIDTH];
static uint8_t oled_sent_valid = 0U;        /* 0 = isi layar belum diketahui         */

/* Font bitmap ASCII 5x7 (kode 0x20 ' ' s.d. 0x5A 'Z') disimpan di memori Flash */
static const uint8_t font5x7[][5] = {
    /* 0x20 ' ' */ {0x00, 0x00, 0x00, 0x00, 0x00},
    /* 0x21 '!' */ {0x00, 0x00, 0x5F, 0x00, 0x00},
    /* 0x22 '"' */ {0x00, 0x07, 0x00, 0x07, 0x00},
    /* 0x23 '#' */ {0x14, 0x7F, 0x14, 0x7F, 0x14},
    /* 0x24 '$' */ {0x24, 0x2A, 0x7F, 0x2A, 0x12},
    /* 0x25 '%' */ {0x23, 0x13, 0x08, 0x64, 0x62},
    /* 0x26 '&' */ {0x36, 0x49, 0x55, 0x22, 0x50},
    /* 0x27 '\''*/ {0x00, 0x05, 0x03, 0x00, 0x00},
    /* 0x28 '(' */ {0x00, 0x1C, 0x22, 0x41, 0x00},
    /* 0x29 ')' */ {0x00, 0x41, 0x22, 0x1C, 0x00},
    /* 0x2A '*' */ {0x14, 0x08, 0x3E, 0x08, 0x14},
    /* 0x2B '+' */ {0x08, 0x08, 0x3E, 0x08, 0x08},
    /* 0x2C ',' */ {0x00, 0x50, 0x30, 0x00, 0x00},
    /* 0x2D '-' */ {0x08, 0x08, 0x08, 0x08, 0x08},
    /* 0x2E '.' */ {0x00, 0x60, 0x60, 0x00, 0x00},
    /* 0x2F '/' */ {0x20, 0x10, 0x08, 0x04, 0x02},
    /* 0x30 '0' */ {0x3E, 0x51, 0x49, 0x45, 0x3E},
    /* 0x31 '1' */ {0x00, 0x42, 0x7F, 0x40, 0x00},
    /* 0x32 '2' */ {0x42, 0x61, 0x51, 0x49, 0x46},
    /* 0x33 '3' */ {0x21, 0x41, 0x45, 0x4B, 0x31},
    /* 0x34 '4' */ {0x18, 0x14, 0x12, 0x7F, 0x10},
    /* 0x35 '5' */ {0x27, 0x45, 0x45, 0x45, 0x39},
    /* 0x36 '6' */ {0x3C, 0x4A, 0x49, 0x49, 0x30},
    /* 0x37 '7' */ {0x01, 0x71, 0x09, 0x05, 0x03},
    /* 0x38 '8' */ {0x36, 0x49, 0x49, 0x49, 0x36},
    /* 0x39 '9' */ {0x06, 0x49, 0x49, 0x29, 0x1E},
    /* 0x3A ':' */ {0x00, 0x36, 0x36, 0x00, 0x00},
    /* 0x3B ';' */ {0x00, 0x56, 0x36, 0x00, 0x00},
    /* 0x3C '<' */ {0x08, 0x14, 0x22, 0x41, 0x00},
    /* 0x3D '=' */ {0x14, 0x14, 0x14, 0x14, 0x14},
    /* 0x3E '>' */ {0x00, 0x41, 0x22, 0x14, 0x08},
    /* 0x3F '?' */ {0x02, 0x01, 0x51, 0x09, 0x06},
    /* 0x40 '@' */ {0x32, 0x49, 0x79, 0x41, 0x3E},
    /* 0x41 'A' */ {0x7E, 0x11, 0x11, 0x11, 0x7E},
    /* 0x42 'B' */ {0x7F, 0x49, 0x49, 0x49, 0x36},
    /* 0x43 'C' */ {0x3E, 0x41, 0x41, 0x41, 0x22},
    /* 0x44 'D' */ {0x7F, 0x41, 0x41, 0x22, 0x1C},
    /* 0x45 'E' */ {0x7F, 0x49, 0x49, 0x49, 0x41},
    /* 0x46 'F' */ {0x7F, 0x09, 0x09, 0x09, 0x01},
    /* 0x47 'G' */ {0x3E, 0x41, 0x49, 0x49, 0x7A},
    /* 0x48 'H' */ {0x7F, 0x08, 0x08, 0x08, 0x7F},
    /* 0x49 'I' */ {0x00, 0x41, 0x7F, 0x41, 0x00},
    /* 0x4A 'J' */ {0x20, 0x40, 0x41, 0x3F, 0x01},
    /* 0x4B 'K' */ {0x7F, 0x08, 0x14, 0x22, 0x41},
    /* 0x4C 'L' */ {0x7F, 0x40, 0x40, 0x40, 0x40},
    /* 0x4D 'M' */ {0x7F, 0x02, 0x0C, 0x02, 0x7F},
    /* 0x4E 'N' */ {0x7F, 0x04, 0x08, 0x10, 0x7F},
    /* 0x4F 'O' */ {0x3E, 0x41, 0x41, 0x41, 0x3E},
    /* 0x50 'P' */ {0x7F, 0x09, 0x09, 0x09, 0x06},
    /* 0x51 'Q' */ {0x3E, 0x41, 0x51, 0x21, 0x5E},
    /* 0x52 'R' */ {0x7F, 0x09, 0x19, 0x29, 0x46},
    /* 0x53 'S' */ {0x46, 0x49, 0x49, 0x49, 0x31},
    /* 0x54 'T' */ {0x01, 0x01, 0x7F, 0x01, 0x01},
    /* 0x55 'U' */ {0x3F, 0x40, 0x40, 0x40, 0x3F},
    /* 0x56 'V' */ {0x1F, 0x20, 0x40, 0x20, 0x1F},
    /* 0x57 'W' */ {0x3F, 0x40, 0x38, 0x40, 0x3F},
    /* 0x58 'X' */ {0x63, 0x14, 0x08, 0x14, 0x63},
    /* 0x59 'Y' */ {0x07, 0x08, 0x70, 0x08, 0x07},
    /* 0x5A 'Z' */ {0x61, 0x51, 0x49, 0x45, 0x43}
};

/* ============================================================================
 * 1. KONFIGURASI PERIFERAL I2C1 (Subbab 2.2.1 & 4.4.3 - RM0368 Section 18.6)
 *    PCLK1 = 16 MHz, Standard Mode 100 kHz -> FREQ = 16, CCR = 80, TRISE = 17
 * ============================================================================ */
void I2C1_Init(void)
{
    /* Matikan periferal sebelum konfigurasi timing */
    I2C1->CR1 &= ~I2C_CR1_PE;

    /* Reset perangkat lunak periferal I2C1 untuk menjernihkan state bus */
    I2C1->CR1 |=  I2C_CR1_SWRST;
    I2C1->CR1 &= ~I2C_CR1_SWRST;

    /* Set frekuensi clock input APB1 dalam MHz (FREQ[5:0] = 16) */
    I2C1->CR2 = (uint32_t)PCLK1_MHZ;

    /* Mode Standard 100 kHz (F/S = 0): CCR = 16.000.000 / (2 * 100.000) = 80 */
    I2C1->CCR = I2C_CCR_STD_100K;   /* F401: 80, F103 (sim): 40 */

    /* Batas waktu naik maksimum Standard Mode (1.000 ns): TRISE = (1e-6 * 16e6) + 1 = 17 */
    I2C1->TRISE = I2C_TRISE_STD;    /* F401: 17, F103 (sim): 9 */

    /* Aktifkan periferal I2C1 (PE = 1) */
    I2C1->CR1 |= I2C_CR1_PE;
}

/**
 * @brief Mengirimkan satu transaksi burst I2C:
 *        START -> Addr+W (0x78) -> Ctrl Byte (0x00/0x40) -> Data[0..len-1] -> STOP.
 * @return 0 bila sukses (ACK), negatif bila timeout atau NACK (AF).
 */
int8_t I2C1_WriteStream(uint8_t slave_addr7, uint8_t ctrl_byte,
                        const uint8_t *data, uint16_t len)
{
    uint32_t timeout;
    uint16_t idx;

    /* 1. Pastikan bus tidak sedang sibuk (BUSY = 0 pada I2C_SR2) */
    timeout = I2C_TIMEOUT_CYCLES;
    while ((I2C1->SR2 & I2C_SR2_BUSY) != 0UL) {
        if (--timeout == 0UL) {
            I2C1_Init();    /* Pemulihan otomatis apabila jalur bus sempat terkunci */
            return -1;
        }
    }

    /* 2. Bangkitkan kondisi START dan tunggu flag SB = 1 */
    I2C1->CR1 |= I2C_CR1_START;
    timeout = I2C_TIMEOUT_CYCLES;
    while ((I2C1->SR1 & I2C_SR1_SB) == 0UL) {
        if (--timeout == 0UL) {
            return -2;
        }
    }

    /* 3. Kirim alamat 7-bit digeser kiri 1 bit + bit R/W = 0 (tulis -> 0x78) */
    I2C1->DR = (uint32_t)(slave_addr7 << 1U);
    timeout = I2C_TIMEOUT_CYCLES;
    while ((I2C1->SR1 & I2C_SR1_ADDR) == 0UL) {
        /* Periksa Acknowledge Failure (AF = 1 berarti NACK dari slave) */
        if ((I2C1->SR1 & I2C_SR1_AF) != 0UL) {
            I2C1->SR1 &= ~I2C_SR1_AF;
            I2C1->CR1 |=  I2C_CR1_STOP;
            return -3;
        }
        if (--timeout == 0UL) {
            I2C1->CR1 |= I2C_CR1_STOP;
            return -4;
        }
    }

    /* Hapus flag ADDR dengan urutan wajib: baca SR1 lalu baca SR2 (RM0368) */
    (void)I2C1->SR1;
    (void)I2C1->SR2;

    /* 4. Tunggu TXE = 1 lalu tulis byte kontrol SSD1306 (0x00 perintah / 0x40 data) */
    timeout = I2C_TIMEOUT_CYCLES;
    while ((I2C1->SR1 & I2C_SR1_TXE) == 0UL) {
        if ((I2C1->SR1 & I2C_SR1_AF) != 0UL) {
            I2C1->SR1 &= ~I2C_SR1_AF;
            I2C1->CR1 |=  I2C_CR1_STOP;
            return -5;
        }
        if (--timeout == 0UL) {
            I2C1->CR1 |= I2C_CR1_STOP;
            return -5;
        }
    }
    I2C1->DR = (uint32_t)ctrl_byte;

    /* 5. Kirim seluruh byte payload berurutan setiap kali TXE = 1 */
    for (idx = 0U; idx < len; idx++) {
        timeout = I2C_TIMEOUT_CYCLES;
        while ((I2C1->SR1 & I2C_SR1_TXE) == 0UL) {
            if ((I2C1->SR1 & I2C_SR1_AF) != 0UL) {
                I2C1->SR1 &= ~I2C_SR1_AF;
                I2C1->CR1 |=  I2C_CR1_STOP;
                return -6;
            }
            if (--timeout == 0UL) {
                I2C1->CR1 |= I2C_CR1_STOP;
                return -7;
            }
        }
        I2C1->DR = (uint32_t)data[idx];
    }

    /* 6. Tunggu Byte Transfer Finished (BTF = 1) sebelum membangkitkan STOP */
    timeout = I2C_TIMEOUT_CYCLES;
    while ((I2C1->SR1 & I2C_SR1_BTF) == 0UL) {
        if ((I2C1->SR1 & I2C_SR1_AF) != 0UL) {
            I2C1->SR1 &= ~I2C_SR1_AF;
            I2C1->CR1 |=  I2C_CR1_STOP;
            return -8;
        }
        if (--timeout == 0UL) {
            I2C1->CR1 |= I2C_CR1_STOP;
            return -8;
        }
    }

    /* 7. Bangkitkan kondisi STOP untuk mengakhiri transaksi */
    I2C1->CR1 |= I2C_CR1_STOP;
    return 0;
}

/* ============================================================================
 * 2. DRIVER OLED SSD1306 128x64 DENGAN PARTIAL PAGE UPDATE (Subbab 2.2.1)
 * ============================================================================ */
static void OLED_WriteByteFB(uint8_t page, uint8_t col, uint8_t val)
{
    if ((page < OLED_PAGES) && (col < OLED_WIDTH)) {
        oled_fb[page][col] = val;
    }
}

/* Orientasi layar: 1 = diputar 180 derajat (modul dipasang terbalik, pin di bawah),
 * 0 = tegak (pin di atas). Rangkaian asli F401 terbalik, diagram Wokwi tegak. */
#ifndef OLED_ROTATE_180
#if defined(TARGET_F103)
#define OLED_ROTATE_180     0
#else
#define OLED_ROTATE_180     1
#endif
#endif

int8_t OLED_Init(void)
{
    /* Rangkaian perintah inisialisasi standar SSD1306 128x64 (Subbab 2.2.1) */
    static const uint8_t init_cmds[] = {
        0xAEU,              /* Display OFF selama inisialisasi                     */
        0xD5U, 0x80U,       /* Rasio pembagi clock tampilan standar                */
        0xA8U, 0x3FU,       /* Multiplex ratio = 64 baris (0x3F)                   */
        0xD3U, 0x00U,       /* Display offset = 0                                  */
        0x40U,              /* Display start line = 0                              */
        0x8DU, 0x14U,       /* Aktifkan internal charge pump (wajib 3,3 V)         */
        0x20U, 0x00U,       /* Memory addressing mode: Horizontal Addressing       */
#if OLED_ROTATE_180
        0xA0U,              /* Segment re-map dibalik (putar 180 derajat)          */
        0xC0U,              /* COM scan direction dibalik (putar 180 derajat)      */
#else
        0xA1U,              /* Segment re-map (orientasi horizontal normal)        */
        0xC8U,              /* COM output scan direction (orientasi vertikal)      */
#endif
        0xDAU, 0x12U,       /* Konfigurasi pin hardware COM 128x64                 */
        0x81U, 0xCFU,       /* Kontras tampilan                                    */
        0xD9U, 0xF1U,       /* Pre-charge period                                   */
        0xDBU, 0x40U,       /* Level regulator VCOMH                               */
        0xA4U,              /* Tampilkan isi GDDRAM                                */
        0xA6U,              /* Normal display (1 = piksel menyala)                 */
        0xAFU               /* Display ON                                          */
    };
    int8_t status;

    OLED_ClearBuffer();
    oled_sent_valid = 0U;       /* Paksa pengiriman seluruh 8 page pertama kali */

    status = I2C1_WriteStream(OLED_I2C_ADDR7, I2C_CTRL_CMD,
                              init_cmds, (uint16_t)sizeof(init_cmds));
    if (status != 0) {
        return status;
    }

    return OLED_FlushDirtyPages();
}

void OLED_ClearBuffer(void)
{
    uint8_t p;
    for (p = 0U; p < OLED_PAGES; p++) {
        OLED_ClearPage(p);
    }
}

void OLED_ClearPage(uint8_t page)
{
    uint8_t x;
    if (page >= OLED_PAGES) {
        return;
    }
    for (x = 0U; x < OLED_WIDTH; x++) {
        OLED_WriteByteFB(page, x, 0x00U);
    }
}

void OLED_DrawString(uint8_t page, uint8_t col_px, const char *str)
{
    uint8_t x = col_px;

    if ((page >= OLED_PAGES) || (str == (const char *)0)) {
        return;
    }

    while ((*str != '\0') && ((uint16_t)x + 6U <= OLED_WIDTH)) {
        uint8_t ch = (uint8_t)(*str++);
        uint8_t k;

        /* Konversi huruf kecil a..z menjadi kapital A..Z agar hemat tabel Flash */
        if ((ch >= (uint8_t)'a') && (ch <= (uint8_t)'z')) {
            ch = (uint8_t)(ch - ((uint8_t)'a' - (uint8_t)'A'));
        }
        if ((ch < 0x20U) || (ch > 0x5AU)) {
            ch = (uint8_t)' ';
        }

        for (k = 0U; k < 5U; k++) {
            OLED_WriteByteFB(page, x++, font5x7[ch - 0x20U][k]);
        }
        OLED_WriteByteFB(page, x++, 0x00U); /* Spasi antar-karakter 1 piksel */
    }
}

void OLED_DrawProgressBar(uint8_t page, uint16_t current_val, uint16_t max_val)
{
    uint8_t  x;
    uint16_t fill_px = 0U;

    if (page >= OLED_PAGES) {
        return;
    }
    if (max_val > 0U) {
        if (current_val >= max_val) {
            fill_px = 120U;
        } else {
            fill_px = (uint16_t)(((uint32_t)current_val * 120UL) / (uint32_t)max_val);
        }
    }

    OLED_ClearPage(page);
    OLED_WriteByteFB(page, 3U, 0x7EU);      /* Bingkai kiri bar waktu  */
    for (x = 0U; x < 120U; x++) {
        uint8_t col_byte = (x < fill_px) ? 0x7EU : 0x42U;
        OLED_WriteByteFB(page, (uint8_t)(4U + x), col_byte);
    }
    OLED_WriteByteFB(page, 124U, 0x7EU);    /* Bingkai kanan bar waktu */
}

void OLED_DrawBitmaskBoxes(uint8_t page, uint8_t mask)
{
    uint8_t i, k;

    if (page >= OLED_PAGES) {
        return;
    }

    OLED_ClearPage(page);
    /* Gambar 8 kotak indikator LED 1..8 (masing-masing lebar 10 px, jarak 6 px) */
    for (i = 0U; i < 8U; i++) {
        uint8_t base_x = (uint8_t)(3U + (i * 16U));
        uint8_t active = ((mask & (1U << i)) != 0U) ? 1U : 0U;

        OLED_WriteByteFB(page, base_x, 0x7EU);
        for (k = 1U; k <= 8U; k++) {
            OLED_WriteByteFB(page, (uint8_t)(base_x + k), active ? 0x7EU : 0x42U);
        }
        OLED_WriteByteFB(page, (uint8_t)(base_x + 9U), 0x7EU);
    }
}

/* Bit ke-p = 1 bila isi page p di framebuffer berbeda dari yang terakhir terkirim */
uint8_t OLED_GetDirtyMask(void)
{
    uint8_t p, x, mask = 0U;

    for (p = 0U; p < OLED_PAGES; p++) {
        if (oled_sent_valid == 0U) {
            mask |= (uint8_t)(1U << p);
            continue;
        }
        for (x = 0U; x < OLED_WIDTH; x++) {
            if (oled_fb[p][x] != oled_sent[p][x]) {
                mask |= (uint8_t)(1U << p);
                break;
            }
        }
    }
    return mask;
}

/**
 * @brief Mengirimkan HANYA page GDDRAM yang berubah ke SSD1306 melalui I2C1.
 *        Satu page (128 byte) hanya memakan ~12 ms pada 100 kHz (Subbab 2.2.1).
 *        Wajib dipanggil di loop utama (di luar ISR).
 */
int8_t OLED_FlushDirtyPages(void)
{
    uint8_t p, x;
    uint8_t dirty = OLED_GetDirtyMask();

    if (dirty == 0U) {
        return 0;
    }

    for (p = 0U; p < OLED_PAGES; p++) {
        if ((dirty & (1U << p)) != 0U) {
            /* Set jendela kolom 0..127 dan page p..p pada Horizontal Addressing */
            uint8_t addr_cmds[6];
            int8_t  err;

            addr_cmds[0] = 0x21U;   /* Set Column Address */
            addr_cmds[1] = 0x00U;
            addr_cmds[2] = 0x7FU;
            addr_cmds[3] = 0x22U;   /* Set Page Address   */
            addr_cmds[4] = p;
            addr_cmds[5] = p;

            err = I2C1_WriteStream(OLED_I2C_ADDR7, I2C_CTRL_CMD, addr_cmds, 6U);
            if (err != 0) {
                return err;
            }

            err = I2C1_WriteStream(OLED_I2C_ADDR7, I2C_CTRL_DATA,
                                   oled_fb[p], OLED_WIDTH);
            if (err != 0) {
                return err;
            }

            for (x = 0U; x < OLED_WIDTH; x++) {
                oled_sent[p][x] = oled_fb[p][x];
            }
        }
    }

    oled_sent_valid = 1U;
    return 0;
}
