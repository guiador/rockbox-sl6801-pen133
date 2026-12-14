# Análisis de Hardware y Viabilidad Rockbox + Lector de Pantalla (`pen133_2.0.65`)

## 1. Resumen del Dispositivo y Respaldo Verificado

- **SoC:** Smartlink **SL6801** (Dual ARM Cortex-M4F, 512 KiB SRAM en `0x00800000..0x0087FFFF`, XIP SPI NOR en `0x00C00000`)
- **Memoria Flash Interna:** Puya P25Q16H (`FLASH_ID = 0x14851485`), **2 MiB exactos** (`2,097,152` bytes, wraparound verificado en `0x200000`)
- **Firmware de Fábrica:** `pen133_2.0.65` (FreeRTOS + LVGL 8, ruta SDK `F:\pen133_yp3_mp\spark2\...`)
- **USB Normal:** `VID_301A` / `PID_2801` (`SMTLINK CARDREADER 1.00`, serial `20201111000001`)
- **USB Bootloader:** `VID_301A` / `PID_2800` (`SMTLINK DEVICE 2.00`)
- **Backup Verificado:** [`pen133_2.0.65_backup_2MB.bin`](pen133_2.0.65_backup_2MB.bin)
  - SHA-256 (Pasada 1 == Pasada 2): `9fe42393cc69a8f34742f73001fc9859aa09e9cc45e2bd82e219e48eeb21e929`

### Mapa de Particiones en Flash (2 MiB)
| Región | Offset Flash | Tamaño | Descripción |
| --- | --- | --- | --- |
| `HLKJ` (Bootloader) | `0x000000` | `0xC8F0` | Bootloader stock (`LoadAddr=0x0081FBC0`, `Entry=0x00820001`), soporta `0:\update.up` |
| Tabla de particiones | `0x00D000` | — | Apunta a `FIRM` y `PSMP` |
| `FIRM` (Sistema) | `0x00E000` | `0x1960B4` | Stub inicial en `0x00E430` (`0x00804C00`), `.data` en `0x039470..0x046BA0` (`0x0080CC40..0x0081A370`), XIP en `0x00C00000 + offset` |
| `PSMP` (NVRAM) | `0x1FC000` | `0x4000` | Configuración y calibración persistente (16 KiB) |

---

## 2. Pantalla LCD (`ST7735S` 128×160)

> Nota: El bootloader contiene una cadena `st7789s_lcd_init` en `0x00C07D` sin uso real en la app principal; el firmware principal (`FIRM`) inicializa **`st7735s_lcd_init`** en `0x00D6A108`.

- **Controlador:** **ST7735S** (16-bit RGB565, `0x3A = 0x05`)
- **Resolución y Estructura (`0x0081C260`, inicializado en `0x00D6A0A0`):** `128 × 160` (`0x00A00080`), comandos `CASET=0x2A`, `RASET=0x2B`, `RAMWR=0x2C`, `RAMRD=0x2E`, rotación por defecto `0` -> `MADCTL (0x36) = 0x08` (BGR).
- **Controlador SoC LCDC:** `0x40095000` (en `0x00D813B4`).
- **Pines GPIO LCD extraídos (`0x00D69E96..0x00D69EEA`, `0x00D69FCC`):**
  - `LCD_RESET`: `0x00015000` → **`GPIO1.10`** (idéntico a `PIN_LCD_RESET` en Rockbox `yp3`)
  - Bus LCD en Bank 1: `0x00010600`, `0x00010E00`, `0x00011600`, `0x00011E00`, `0x00012600`, `0x00012E00`, `0x00019600` (código pin en bits `[15:11]` más campos bajos de mux/pull)
- **Backlight:** Configura **`GPIO1.19`** (`0x00019800` en `0x00D69E68`, `r1=0x80000004`) y referencia registros **PWM canales 1/2** (`0x40084010` / `0x40084020` en `0x18171C`/`0x181724`), a diferencia de `yp3` que usa PWM canal 3 en `GPIO1.17`.

### Secuencia exacta `st7735s_lcd_init` (`0x00D6A108..0x00D6A340`)
1. `0x11` (SLPOUT) → esperar `120 ms`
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

**Diferencia frente a Rockbox `yp3` (`ref_lcd-yp3.c`):** Rockbox `yp3` usa la misma resolución (`128×160` RGB565), pero inicializa un panel `GC9106`. Para `pen133` basta reemplazar la tabla `init` en `lcd-yp3.c` con esta secuencia ST7735S (y ajustar `MADCTL`/backlight PWM si hace falta).

---

## 3. Mapa Completo de Botones

### A. Escalera Resistiva ADC (`/dev/kadc_ch1`, tabla `kadc_cfg @ 0x00819474`, archivo `0x045CA4`)
Canal ADC 1 (`0x40096000`), 16 entradas `{adc_val, key_id, 0}` enlazadas con los nombres de `watch_key_work_process` (`0x00D1D94E..0x00D1D9E8`):

| Valor ADC (`0..4095`) | `key_id` | Nombre en firmware | Botón físico probable |
| --- | --- | --- | --- |
| `~0x00A0` (160) | `0x24` | `volume_up` | Vol+ (derecha arriba) |
| `0x0490..0x0590` (1168..1424) | `0x23` | `volume_down` | Vol- (derecha abajo) |
| `0x0750..0x0890` (1872..2192) | `0x22` | `right` | Izquierda (navegación) |
| `0x0950..0x0A50` (2384..2640) | `0x20` | `left` | Izquierda (navegación) |
| `0x0B50..0x0C90` (2896..3216) | `0x34` | `record` | REC (bajo pantalla) |
| `0x0D00..0x0E00` (3328..3584) | `0x36` | `back` | Stop / Atrás / Modo |
| `>= 0x0F00` (3840) | `0x00` | *(reposo)* | Sin pulsar |

### B. Botones GPIO directos (`/dev/key_io`, tabla `key_io_cfg @ 0x00819534`, archivo `0x045D64`)
| Descriptor Pin | Banco / Pin | `key_id` | Nombre / Función en firmware |
| --- | --- | --- | --- |
| `0x00013000` | **GPIO1.6** | `0x4D` | `power` / apagado (`0x00D1DC1C`, junto a `0x2B`) |
| `0x00035800` | **GPIO3.11** | `0x48` | `enter` (Play / Confirmar) |

### C. Botón PMU / Encendido (`/dev/key_onoff`)
- `0x37` (`onoff key`) y `0x2B` (`power key`) gestionados por PMU / `GPIO2.2` (`0x00021000` en `0x00D1771C`).

**Diferencia frente a Rockbox `yp3` (`ref_button-yp3.c`):** `yp3` solo lee Up/Down por ADC (`< 0x5c0`, `< 0xc90`), Left/Right en `GPIO3.12` y Enter en `GPIO2.2`. En `pen133` **los 6 botones principales están en el canal ADC 1** y `Enter`/`Power` en `GPIO3.11`/`GPIO1.6`.

---

## 4. Audio, Altavoz y Doble Micrófono

- **Códec interno:** Usa exactamente el bloque analógico/DAC/ADC integrado del SL6801 (`0x40009000`, `0x40009100`, `0x40009200`), compatible con `ref_audiohw-yp3.c` y `ref_capture-yp3.c`.
- **Doble micrófono analógico:** El driver imprime `[driver_audio] AMIC1_GAIN set to:%d / AMIC2_GAIN set to:%d` (`0x00CD8D9D`) y configura `GPIO1.14` (`0x00017000`) y `GPIO1.15` (`0x00017800`) para las entradas de micrófono (`AMIC1`/`AMIC2`).
- **Amplificador de altavoz (PA):** No se identificó con certeza el pin GPIO del amplificador del altavoz mediante referencias directas de `gpio_cfg` (en `yp3` es `GPIO1.30`, mientras que en `pen133` el control podría estar dentro de `0x00D7CF6C` o ligado al conector jack 3.5 mm en hardware). *Queda pendiente verificar al compilar/probar.*

---

## 5. Viabilidad de Rockbox con Lector de Pantalla (Voice UI)

En el fork `jaydens-tasty-slop/rockbox`:
1. **El subsistema completo de voz está intacto:** `apps/talk.c`, `apps/voice_thread.c` y el códec `speex.c` están presentes en el código y solo se excluyen cuando `firmware/export/config/yp3.h` define:
   ```c
   #define HAVE_NO_VOICE /* no voice files: compile out talk/voice (frees RAM) */
   ```
2. **Cómo funciona el "lector de pantalla" en Rockbox:**
   - **Menús y ajustes hablados:** Un archivo `espanol.voice` (en `/.rockbox/langs/`, generado con clips Speex de 16 kHz) hace que Rockbox lea en voz alta cada opción de menú, valor numérico, hora, batería y estado al navegar.
   - **Carpetas y archivos hablados:** Archivos `.talk` (`_dirname.talk` y `<archivo>.talk`, generables automáticamente desde Windows con Python + TTS) permiten que lea el nombre de cada carpeta y cada grabación/canción.
3. **Presupuesto de memoria (512 KiB SRAM):**
   - `yp3.h` actualmente reserva **`128 KiB`** para el área de códecs/plugins (`CODEC_SIZE`), **`64 KiB`** para `TARGET_AUDIO_BUFFER_CAP`, **`32 KiB`** para `TARGET_PCM_BUFFER_SIZE`, **`32 KiB`** para `TARGET_CODEC_EXTRA_SIZE` y además compila la pila completa de **Bluetooth + HID** en RAM (`HAVE_BLUETOOTH`, `HAVE_BLUETOOTH_HID`).
   - En `apps/talk.c`, en targets con poca memoria (`MEMORYSIZE <= 8`), Rockbox activa `TALK_PROGRESSIVE_LOAD` (no carga todo el `.voice` en RAM, solo una caché de clips de hasta `100 KB`, ajustable por ejemplo a `32–48 KB`, más ~`3–4 KB` de pila para `voice_thread`).
   - **Conclusión:** Quitando `HAVE_NO_VOICE` y ajustando la caché de voz (y, si hiciera falta espacio en SRAM, desactivando `HAVE_BLUETOOTH_HID` / `HAVE_BLUETOOTH` o recortando buffers), **cabe perfectamente en los 512 KiB de SRAM del SL6801**.

---

## 6. Estado del Entorno Local

- El PC Windows actual tiene **Python 3.12**, pero **no tiene WSL ni `arm-none-eabi-gcc` instalados**.
- Para compilar una build de pruebas en la siguiente fase hará falta instalar **MSYS2** (o WSL Ubuntu) con `arm-none-eabi-gcc`, `make`, `perl` y `zip`, además de adaptar `lcd-yp3.c`, `backlight-yp3.c`, `button-yp3.c` y `yp3.h`.
