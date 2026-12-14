# Rockbox SL6801 (`pen133_2.0.65`) con TTS Genny-ES en español

Port accesible de **Rockbox** para grabadoras de voz basadas en el SoC **Smartlink SL6801** (placa / firmware de fábrica **`pen133_2.0.65`**, 2 MiB SPI NOR Flash, 512 KiB SRAM, pantalla LCD **ST7735S** 128×160, Bluetooth integrado y doble micrófono analógico), construido sobre la base SL6801/`yp3` de [`jaydens-tasty-slop/rockbox`](https://github.com/jaydens-tasty-slop/rockbox).

> **English summary:** Accessible Rockbox port for generic Smartlink SL6801 voice recorders (`pen133_2.0.65`, 2 MiB flash / 512 KiB SRAM, ST7735S 128×160 LCD, ADC keypad + GPIO3.11/GPIO1.6, BT audio, dual analog mic) featuring an on-device 11,025 Hz fixed-point Spanish TTS synthesizer running from SRAM (**Genny-ES**), full screen-reader menus, talking text viewer (`text_viewer.rock`), WAV/MP3 recording diagnostics, and safe flash dump/write PowerShell tooling under [`tools/pen133/`](tools/pen133/).

---

## 1. Hardware objetivo (`pen133_2.0.65`)

El análisis completo de pines, registros y desensamblado del firmware original está documentado en [`tools/pen133/hardware_analysis.md`](tools/pen133/hardware_analysis.md). Resumen de diferencias clave frente a `yp3` base:

- **SoC y memoria:** Smartlink **SL6801** (ARM Cortex-M4F, `CPUID 0x410FC241`), 512 KiB SRAM (`0x00800000..0x0087FFFF`), Flash SPI NOR de **2 MiB** (`JEDEC 85 60 15`, XIP en `0x00C00000`).
- **Pantalla LCD:** controlador **ST7735S** (`128×160` RGB565) y retroiluminación PWM en `GPIO1.17` (`firmware/target/arm/sl6801/yp3/lcd-yp3.c`, `backlight-yp3.c`).
- **Audio y auriculares:**
  - `GPIO1.19` habilita la etapa de auriculares (`PIN_EAR_EN` / `PIN_EAR_MUTE`, `PIN_OWNER_AUDIO` en `audiohw-yp3.c`).
  - `GPIO1.30` habilita el amplificador del altavoz interno (`PIN_AMP_ON` / `PIN_AMP_OFF`).
  - Micrófono capturado vía ADC/DMA (`capture-yp3.c`).
- **Botones (`button-yp3.c`, `button-target.h`):**
  - **Escalera ADC (canal 1):** `Vol+` (`BUTTON_VOL_UP`), `Vol-` (`BUTTON_VOL_DOWN`), `Derecha` (`BUTTON_RIGHT`), `Izquierda` (`BUTTON_LEFT`), `REC` (`BUTTON_REC`) y `Atrás/Modo` (`BUTTON_BACK`).
  - **GPIOs directos:** `GPIO3.11` = `Play/Enter` (`BUTTON_SELECT`, mantener 3 s apaga), `GPIO1.6` = interruptor lateral de encendido/apagado (`PIN_KEY_POWER`).
- **Bluetooth:** controlador integrado sobre `bt-*-yp3.c` con caché de calibración RF (`bluetooth.cal`) y log `/.rockbox/bt_diag.txt`. No hay sintonizador ni transmisor FM en esta placa (`INPUT_SRC_CAPS = SRC_CAP_MIC`).

---

## 2. Qué incluye este port accesible

1. **Genny-ES TTS integrado en tiempo real (`apps/genny_tts.c`, `apps/genny_tts.h`, `apps/genny_voiceonly_es.h`):**
   - Síntesis de voz en español **100 % en C punto fijo** a `11,025 Hz` (relación exacta `1:4` con el DAC a `44.1 kHz`), ejecutando `genny_render_block_samples` desde SRAM (`.icode`) sin divisiones 64-bit (`0 ldivmod`) ni lecturas XIP a Flash en el bucle DSP.
   - Elimina la necesidad de archivos `.voice` pregrabados de varios megabytes; todas las frases y valores numéricos se sintetizan al vuelo en el chip.
   - Ajustes configurables con vista previa inmediata bajo **Configuración → Ajustes de voz**: *Velocidad*, *Tono*, *Perfil de voz* y *Acento* (*Seseo / Castellano*).
2. **Lector de pantalla completo y fallback TTS:**
   - Cadena de idiomas `espanol.lng` integrada en Flash (`HAVE_BUILTIN_LANGUAGE_ONLY`) y ampliada al 100 %.
   - Fallback automático en `apps/menu.c` y `apps/gui/option_select.c` para verbalizar entradas de texto sin `voice_id` en menús de plugins y selectores.
   - Menú Bluetooth (`apps/menus/bluetooth_menu.c`) y menú de grabación (`apps/recorder/recording.c`) completamente verbalizados, con diagnósticos persistentes en `/.rockbox/boot_diag.txt`, `/.rockbox/bt_diag.txt` y `/.rockbox/rec_diag.txt`.
3. **Ergonomía de botones (`apps/keymaps/keymap-yp3.c`):**
   - Navegación dual en menús/ajustes (`Vol+`/`Vol-` y `Izq`/`Der`).
   - Botón central **`REC`** asignado como **OK / Aceptar** (toque corto) y **Atrás / Cancelar** (mantener pulsado) con `pre = BUTTON_REC` (cero disparos falsos al soltar), reduciendo el desgaste de las teclas laterales.
   - Salto de volumen de `2.0 dB` por toque (`yp3_codec.h`).
4. **Visor de texto hablado en español (`apps/plugins/text_viewer/`):**
   - Asociado a `.txt`, `.md`, `.nfo` y `.log` mediante [`tools/pen133/viewers.config`](tools/pen133/viewers.config).
   - Codificación por defecto `UTF_8`, menú traducido al español y lectura automática de cada página al abrir y navegar (`Vol+`/`Vol-` o `Izq`/`Der` pasan página/línea; `REC` o `Play` corto silencia o relee; `Atrás` corto o mantener `REC` sale; mantener `Play` o `Atrás` abre el menú).

---

## 3. Advertencia de seguridad y respaldos

- **Este repositorio NO incluye** volcados propietarios del firmware de fábrica ni datos privados de NVRAM.
- **Haz siempre primero un respaldo completo de tus 2 MiB** antes de tocar la Flash usando [`tools/pen133/dump_sl6801.ps1`](tools/pen133/dump_sl6801.ps1) con la grabadora en modo bootloader ROM (`VID_301A&PID_2800`).
- Todos los scripts de flasheo (`flash_sl6801.ps1` y `restore_stock_sl6801.ps1`) verifican CRC32 sector a sector y **dejan intactos** el bootloader (`[0x000000..0x00E000)`) y la NVRAM (`[0x1FC000..0x200000)`).

---

## 4. Cómo compilar, empaquetar y flashear

### Requisitos
- Entorno **MSYS2** (Windows) o Linux con toolchain `arm-none-eabi-gcc` (probado con `10.3-2021.10`), `make`, `perl` y `zip`.
- **Python 3.12+** (para `tools/yp3/package.py` y el ensamblado de la imagen de 2 MiB).
- Payload SRAM de servicio `yp3_svc.bin` (obtenido de [`jaydens-tasty-slop/rockslop`](https://github.com/jaydens-tasty-slop/rockslop)) si vas a usar los scripts SCSI de [`tools/pen133/`](tools/pen133/).

### Compilación (MSYS2 bash)
```bash
mkdir -p build && cd build
../rockbox/tools/configure --target=yp3 --ram=1 --type=N --no-ccache --compiler-prefix=arm-none-eabi-

# En MSYS2 Windows, generar core_asmdefs.h sin CR si es necesario para plugins:
make NODEPS=1 -j4 rockbox.elf lib/rbcodec/codecs/xip/codecs.flash codecs apps/plugins/text_viewer/text_viewer.rock
```

### Empaquetado de imagen de 2 MiB (Python)
```powershell
$env:TC = "arm-none-eabi-"
python rockbox/tools/yp3/package.py build/rockbox.elf pen133_2.0.65_backup_2MB.bin out/pen133_rockbox_genny_2MB.bin
```
Después inserta `build/lib/rbcodec/codecs/xip/codecs.flash` en el offset `0x0E0000` de `out/pen133_rockbox_genny_2MB.bin` (manteniendo el tamaño total exacto en `2,097,152` bytes).

### Copia a la tarjeta / almacenamiento USB (`D:\.rockbox\`) y flasheo
1. Copia los `.codec` generados (`build/lib/rbcodec/codecs/*.codec`) a `D:\.rockbox\codecs\`.
2. Copia `build/apps/plugins/text_viewer/text_viewer.rock` a `D:\.rockbox\rocks\viewers\text_viewer.rock`.
3. Copia [`tools/pen133/viewers.config`](tools/pen133/viewers.config) a `D:\.rockbox\viewers.config`.
4. Con la grabadora en modo bootloader (`VID_301A&PID_2800`), flashea de forma segura:
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File tools/pen133/flash_sl6801.ps1 `
     -ImagePath out/pen133_rockbox_genny_2MB.bin `
     -BackupPath pen133_2.0.65_backup_2MB.bin `
     -SvcPath path/to/yp3_svc.bin
   ```
5. Para volver al firmware original de fábrica en cualquier momento:
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File tools/pen133/restore_stock_sl6801.ps1
   ```

---

## 5. Créditos y licencia

- Código fuente bajo licencia **GNU GPL v2+** (ver `COPYING`).
- Basado en **Rockbox** y en el trabajo previo de [`jaydens-tasty-slop/rockbox`](https://github.com/jaydens-tasty-slop/rockbox) / [`rockslop`](https://github.com/jaydens-tasty-slop/rockslop) para Smartlink SL6801 (`yp3`).
