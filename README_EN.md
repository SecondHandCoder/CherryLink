# CherryLink

[中文](README.md)

An open-source high-speed debugger/programmer based on **CH32F205 (ARM Cortex-M3)**, integrating **CMSIS-DAP (SWD / JTAG)**, a **Serial Memory & Voice IC Programmer (25/95 SPI, 24 I2C, ISD2360)**, a **USB-CDC Virtual Serial Port**, and a **High-Speed USB SD/TF Card Reader**.

## Reference Projects

Thanks to the developers of the following open-source projects:

1. USB protocol stack: [CherryUSB](https://github.com/cherry-embedded/CherryUSB)
2. RTOS: [rt-thread](https://github.com/RT-Thread/rt-thread)
3. Transport protocol: [DAPLink](https://github.com/ARMmbed/DAPLink)
4. SPI timing implementation: [vllink](https://github.com/vllogic/vllink_lite)

## Hardware & Memory Layout

- **MCU**: CH32F205 (ARM Cortex-M3, 144 MHz, 96-bit Unique ID at `0x1FFFF7E8`)
- **Memory**: 128 KB Flash, 32 KB SRAM
  - **Bootloader Partition**: `0x08000000 ~ 0x08001FFF` (`0x2000` / 8 KB)
  - **Application Partition**: `0x08002000 ~ 0x0801FFFF` (120 KB)
- **USB PHY**: On-chip USBHS (480 Mbps High-Speed), `VID=0x1A86`, `PID=0x0204`
  - **Application Mode**: `bcdDevice=0x0100`, 5-interface composite device (WinUSB DAP v2 / Programmer + CDC ACM + USB-MSC + HID DAP v1)
  - **Bootloader Mode**: `bcdDevice=0x0101`, single-interface WinUSB
  - **Unique Serial Number**: Both App and Bootloader dynamically format the 96-bit hardware UID into a 24-character uppercase hex `iSerialNumber`, enabling multi-device disambiguation and cross-mode tracking.

## Repository Structure

```text
CherryLink/
├── application/        # Application logic (DAP, CDC bridge, SD card reader, USB descriptors)
├── board/              # CH32F205 board support package
│   ├── device/         # MCU register definitions and memory/UID configuration
│   ├── drivers/        # Bare-metal peripheral drivers (clk/flash/usb/backup/time/watchdog/crc/sdio/dap/cdc_uart/prog_bus)
│   └── rtos/           # RT-Thread board port and Debug FinSH console driver
├── bootloader/         # 8 KB bare-metal WinUSB bootloader
├── cmsis-dap/          # CMSIS-DAP protocol handler, SWD/JTAG timing, and vendor command dispatch
├── programmer/         # Serial memory & voice IC programmer (SPI / I2C / ISD2360 + on-chip CRC32)
├── startup/            # Common C startup and GCC assembly startup files (startup/gcc/)
├── linker/             # GCC linker scripts (CherryLinkBoot.lds / CherryLinkApp.lds)
├── cmake/              # GCC toolchain configuration and native CMake merge script
├── third_party/        # Pruned third-party dependencies (cherry-usb / rt-thread / CMSIS_6)
└── hardware/           # Hardware schematic archive
```

## Development Environment & Build Route

The repository targets cross-platform (Windows / Linux / WSL) builds using **CMake + Ninja + `arm-none-eabi-gcc`** as the primary open-source build route:

- **Toolchain**: `arm-none-eabi-gcc` (Arm GNU Toolchain), `CMake` (>= 3.20), `Ninja`
- **Build All & Merge Firmware**:
  ```bash
  cmake -B build -G Ninja
  cmake --build build
  ```
- **Output Artifacts (in `build/output/`)**:
  - `CherryLinkBoot.elf/.bin/.hex`: 8 KB bare-metal bootloader (`-Os`)
  - `CherryLinkApp_Debug.elf/.bin/.hex`: Application firmware with RT-Thread FinSH debug console enabled (`-Og`)
  - `CherryLinkApp_Release.elf/.bin/.hex`: Release firmware with USB-CDC virtual serial bridge enabled (`-Ofast`)
  - `CherryLinkBootApp.bin/.hex`: Merged firmware generated natively by CMake + `arm-none-eabi-objcopy` (pads `Boot` with `0xFF` to `0x2000` and concatenates `App Release`)
- **Build Individual Targets**:
  ```bash
  cmake --build build --target CherryLinkBoot
  cmake --build build --target CherryLinkApp_Debug
  cmake --build build --target CherryLinkApp_Release
  ```

## Releases

- **Release Page**: [CherryLink Releases](https://github.com/SecondHandCoder/CherryLink/releases)
- **Versioning Scheme**: Uses date-based tags `vYYYYMMDD` as both the GitHub Release tag and the firmware product version (current version: `v20261222`), queryable via `ID_DAP_Info (0x00)` with `DAP_ID_PRODUCT_FW_VER (0x09)`.

## Features

### SWD / JTAG Debugging

1. Exposes dual **CMSIS-DAP v2 (WinUSB bulk, 512 B packets, protocol `"2.0.0"`, interface `"CherryLink CMSIS-DAP v2"`)** and **CMSIS-DAP v1 (HID interrupt, 64 B reports, protocol `"1.2.0"`, interface `"CherryLink CMSIS-DAP v1"`)** interfaces, automatically compatible with legacy and modern versions of Keil, IAR, OpenOCD, and pyOCD (driverless on Windows 10+; on Windows 7, v1 HID works out of the box while v2 requires manual WinUSB driver installation).
2. Maximum SWD clock speed: **18 Mb/s**; maximum JTAG clock speed: **9 Mb/s**.
3. **High-Z by Default on Power-Up**: `dap_init()` defaults to `DAP_PORT_DISABLED`, keeping all target I/O pins and level-shifter direction lines in High-Z until `ID_DAP_Connect (0x02)` is received, and returning them to High-Z on `ID_DAP_Disconnect (0x03)`.
4. Full `ID_DAP_Info` support (`0x01` Vendor, `0x02` Product, `0x03` 24-char UID serial number, `0x04` DAP version dynamically reporting `"2.0.0"` / `"1.2.0"`, `0x09` product firmware version `vYYYYMMDD`).
5. **Hardware-Cascaded Timestamp**: Uses `TIM2 + TIM3` cascaded in hardware as a 32-bit 144 MHz timer for CMSIS-DAP timestamps and microsecond delays without occupying the Cortex-M DWT unit.

### Serial Memory & Voice IC Programmer (SPI / I2C / ISD2360)

1. Multiplexes over the WinUSB CMSIS-DAP bulk endpoints via `ID_DAP_Vendor2 (0x82)` (protocol v1.0), with dynamic capability discovery via `PROG_SUB_GET_INFO (0x00)`.
2. **25 / 95 Series SPI Flash & EEPROM (`0x10 ~ 0x14`)**: Uses hardware `SPI2` + `DMA1` (up to **18 MHz**), supporting `2 × 2048 B` double-buffered streaming read/write (`0x11` / `0x12`), sector/chip erase, and on-chip hardware CRC32 verification.
3. **24 Series I2C EEPROM (`0x20 ~ 0x23`)**: Software bidirectional I2C with configurable clock rate and on-chip hardware CRC32 verification. **Note**: There are no on-board I2C pull-up resistors on the target connector; external pull-ups (2.2 kΩ ~ 4.7 kΩ to `Vref`) must be present on the target board.
4. **ISD2360 Voice IC Programming (`0x30 ~ 0x34`)**: Uses a 5-wire connection (`TCK=SCLK`, `TDI=MOSI`, `TDO=MISO`, `TMS=SSB`, `RX=RDY/BSYB`, `INTB` unconnected) with hardware `SPI2` in **Mode 3 (`CPOL=1, CPHA=1`)**, supporting raw full-duplex command transfer, hardware `RDY` (or microsecond delay) flow control, real-time MISO `INT` error capture, `2 × 2048 B` ping-pong streaming read/write, and on-chip CRC32 verification. Entering ISD2360 mode suspends DAP and USB-CDC (while keeping the USB-MSC TF card reader active) and restores them on exit or USB reset.
5. **Target Reset & Mutual Exclusion**: Supports explicit enter/exit (`PROG_SUB_ENTER` / `PROG_SUB_EXIT`) and manual `RST` / `CS` pin control (`PROG_SUB_SET_PIN`), mutually exclusive with SWD/JTAG and returning all pins to High-Z on exit.

### USB-CDC Virtual Serial Port

1. Standard USB-CDC ACM interface (driverless on Windows 10 and above; Windows 7 requires a CDC driver).
2. `Release` firmware provides high-speed DMA ping-pong / circular-buffered USB-CDC bridging up to **4.5 Mb/s** (hardware limit of `USART2` on 72 MHz APB1 without `OVER8`); `Debug` firmware uses the same UART for the RT-Thread FinSH console.

### SD / TF Card Reader (USB-MSC)

1. Built on USB 2.0 High-Speed Mass Storage and a 4-bit SDIO DMA driver with continuous `CMD18`/`CMD25` streaming.
2. Features **EXTI + 250 ms periodic polling** hotplug detection with automatic init retries, `3000 ms` transfer timeout for consumer NAND GC pauses, and automatic card recovery with clock step-down retries (36 -> 24 -> 18 -> 12 MHz) on transient errors.

### WinUSB Bootloader

1. Built-in 8 KB bootloader using a custom WinUSB bulk protocol with hardware CRC32 verification, requiring no extra DFU driver.
2. Shares the same 24-character hardware UID serial number as the Application while distinguishing `bcdDevice` (`0x0101` for Bootloader vs. `0x0100` for App) to prevent Windows descriptor cache collisions.
3. **Safe Abort & Anti-Brick Protection**: Supports `BOOT_CMD_ABORT (0x40)` to safely reset back to the Application when Flash has not been erased and the vector table is intact; once erasing begins, abort is rejected, and any interrupted update stays in Bootloader for clean recovery on re-plug.

## Pinout

| Pin Name | Debug (SWD / JTAG) | Programmer (25/95 SPI) | Programmer (24 I2C) | Programmer (ISD2360) | Common / UART |
| :---: | :---: | :---: | :---: | :---: | :---: |
| RX | - | - | - | `RDY/BSYB` (flow control; CDC paused) | Virtual UART RX (`FinSH` RX in Debug build) |
| TX | - | - | - | - (`INTB` unconnected) | Virtual UART TX (`FinSH` TX in Debug build) |
| TDI | JTAG `TDI` | `MOSI` | - | `MOSI` | - |
| TDO | JTAG `TDO` | `MISO` | - | `MISO` | - |
| TCK | SWD `SWCLK` / JTAG `TCK` | `CLK` | `SCL` (external pull-up req.) | `SCLK` (SPI Mode 3) | - |
| TMS | SWD `SWDIO` / JTAG `TMS` | `CS#` (active low) | `SDA` (external pull-up req.) | `SSB` (active low) | - |
| RST | Target Reset (`nRST`) | Optional `nRST` control | Optional `nRST` control | Optional `nRST` control | Open-drain (10 kΩ pull-up to `Vref`) |
| Vref | - | - | - | Reference voltage (2.4V~5.5V supported) | Reference voltage input (max 5V; sets level-shifter I/O voltage) |
| 3.3V | - | - | - | 3.3V power output | 3.3V power output |
| 5V | - | - | - | 5V power output | 5V power output |
| GND*2 | - | - | - | Ground | Ground |

## LED Status Indicators

Besides the 3.3V power LED `LED2`, the onboard dual-color LED `LED1` is controlled by `CON_LED` (`PC7`, connection/mode) and `STA_LED` (`PC6`, status/activity):

| Function / State | `CON_LED` (`PC7`) | `STA_LED` (`PC6`) | Auto-Off / Recovery |
| :---: | :---: | :---: | :--- |
| **Idle** | Off | Off | Only `LED2` remains on |
| **CMSIS-DAP (v2 / v1)** | Solid On | 10 Hz blink on bus activity; Solid On on `HostStatus(Running)` | Turns off immediately on `DAP_Disconnect` / mode switch / USB reset |
| **Programmer (SPI / I2C / ISD2360)** | 2 Hz slow blink | 10 Hz blink during erase/write/read/verify | Turns off immediately on `PROG_SUB_EXIT` / USB reset |
| **USB-CDC Virtual UART** | Preserves primary mode | 10 Hz blink on TX/RX traffic | Turns off 40 ms after traffic stops |
| **TF Card Reader (USB-MSC)** | Preserves primary mode | 10 Hz blink on sector/stream I/O | Turns off 40 ms after I/O completes |

## Hardware Files

| File | Description |
| :---: | :--- |
| [hardware/SCH_CherryLink.pdf](hardware/SCH_CherryLink.pdf) | CherryLink hardware schematic (PDF) |
