/**
 * @file    game_fsm.c
 * @brief   Implementasi Finite State Machine (FSM), pembangkit pola acak unik,
 *          evaluasi bitmask, perhitungan skor Persamaan (4.1), dan pembaruan UI OLED.
 */

#include <stdlib.h>
#include "peripherals.h"
#include "i2c_oled.h"
#include "game_fsm.h"

static GameContext_t g_game;

/* Hook log untuk target simulasi Wokwi (didefinisikan di sim_f103/peripherals_f103.c).
 * Pada build F401 (perangkat asli) makro ini kosong sehingga tidak menambah kode. */
#if defined(SIM_TRACE)
void Sim_TraceGame(const GameContext_t *g);
#endif

/* ---------------- Helper Konversi Angka ke Teks Tanpa printf ---------------- */
static uint8_t Append_Str(char *dst, uint8_t pos, uint8_t max_len, const char *src)
{
    while ((*src != '\0') && ((uint16_t)pos + 1U < max_len)) {
        dst[pos++] = *src++;
    }
    dst[pos] = '\0';
    return pos;
}

static uint8_t Append_U32(char *dst, uint8_t pos, uint8_t max_len, uint32_t val)
{
    char    tmp[12];
    uint8_t n = 0U;

    if (val == 0UL) {
        if ((uint16_t)pos + 1U < max_len) {
            dst[pos++] = '0';
            dst[pos]   = '\0';
        }
        return pos;
    }

    while ((val > 0UL) && (n < sizeof(tmp))) {
        tmp[n++] = (char)('0' + (val % 10UL));
        val     /= 10UL;
    }
    while ((n > 0U) && ((uint16_t)pos + 1U < max_len)) {
        dst[pos++] = tmp[--n];
    }
    dst[pos] = '\0';
    return pos;
}

/* Menghitung banyaknya bit bernilai 1 pada bitmask 8-bit (Subbab 2.8) */
uint8_t Game_Popcount8(uint8_t mask)
{
    uint8_t cnt = 0U;
    while (mask != 0U) {
        cnt += (uint8_t)(mask & 1U);
        mask >>= 1U;
    }
    return cnt;
}

/**
 * @brief Membangkitkan kombinasi posisi target acak sebanyak target_count LED
 *        tanpa duplikasi posisi dalam satu ronde (FR-01) memakai Fisher-Yates shuffle.
 */
static void Game_GeneratePattern(void)
{
    uint8_t pool[NUM_CHANNELS] = {0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U};
    uint8_t i;

#if defined(SIM_SCRIPTED)
    /* Khusus uji otomatis simulasi: urutan target tetap per level agar skenario
     * deterministik (Level 1 = LED1,LED3; Level 2 = LED2,LED5,LED7; Level 3 = ...). */
    static const uint8_t script[3][NUM_CHANNELS] = {
        {0U, 2U, 5U, 7U, 1U, 3U, 4U, 6U},
        {1U, 4U, 6U, 0U, 2U, 3U, 5U, 7U},
        {3U, 5U, 7U, 0U, 2U, 6U, 1U, 4U}
    };
    for (i = 0U; i < NUM_CHANNELS; i++) {
        pool[i] = script[(g_game.level - 1U) % 3U][i];
    }
#else
    for (i = (uint8_t)(NUM_CHANNELS - 1U); i > 0U; i--) {
        uint8_t j   = (uint8_t)((uint32_t)rand() % ((uint32_t)i + 1UL));
        uint8_t tmp = pool[i];
        pool[i]     = pool[j];
        pool[j]     = tmp;
    }
#endif

    g_game.target_mask = 0U;
    for (i = 0U; i < g_game.target_count; i++) {
        g_game.pattern_seq[i] = pool[i];
        g_game.target_mask   |= (uint8_t)(1U << pool[i]);
    }

    g_game.show_index     = 0U;
    g_game.phase_timer_ms = SHOW_PATTERN_LED_MS;
}

/* ---------------- Pembaruan Isi Framebuffer OLED per State ------------------ */
static void Game_RenderOLED(void)
{
    char line[24];
    uint8_t p;

    /* Page 0: Judul tetap */
    OLED_ClearPage(0U);
    OLED_DrawString(0U, 10U, "VISUAL MEMORY");

    /* Page 2: Level & Jumlah Target */
    OLED_ClearPage(2U);
    p = 0U;
    p = Append_Str(line, p, sizeof(line), "LVL:");
    p = Append_U32(line, p, sizeof(line), g_game.level);
    p = Append_Str(line, p, sizeof(line), "   TARGET:");
    p = Append_U32(line, p, sizeof(line), g_game.target_count);
    OLED_DrawString(2U, 4U, line);

    /* Page 6 & 7: Skor & High Score */
    OLED_ClearPage(6U);
    p = 0U;
    p = Append_Str(line, p, sizeof(line), "SCORE: ");
    p = Append_U32(line, p, sizeof(line), g_game.score);
    OLED_DrawString(6U, 4U, line);

    OLED_ClearPage(7U);
    p = 0U;
    p = Append_Str(line, p, sizeof(line), "HIGH : ");
    p = Append_U32(line, p, sizeof(line), g_game.high_score);
    OLED_DrawString(7U, 4U, line);

    /* Page 1, 3, 4, 5 bergantung pada fase permainan saat ini */
    OLED_ClearPage(1U);
    OLED_ClearPage(3U);

    switch (g_game.state) {
    case STATE_IDLE:
        OLED_DrawString(1U, 16U, "[ READY / IDLE ]");
        OLED_DrawString(3U, 10U, "PRESS ANY BUTTON");
        OLED_ClearPage(4U);
        OLED_DrawString(4U, 16U, "TO START GAME!");
        OLED_DrawBitmaskBoxes(5U, 0x00U);
        break;

    case STATE_SHOW_PATTERN:
        OLED_DrawString(1U, 10U, "[ WATCH PATTERN ]");
        OLED_DrawString(3U, 10U, "MEMORIZE TARGETS");
        OLED_ClearPage(4U);
        p = 0U;
        p = Append_Str(line, p, sizeof(line), "SHOWING LED ");
        p = Append_U32(line, p, sizeof(line), (uint32_t)g_game.show_index + 1UL);
        p = Append_Str(line, p, sizeof(line), "/");
        p = Append_U32(line, p, sizeof(line), g_game.target_count);
        OLED_DrawString(4U, 16U, line);
        OLED_DrawBitmaskBoxes(5U, (uint8_t)(1U << g_game.pattern_seq[g_game.show_index]));
        break;

    case STATE_ALL_ON_MASK:
        OLED_DrawString(1U, 16U, "[ MASKING ALL ]");
        OLED_DrawString(3U, 16U, "GET READY...");
        OLED_ClearPage(4U);
        OLED_DrawBitmaskBoxes(5U, 0xFFU);
        break;

    case STATE_INPUT_PHASE: {
        uint16_t sec    = (uint16_t)((g_game.countdown_ms + 999U) / 1000U);
        uint8_t  picked = Game_Popcount8(g_game.player_mask);

        OLED_DrawString(1U, 16U, "[ YOUR TURN! ]");
        p = 0U;
        p = Append_Str(line, p, sizeof(line), "TIME:");
        p = Append_U32(line, p, sizeof(line), (uint32_t)sec);
        p = Append_Str(line, p, sizeof(line), " S   PICK:");
        p = Append_U32(line, p, sizeof(line), picked);
        p = Append_Str(line, p, sizeof(line), "/");
        p = Append_U32(line, p, sizeof(line), g_game.target_count);
        OLED_DrawString(3U, 4U, line);

        OLED_DrawProgressBar(4U, g_game.countdown_ms, g_game.time_limit_ms);
        OLED_DrawBitmaskBoxes(5U, g_game.player_mask);
        break;
    }

    case STATE_CHECK:
        OLED_DrawString(1U, 22U, "[ CHECKING ]");
        OLED_ClearPage(4U);
        OLED_DrawBitmaskBoxes(5U, g_game.player_mask);
        break;

    case STATE_GAME_OVER:
    default:
        OLED_DrawString(1U, 16U, "[ GAME OVER! ]");
        if (g_game.time_up != 0U) {
            OLED_DrawString(3U, 28U, "TIME IS UP!");
        } else {
            OLED_DrawString(3U, 4U, "ANS SHOWN ON LEDS");
        }
        OLED_ClearPage(4U);
        OLED_DrawString(4U, 4U, "PRESS BTN RESTART");
        OLED_DrawBitmaskBoxes(5U, (g_game.time_up != 0U) ? 0x00U : g_game.target_mask);
        break;
    }
}

/* ============================================================================
 * INISIALISASI & EKSEKUSI LOOP UTAMA FSM PERMAINAN (Tabel 4.2 & Gambar 4.3/4.4)
 * ============================================================================ */
void Game_Init(void)
{
    g_game.state             = STATE_IDLE;
    g_game.level             = LEVEL_INIT;
    g_game.target_count      = TARGET_COUNT_INIT;
    g_game.target_mask       = 0x00U;
    g_game.player_mask       = 0x00U;
    g_game.show_index        = 0U;
    g_game.time_limit_ms     = TIME_LIMIT_INIT_MS;
    g_game.countdown_ms      = TIME_LIMIT_INIT_MS;
    g_game.phase_timer_ms    = 0U;
    g_game.warn_played       = 0U;
    g_game.time_up           = 0U;
    g_game.score             = 0UL;
    g_game.high_score        = 0UL;
    g_game.last_tick_ms      = System_Millis();
    g_game.ui_needs_refresh  = 1U;
    g_game.shown_sec         = 0xFFU;

    LED_WriteMask(0x00U);
    Buttons_ClearEvents();
    Game_RenderOLED();
    (void)OLED_FlushDirtyPages();
}

void Game_Update(void)
{
    uint32_t now_ms     = System_Millis();
    uint32_t elapsed_ms = now_ms - g_game.last_tick_ms;
    uint8_t  btn_events = Buttons_ConsumeEvents();

    g_game.last_tick_ms = now_ms;

    switch (g_game.state) {
    /* ------------------------------------------------------------------------
     * 1. STATE_IDLE: Menunggu penekanan tombol apa saja untuk memulai permainan
     * ------------------------------------------------------------------------ */
    case STATE_IDLE:
        if (btn_events != 0U) {
            uint32_t seed = ADC1_GenerateSeed(now_ms);
            srand((unsigned int)seed);

            g_game.level            = LEVEL_INIT;
            g_game.target_count     = TARGET_COUNT_INIT;
            g_game.time_limit_ms    = TIME_LIMIT_INIT_MS;
            g_game.score            = 0UL;
            g_game.player_mask      = 0x00U;
            g_game.time_up          = 0U;

            Buzzer_PlayTone(TONE_CLICK_HZ, TONE_CLICK_MS);
            Game_GeneratePattern();

            /* Nyalakan LED target pertama segera selama 500 ms */
            LED_WriteMask((uint8_t)(1U << g_game.pattern_seq[0]));
            g_game.state            = STATE_SHOW_PATTERN;
            g_game.ui_needs_refresh = 1U;
        }
        break;

    /* ------------------------------------------------------------------------
     * 2. STATE_SHOW_PATTERN: Menyalakan N LED target bergantian (500 ms/LED)
     * ------------------------------------------------------------------------ */
    case STATE_SHOW_PATTERN:
        if (elapsed_ms >= g_game.phase_timer_ms) {
            g_game.show_index++;
            if (g_game.show_index < g_game.target_count) {
                /* Tampilkan LED target berikutnya selama 500 ms */
                LED_WriteMask((uint8_t)(1U << g_game.pattern_seq[g_game.show_index]));
                g_game.phase_timer_ms   = SHOW_PATTERN_LED_MS;
                g_game.ui_needs_refresh = 1U;
            } else {
                /* Seluruh N LED selesai -> padamkan lalu nyalakan 8 LED serentak (0xFF) */
                LED_WriteMask(0x00U);
                LED_WriteMask(0xFFU);
                g_game.phase_timer_ms   = ALL_ON_MASK_MS;
                g_game.state            = STATE_ALL_ON_MASK;
                g_game.ui_needs_refresh = 1U;
            }
        } else {
            g_game.phase_timer_ms = (uint16_t)(g_game.phase_timer_ms - (uint16_t)elapsed_ms);
        }
        break;

    /* ------------------------------------------------------------------------
     * 3. STATE_ALL_ON_MASK: Menyalakan 8 LED serentak selama 600 ms (pengecoh)
     * ------------------------------------------------------------------------ */
    case STATE_ALL_ON_MASK:
        if (elapsed_ms >= g_game.phase_timer_ms) {
            LED_WriteMask(0x00U);
            Buttons_ClearEvents();  /* Abaikan tombol yang ditekan sebelum fase input */
            g_game.player_mask      = 0x00U;
            g_game.countdown_ms     = g_game.time_limit_ms;
            g_game.warn_played      = 0U;
            g_game.shown_sec        = 0xFFU;
            g_game.state            = STATE_INPUT_PHASE;
            g_game.ui_needs_refresh = 1U;
        } else {
            g_game.phase_timer_ms = (uint16_t)(g_game.phase_timer_ms - (uint16_t)elapsed_ms);
        }
        break;

    /* ------------------------------------------------------------------------
     * 4. STATE_INPUT_PHASE: Toggle pilihan pemain + hitung mundur batas waktu
     * ------------------------------------------------------------------------ */
    case STATE_INPUT_PHASE:
        /* a. Proses penekanan tombol pasca-debounce (operasi XOR toggle) */
        if (btn_events != 0U) {
            g_game.player_mask ^= btn_events;
            LED_WriteMask(g_game.player_mask);
            Buzzer_PlayTone(TONE_CLICK_HZ, TONE_CLICK_MS);
            g_game.ui_needs_refresh = 1U;

            /* Bila jumlah pilihan sudah mencapai target_count, pindah ke CHECK */
            if (Game_Popcount8(g_game.player_mask) == g_game.target_count) {
                g_game.state = STATE_CHECK;
                break;
            }
        }

        /* b. Hitung mundur sisa waktu memilih (resolusi 1 ms dari TIM3) */
        if (elapsed_ms >= g_game.countdown_ms) {
            /* Waktu habis -> nada game over 300 Hz, tampilkan skor (Tabel 4.2) */
            g_game.countdown_ms     = 0U;
            g_game.time_up          = 1U;
            LED_WriteMask(0x00U);
            Buzzer_PlayTone(TONE_GAMEOVER_HZ, TONE_GAMEOVER_MS);
            g_game.state            = STATE_GAME_OVER;
            g_game.ui_needs_refresh = 1U;
        } else {
            uint16_t warn_threshold;
            uint8_t  cur_sec;

            g_game.countdown_ms = (uint16_t)(g_game.countdown_ms - (uint16_t)elapsed_ms);

            /* Fitur bonus FR-06: nada peringatan 1.500 Hz satu kali saat sisa waktu < 25% */
            warn_threshold = (uint16_t)(g_game.time_limit_ms / 4U);
            if ((g_game.warn_played == 0U) && (g_game.countdown_ms < warn_threshold)) {
                g_game.warn_played = 1U;
                Buzzer_PlayTone(TONE_WARN_HZ, TONE_WARN_MS);
            }

            /* OLED diperbarui hanya saat nilai detik berubah (Subbab 2.2.1 & 5.2.7) */
            cur_sec = (uint8_t)((g_game.countdown_ms + 999U) / 1000U);
            if (cur_sec != g_game.shown_sec) {
                g_game.shown_sec        = cur_sec;
                g_game.ui_needs_refresh = 1U;
            }
        }
        break;

    /* ------------------------------------------------------------------------
     * 5. STATE_CHECK: Bandingkan bitmask pilihan pemain terhadap bitmask target
     * ------------------------------------------------------------------------ */
    case STATE_CHECK:
        if (g_game.player_mask == g_game.target_mask) {
            /* Jawaban BENAR -> hitung skor Persamaan (4.1) */
            uint32_t round_points = (10UL * (uint32_t)g_game.target_count) +
                                    ((uint32_t)g_game.countdown_ms / 100UL);
            g_game.score += round_points;
            if (g_game.score > g_game.high_score) {
                g_game.high_score = g_game.score;
            }

            /* Naikkan tingkat kesulitan level berikutnya (FR-05) */
            g_game.level++;
            if (g_game.target_count < TARGET_COUNT_MAX) {
                g_game.target_count++;
            }
            if (g_game.time_limit_ms > (TIME_LIMIT_MIN_MS + TIME_LIMIT_STEP_MS)) {
                g_game.time_limit_ms = (uint16_t)(g_game.time_limit_ms - TIME_LIMIT_STEP_MS);
            } else {
                g_game.time_limit_ms = TIME_LIMIT_MIN_MS;
            }

            Buzzer_PlayTone(TONE_LEVELUP_HZ, TONE_LEVELUP_MS);
            LED_WriteMask(0x00U);

            /* Bangkitkan pola level baru dan mulai tampilkan LED pertama */
            Game_GeneratePattern();
            LED_WriteMask((uint8_t)(1U << g_game.pattern_seq[0]));
            g_game.state            = STATE_SHOW_PATTERN;
            g_game.ui_needs_refresh = 1U;
        } else {
            /* Jawaban SALAH -> nyalakan posisi target yang benar & Game Over */
            LED_WriteMask(g_game.target_mask);
            Buzzer_PlayTone(TONE_GAMEOVER_HZ, TONE_GAMEOVER_MS);
            g_game.state            = STATE_GAME_OVER;
            g_game.ui_needs_refresh = 1U;
        }
        break;

    /* ------------------------------------------------------------------------
     * 6. STATE_GAME_OVER: Tampilkan skor akhir & high score, tunggu mulai ulang
     * ------------------------------------------------------------------------ */
    case STATE_GAME_OVER:
    default:
        if (btn_events != 0U) {
            LED_WriteMask(0x00U);
            Buzzer_PlayTone(TONE_CLICK_HZ, TONE_CLICK_MS);
            g_game.level            = LEVEL_INIT;
            g_game.target_count     = TARGET_COUNT_INIT;
            g_game.time_limit_ms    = TIME_LIMIT_INIT_MS;
            g_game.player_mask      = 0x00U;
            g_game.target_mask      = 0x00U;
            g_game.score            = 0UL;
            g_game.countdown_ms     = TIME_LIMIT_INIT_MS;
            g_game.show_index       = 0U;
            g_game.time_up          = 0U;
            /* high_score tetap dipertahankan di SRAM (Tabel 4.2 & FR-07) */
            g_game.state            = STATE_IDLE;
            g_game.ui_needs_refresh = 1U;
        }
        break;
    }

    /* Pembaruan layar OLED dilakukan di luar ISR hanya bila ada perubahan state/waktu */
    if (g_game.ui_needs_refresh != 0U) {
        g_game.ui_needs_refresh = 0U;
        Game_RenderOLED();
        (void)OLED_FlushDirtyPages();
    }

#if defined(SIM_TRACE)
    {
        static uint8_t prev_state = 0xFFU;
        static uint8_t prev_pick  = 0xFFU;
        if (((uint8_t)g_game.state != prev_state) || (g_game.player_mask != prev_pick)) {
            prev_state = (uint8_t)g_game.state;
            prev_pick  = g_game.player_mask;
            Sim_TraceGame(&g_game);
        }
    }
#endif
}

const GameContext_t *Game_GetContext(void)
{
    return &g_game;
}
