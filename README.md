# Rockbox SL6801 (`pen133_2.0.65`) with Genny-ES Real-Time Spanish TTS

Accessible **Rockbox** port for generic digital voice recorders based on the **Smartlink SL6801** SoC (board / stock firmware **`pen133_2.0.65`**, 2 MiB SPI NOR Flash, 512 KiB SRAM, **ST7735S** 128×160 LCD, integrated Bluetooth audio, and dual analog microphones), built on top of the SL6801/`yp3` base port from [`jaydens-tasty-slop/rockbox`](https://github.com/jaydens-tasty-slop/rockbox).

---

## 1. Target Hardware (`pen133_2.0.65`)

Full pinout, register, and stock-firmware disassembly details are documented in [`tools/pen133/hardware_analysis.md`](tools/pen133/hardware_analysis.md). Key hardware differences compared to base `yp3`:

- **SoC & Memory:** Smartlink **SL6801** (ARM Cortex-M4F, `CPUID 0x410FC241`), 512 KiB SRAM (`0x00800000..0x0087FFFF`), **2 MiB** SPI NOR Flash (`JEDEC 85 60 15`, XIP-mapped at `0x00C00000`).
- **LCD Display:** **ST7735S** controller (`128×160` RGB565) with PWM backlight on `GPIO1.17` (`firmware/target/arm/sl6801/yp3/lcd-yp3.c`, `backlight-yp3.c`).
- **Audio & Headphones:**
  - `GPIO1.19` enables the headphone output stage (`PIN_EAR_EN` / `PIN_EAR_MUTE`, owned by `PIN_OWNER_AUDIO` in `audiohw-yp3.c`).
  - `GPIO1.30` enables the internal speaker amplifier (`PIN_AMP_ON` / `PIN_AMP_OFF`).
  - Microphone capture via SL6801 ADC/DMA (`capture-yp3.c`).
- **Buttons (`button-yp3.c`, `button-target.h`):**
  - **ADC resistor ladder (channel 1):** `Vol+` (`BUTTON_VOL_UP`), `Vol-` (`BUTTON_VOL_DOWN`), `Right` (`BUTTON_RIGHT`), `Left` (`BUTTON_LEFT`), `REC` (`BUTTON_REC`), and `Back/Mode` (`BUTTON_BACK`).
  - **Direct GPIOs:** `GPIO3.11` = `Play/Enter` (`BUTTON_SELECT`, hold 3 s for clean shutdown), `GPIO1.6` = side power switch (`PIN_KEY_POWER`).
- **Bluetooth:** On-chip controller driven by `bt-*-yp3.c` with persistent RF calibration cache (`bluetooth.cal`) and `/.rockbox/bt_diag.txt` telemetry. This board has no FM tuner/transmitter (`INPUT_SRC_CAPS = SRC_CAP_MIC`).

---

## 2. Accessibility & Port Features

1. **Genny-ES Real-Time Fixed-Point Spanish TTS (`apps/genny_tts.c`, `apps/genny_tts.h`, `apps/genny_voiceonly_es.h`):**
   - **100% pure-C fixed-point** Spanish speech synthesizer at `11,025 Hz` (exact `1:4` ratio to the `44.1 kHz` DAC), running `genny_render_block_samples` directly from SRAM (`.icode`) with zero 64-bit divisions (`0 ldivmod`) and zero XIP Flash fetches in the DSP loop.
   - Eliminates multi-megabyte pre-recorded `.voice` clip packs: all menus, settings, numbers, units, battery status, filenames, and prompts are synthesized on the fly on the MCU.
   - Live-preview settings under **Settings → Voice Settings**: *Rate*, *Pitch*, *Voice Profile*, and *Accent* (*Seseo / Castilian*).
2. **Full Screen-Reader UI & TTS Fallback:**
   - Built-in Spanish language pack in Flash (`HAVE_BUILTIN_LANGUAGE_ONLY`) with complete `espanol.lang` coverage.
   - Automatic raw-string TTS fallback in `apps/menu.c` and `apps/gui/option_select.c` so plugin menus and option screens without a `voice_id` speak automatically.
   - Fully voiced Bluetooth menu (`apps/menus/bluetooth_menu.c`) and recording menu (`apps/recorder/recording.c`), plus persistent diagnostics in `/.rockbox/boot_diag.txt`, `/.rockbox/bt_diag.txt`, and `/.rockbox/rec_diag.txt`.
3. **Ergonomic Keymap (`apps/keymaps/keymap-yp3.c`):**
   - Dual menu/option navigation (`Vol+`/`Vol-` and `Left`/`Right`).
   - Center **`REC`** button mapped as **OK / Select** (short tap) and **Secondary Back / Cancel** (long press) using `pre = BUTTON_REC` (zero false triggers on release) to reduce wear on the side keys.
   - `2.0 dB` volume step per press (`yp3_codec.h`).
4. **Voiced Text Viewer Plugin (`apps/plugins/text_viewer/`):**
   - Associated with `.txt`, `.md`, `.nfo`, and `.log` files via [`tools/pen133/viewers.config`](tools/pen133/viewers.config).
   - Defaults to `UTF_8` encoding with a Spanish-translated plugin menu and automatic per-page speech output (`Vol+`/`Vol-` or `Left`/`Right` scroll pages/lines; short `REC` or `Play` mutes/re-reads the current page; short `Back` or holding `REC` exits; holding `Play` or `Back` opens the viewer menu).

---

## 3. Safety & Backup Warning

- **This repository does NOT include** any proprietary stock firmware dumps or private NVRAM data.
- **Always dump a full 2 MiB backup from your own device first** before writing to flash, using [`tools/pen133/dump_sl6801.ps1`](tools/pen133/dump_sl6801.ps1) while the recorder is in ROM bootloader mode (`USB\VID_301A&PID_2800` — hold **`Vol+`** while connecting the USB cable to the PC).
- The provided flashing scripts (`flash_sl6801.ps1` and `restore_stock_sl6801.ps1`) perform sector-by-sector CRC32 verification and **always keep** the bootloader (`[0x000000..0x00E000)`) and NVRAM (`[0x1FC000..0x200000)`) untouched.

---

## 4. Building, Packaging & Flashing

### Prerequisites
- **MSYS2** (Windows) or Linux with `arm-none-eabi-gcc` (tested with `10.3-2021.10`), `make`, `perl`, and `zip`.
- **Python 3.12+** (for `tools/yp3/package.py` and assembling the 2 MiB flash image).
- SRAM flash service payload `yp3_svc.bin` (from [`jaydens-tasty-slop/rockslop`](https://github.com/jaydens-tasty-slop/rockslop)) if using the SCSI PowerShell tools under [`tools/pen133/`](tools/pen133/).

### Build (MSYS2 / Linux bash)
```bash
mkdir -p build && cd build
../rockbox/tools/configure --target=yp3 --ram=1 --type=N --no-ccache --compiler-prefix=arm-none-eabi-

# Note: on Windows MSYS2, strip CR from asmdefs output if building plugins with NODEPS=1
make NODEPS=1 -j4 rockbox.elf lib/rbcodec/codecs/xip/codecs.flash codecs apps/plugins/text_viewer/text_viewer.rock apps/plugins/pitch_screen.rock
```

### Package 2 MiB Flash Image (Python)
```powershell
$env:TC = "arm-none-eabi-"
python rockbox/tools/yp3/package.py build/rockbox.elf pen133_2.0.65_backup_2MB.bin out/pen133_rockbox_genny_2MB.bin
```
Then overlay `build/lib/rbcodec/codecs/xip/codecs.flash` at file offset `0x0E0000` in `out/pen133_rockbox_genny_2MB.bin` (keeping the exact `2,097,152`-byte size).

### Copy Card Assets (`D:\.rockbox\`) & Flash
1. Copy built codecs (`build/lib/rbcodec/codecs/*.codec`) to `D:\.rockbox\codecs\`.
2. Copy `build/apps/plugins/text_viewer/text_viewer.rock` and `build/apps/plugins/pitch_screen.rock` to `D:\.rockbox\rocks\viewers\`.
3. Copy [`tools/pen133/viewers.config`](tools/pen133/viewers.config) to `D:\.rockbox\viewers.config` and [`tools/pen133/eqs/*.cfg`](tools/pen133/eqs/) to `D:\.rockbox\eqs\`.
4. Put the recorder in ROM bootloader mode (`VID_301A&PID_2800`) by **holding `Vol+` while connecting USB to the PC**, and flash safely:
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File tools/pen133/flash_sl6801.ps1 `
     -ImagePath out/pen133_rockbox_genny_2MB.bin `
     -BackupPath pen133_2.0.65_backup_2MB.bin `
     -SvcPath path/to/yp3_svc.bin
   ```
5. Restore stock firmware at any time with:
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File tools/pen133/restore_stock_sl6801.ps1
   ```

---

## 5. Credits & License

- Licensed under **GNU GPL v2+** (see `COPYING`).
- Based on **Rockbox** and the Smartlink SL6801 (`yp3`) work by [`jaydens-tasty-slop/rockbox`](https://github.com/jaydens-tasty-slop/rockbox) and [`rockslop`](https://github.com/jaydens-tasty-slop/rockslop).
