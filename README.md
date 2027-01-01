# Firmware Visual Memory Matrix Challenge

Firmware bare-metal (CMSIS, tanpa HAL/LL) untuk **STM32F401CCU6 BlackPill**, plus target
simulasi Wokwi (**STM32F103C8 Blue Pill**) yang memakai kode permainan yang sama.

## Struktur

| Path | Isi |
|---|---|
| `src/main.c` | Urutan inisialisasi (Gambar 4.3) dan super-loop `Game_Update()` + `__WFI()` |
| `src/game_fsm.c` | FSM 6 state (Tabel 4.2), pola target, skor Persamaan (4.1), tampilan OLED |
| `src/i2c_oled.c` | Driver I2C1 register-level (100 kHz) + SSD1306, kirim hanya page yang berubah |
| `src/peripherals.c` | RCC, GPIO, LED (BSRR), TIM3 tick 1 ms, TIM4_CH3 PWM, ADC1 seed, EXTI/NVIC, ISR + debounce |
| `src/sim_f103/peripherals_f103.c` | **Khusus simulasi**: versi F103 dari RCC/GPIO/ADC/routing EXTI + log USART3 |
| `include/board_pins.h` | Pin (Tabel 3.3), konstanta permainan, clock per target |
| `include/mcu.h` | Memilih `stm32f401xc.h` (asli) atau `stm32f1xx.h` (simulasi) |
| `test_host/` | Unit test di Mac dengan register tiruan (mock) |
| `wokwi.toml`, `diagram.json` | Proyek Wokwi untuk VS Code (main manual) |
| `test_wokwi/` | Skenario uji otomatis wokwi-cli |

## Environment PlatformIO

| Env | Board | Kegunaan |
|---|---|---|
| `blackpill_f401cc` | STM32F401CCU6 | Firmware utama untuk di-upload ke BlackPill |
| `blackpill_f401cc_diag` | STM32F401CCU6 | Sama + pin probe logic analyzer PB9 (tick 1 ms) dan PB1 (durasi ISR EXTI) untuk Bab VI |
| `wokwi_bluepill` | STM32F103C8 | Simulasi Wokwi, pola acak (dimainkan manual) |
| `wokwi_test` | STM32F103C8 | Simulasi Wokwi, pola tetap per level untuk uji otomatis |

Build semua (terminal):

```bash
~/.platformio/penv/bin/pio run
```

Upload ke BlackPill lewat ST-Link V2:

```bash
~/.platformio/penv/bin/pio run -e blackpill_f401cc -t upload
```

(Atau di VS Code: pilih env di bilah bawah, klik ✓ Build lalu → Upload.)

## Simulasi Wokwi di VS Code

Wokwi belum punya STM32F4, jadi simulasi memakai Blue Pill STM32F103. Logika permainan, driver
OLED, timer, PWM, EXTI, dan debounce adalah kode yang sama dengan firmware asli. Perbedaannya:

- Clock HSI 8 MHz (nilai reset F103), bukan 16 MHz. `RCC_Init` simulasi tidak menulis
  `RCC->CR`/`CFGR`, karena Wokwi tidak mengaktifkan bit HSIRDY dan firmware akan macet menunggunya.
- Register RCC/GPIO/ADC/AFIO versi F103 ada di `src/sim_f103/`.
- Log ke Serial Monitor lewat **USART1 TX (PA9)**, karena Wokwi tidak memodelkan USART3.
  Akibatnya **LED6 dipindah dari PA9 ke PA11 khusus di simulasi** (`LED_WriteMask` dengan
  `TARGET_F103`, dan `diagram.json`). Rangkaian dan firmware asli tetap memakai PA9.

1. Build: `~/.platformio/penv/bin/pio run -e wokwi_bluepill`
2. Buka folder `Firmware_STM32F401` di VS Code.
3. `F1` → **Wokwi: Start Simulator** (pertama kali diminta aktivasi lisensi gratis Wokwi).
4. Klik tombol hijau mana saja untuk mulai. Log state muncul di Serial Monitor, contoh:
   `VMM state=INPUT_PHASE level=1 target=0x05 pick=0x01 score=0 high=0 time=4980 timeup=0`
   (`target`/`pick` adalah bitmask LED: bit 0 = LED1 … bit 7 = LED8)
5. Logic analyzer di diagram merekam SCL/SDA, PWM PB8, tick PB9, ISR PB1, tombol PA0, LED.
   File `.vcd` bisa dibuka di PulseView.

## Uji otomatis (wokwi-cli)

Butuh token CI gratis dari <https://wokwi.com/dashboard/ci>. Simpan sendiri di `~/.zshrc`:

```bash
export WOKWI_CLI_TOKEN=token_anda
```

Lalu jalankan:

```bash
~/.platformio/penv/bin/pio run -e wokwi_test
cd test_wokwi
for f in *.yaml; do ~/.wokwi/bin/wokwi-cli --timeout 30000 --scenario "$f" . || echo "GAGAL: $f"; done
```

Kalau muncul `ECONNRESET` atau proses diam lama tanpa output, itu gangguan koneksi ke server
Wokwi; jalankan ulang skenario tersebut.

Hasil 16 Des 2026: kelima skenario lulus. Skor Level 1 = 10×2 + 4761/100 = 67, sesuai
Persamaan (4.1). Screenshot OLED (IDLE, fase menebak, Game Over) ada di `test_wokwi/screenshots/`.

| Skenario | Yang diuji |
|---|---|
| `1_benar_naik_level.yaml` | Pola → masking → tebakan benar (LED1, LED3) → Level 2 dengan 3 target |
| `2_salah_game_over.yaml` | Tebakan salah → Game Over, LED menunjukkan posisi target |
| `3_waktu_habis.yaml` | Tidak menekan apa pun 5 s → Game Over, `timeup=1`, LED padam |
| `4_toggle_batal.yaml` | Tombol yang sama ditekan 2× membatalkan pilihan (XOR), lalu tebakan benar |
| `5_high_score.yaml` | Skor tertinggi tetap tersimpan setelah Game Over dan mulai ulang |

Tombol di diagram memakai efek pantulan (`bounce`), jadi skenario sekaligus menguji debounce 20 ms.
Setiap penekanan di skenario ditulis "tekan → tunggu baris serial → lepas", karena `wait-serial`
hanya mencocokkan baris yang datang setelah langkah itu dimulai.

## Unit test di Mac

```bash
clang -std=c11 -Wall -Wextra -fsanitize=undefined -Itest_host -Iinclude \
  test_host/test_firmware.c src/peripherals.c src/i2c_oled.c src/game_fsm.c -o /tmp/vmm_test && /tmp/vmm_test
```

(Jangan pakai `-fsanitize=address`: di Mac ini proses macet sebelum `main()`.)

## Batasan simulasi

Angka pewaktuan untuk Bab VI (periode tick, frekuensi SCL, latensi EXTI) harus diukur di
BlackPill asli dengan logic analyzer (env `blackpill_f401cc_diag`), karena simulasi berjalan
di chip dan clock yang berbeda.
