/**
 * @file    game_fsm.h
 * @brief   Definisi Finite State Machine (FSM) dan struktur konteks permainan
 *          Visual Memory Matrix Challenge (Tabel 4.2 & Gambar 4.4).
 */

#ifndef GAME_FSM_H
#define GAME_FSM_H

#include <stdint.h>
#include "board_pins.h"

/* Enumerasi 6 state permainan sesuai Subbab 2.8, Gambar 4.4, dan Tabel 4.2 */
typedef enum {
    STATE_IDLE = 0,
    STATE_SHOW_PATTERN,
    STATE_ALL_ON_MASK,
    STATE_INPUT_PHASE,
    STATE_CHECK,
    STATE_GAME_OVER
} GameState_t;

/* Struktur status permainan lengkap (memudahkan pemantauan debugger SWD & unit test) */
typedef struct {
    GameState_t state;
    uint8_t     level;
    uint8_t     target_count;
    uint8_t     target_mask;
    uint8_t     player_mask;
    uint8_t     pattern_seq[NUM_CHANNELS];
    uint8_t     show_index;
    uint16_t    time_limit_ms;
    uint16_t    countdown_ms;
    uint16_t    phase_timer_ms;
    uint8_t     warn_played;      /* 1 = nada peringatan < 25% sudah dibunyikan */
    uint8_t     time_up;          /* 1 = Game Over karena waktu habis           */
    uint32_t    score;
    uint32_t    high_score;
    uint32_t    last_tick_ms;
    uint8_t     ui_needs_refresh;
    uint8_t     shown_sec;        /* detik sisa yang sedang tampil di OLED      */
} GameContext_t;

void                 Game_Init(void);
void                 Game_Update(void);
const GameContext_t *Game_GetContext(void);
uint8_t              Game_Popcount8(uint8_t mask);

#endif /* GAME_FSM_H */
