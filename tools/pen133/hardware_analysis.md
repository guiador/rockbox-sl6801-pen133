# Hardware Analysis & Rockbox Screen-Reader Feasibility (`pen133_2.0.65`)

## 1. Device Overview & Flash Layout

- **SoC:** Smartlink **SL6801** (Dual ARM Cortex-M4F, 512 KiB SRAM at `0x00800000..0x0087FFFF`, XIP SPI NOR at `0x00C00000`)
- **Internal SPI Flash:** Puya P25Q16H (`FLASH_ID = 0x14851485`), **2 MiB exact** (`2,097,152` bytes, wraparound verified at `0x200000`)
- **Stock Firmware:** `pen133_2.0.65` (FreeRTOS + LVGL 8, SDK path `F:\pen133_yp3_mp\spark2\...`)
- **Normal USB Mode:** `VID_301A` / `PID_2801` (`SMTLINK CARDREADER 1.00`, serial `20201111000001`)
- **Bootloader USB Mode:** `VID_301A` / `PID_2800` (`SMTLINK DEVICE 2.00`; enter by holding `Vol+` while connecting USB to the PC)
- **Required User Backup:** Dump your own `pen133_2.0.65_backup_2MB.bin` with [`dump_sl6801.ps1`](dump_sl6801.ps1) before flashing (verified across two identical passes; no proprietary dump is included in this repository).

### Flash Partition Map (2 MiB)
| Region | Flash Offset | Size | Description |
| --- | --- | --- | --- |
| `HLKJ` (Bootloader) | `0x000000` | `0xC8F0` | Stock bootloader (`LoadAddr=0x0081FBC0`, `Entry=0x00820001`), supports `0:\update.up` |
| Partition table | `0x00D000` | — | Points to `FIRM` and `PSMP` |
| `FIRM` (System) | `0x00E000` | `0x1960B4` | Early stub at `0x00E430` (`0x00804C00`), `.data` at `0x039470..0x046BA0` (`0x0080CC40..0x0081A370`), XIP at `0x00C00000 + offset` |
| `PSMP` (NVRAM) | `0x1FC000` | `0x4000` | Persistent settings & calibration (16 KiB) |

---

## 2. LCD Display (`ST7735S` 128×160)

> Note: The bootloader contains an unused `st7789s_lcd_init` string at `0x00C07D`; the main firmware (`FIRM`) initializes **`st7735s_lcd_init`** at `0x00D6A108`.

- **Controller:** **ST7735S** (16-bit RGB565, `0x3A = 0x05`)
- **Resolution & Struct (`0x0081C260`, initialized at `0x00D6A0A0`):** `128 × 160` (`0x00A00080`), commands `CASET=0x2A`, `RASET=0x2B`, `RAMWR=0x2C`, `RAMRD=0x2E`, default rotation `0` -> `MADCTL (0x36) = 0x08` (BGR).
- **SoC LCDC Controller:** `0x40095000` (at `0x00D813B4`).
- **Extracted LCD GPIO Pins (`0x00D69E96..0x00D69EEA`, `0x00D69FCC`):**
  - `LCD_RESET`: `0x00015000` → **`GPIO1.10`** (matches `PIN_LCD_RESET` in Rockbox `yp3`)
  - Bank 1 LCD bus: `0x00010600`, `0x00010E00`, `0x00011600`, `0x00011E00`, `0x00012600`, `0x00012E00`, `0x00019600` (pin index in bits `[15:11]` plus low mux/pull fields)
- **Backlight / Headphone Pin Difference:** Stock code touches **`GPIO1.19`** (`0x00019800` at `0x00D69E68`, `r1=0x80000004`) and **PWM channels 1/2** (`0x40084010` / `0x40084020` at `0x18171C`/`0x181724`). Hardware testing on this unit confirmed that `GPIO1.17` drives the PWM3 backlight, while **`GPIO1.19` controls the 3.5 mm headphone enable (`ear_channel`)**.

### Exact `st7735s_lcd_init` Sequence (`0x00D6A108..0x00D6A340`)
1. `0x11` (SLPOUT) → wait `120 ms`
2. `0xB1`: `0x05, 0x3A, 0x3A`
3. `0xB2`: `0x05, 0x3A, 0x3A`
4. `0xB3`: `0x05, 0x3A, 0x3A, 0x05, 0x3A, 0x3A`
5. `0x21` (INVON)
6. `0xB4`: `0x03`
7. `0xC0`: `0x62, 0x02, 0x04`
8. `0xC1`: `0xC0`
9. `0xC2`: `0x0D, 0x00`
10. `0xC3`: `0x8D, 0x2A`
11. `0xC4`: `0x8D, 0xEE`
12. `0xC5`: `0x0E`
13. `0xE0`: `0x10, 0x0E, 0x02, 0x03, 0x0E, 0x07, 0x02, 0x07, 0x0A, 0x12, 0x27, 0x37, 0x00, 0x0D, 0x0E, 0x10`
14. `0xE1`: `0x10, 0x0E, 0x03, 0x03, 0x0F, 0x06, 0x02, 0x08, 0x0A, 0x13, 0x26, 0x36, 0x00, 0x0D, 0x0E, 0x10`
15. `0x3A`: `0x05` (RGB565 16-bit)
16. `0x29` (DISPON)

**Difference vs base Rockbox `yp3`:** Base `yp3` uses the same `128×160` RGB565 resolution but initializes a `GC9106` panel. Replacing the init table in `lcd-yp3.c` with this `ST7735S` sequence drives the `pen133` display cleanly.

---

## 3. Complete Button Mapping

### A. Resistive ADC Ladder (`/dev/kadc_ch1`, table `kadc_cfg @ 0x00819474`, file offset `0x045CA4`)
ADC Channel 1 (`0x40096000`), 16 entries `{adc_val, key_id, 0}` correlated with `watch_key_work_process` (`0x00D1D94E..0x00D1D9E8`):

| ADC Value (`0..4095`) | `key_id` | Stock Name | Physical Button |
| --- | --- | --- | --- |
| `~0x00A0` (160) | `0x24` | `volume_up` | Vol+ (right top) |
| `0x0490..0x0590` (1168..1424) | `0x23` | `volume_down` | Vol- (right bottom) |
| `0x0750..0x0890` (1872..2192) | `0x22` | `right` | Right / Next |
| `0x0950..0x0A50` (2384..2640) | `0x20` | `left` | Left / Prev |
| `0x0B50..0x0C90` (2896..3216) | `0x34` | `record` | REC (center below LCD) |
| `0x0D00..0x0E00` (3328..3584) | `0x36` | `back` | Stop / Back / Mode |
| `>= 0x0F00` (3840) | `0x00` | *(idle)* | Released |

### B. Direct GPIO Keys (`/dev/key_io`, table `key_io_cfg @ 0x00819534`, file offset `0x045D64`)
| Pin Descriptor | Bank / Pin | `key_id` | Stock Name / Function |
| --- | --- | --- | --- |
| `0x00013000` | **GPIO1.6** | `0x4D` | `power` / side power switch (`0x00D1DC1C`, paired with `0x2B`) |
| `0x00035800` | **GPIO3.11** | `0x48` | `enter` (Play / Confirm) |

### C. PMU / Power Key (`/dev/key_onoff`)
- `0x37` (`onoff key`) and `0x2B` (`power key`) handled by PMU / `GPIO2.2` (`0x00021000` at `0x00D1771C`).

**Difference vs base Rockbox `yp3`:** `yp3` only reads Up/Down on ADC and maps Left/Right on `GPIO3.12` and Enter on `GPIO2.2`. On `pen133`, **all 6 main keys live on ADC channel 1**, with `Enter` on `GPIO3.11` and the side `Power` switch on `GPIO1.6`.

---

## 4. Audio, Speaker Amplifier & Dual Microphone

- **Internal Codec:** Uses the SL6801 integrated analog/DAC/ADC block (`0x40009000`, `0x40009100`, `0x40009200`), compatible with `audiohw-yp3.c` and `capture-yp3.c`.
- **Dual Analog Microphone:** Stock driver logs `[driver_audio] AMIC1_GAIN set to:%d / AMIC2_GAIN set to:%d` (`0x00CD8D9D`) and configures `GPIO1.14` (`0x00017000`) and `GPIO1.15` (`0x00017800`) for `AMIC1`/`AMIC2`.
- **Speaker Amplifier (PA) & Headphone Switch:** `GPIO1.30` enables the speaker PA (`PIN_AMP_ON`/`PIN_AMP_OFF`) and `GPIO1.19` enables the headphone path (`PIN_EAR_EN`/`PIN_EAR_MUTE`), while the 3.5 mm jack physically disconnects the speaker when plugged in.

---

## 5. Memory Budget & Screen-Reader Architecture (512 KiB SRAM)

- Instead of loading large pre-recorded `.voice` Speex clip packs from disk into SRAM, this port replaces clip-based speech with **Genny-ES** (`apps/genny_tts.c`), a native fixed-point `11,025 Hz` Spanish speech synthesizer placed in SRAM (`.icode` in `app.lds`).
- Core hot-DSP sections fit inside 512 KiB SRAM while preserving `> 134 KiB` of audio/recording buffer headroom and keeping XIP codecs (`codecs.flash`), Bluetooth (`HAVE_BLUETOOTH`), and the Spanish language bundle (`HAVE_BUILTIN_LANGUAGE_ONLY`) functional.
