# CherryLink

[中文](README.md)

An open-source high-speed debugger/programmer based on **CH32F205 (ARM Cortex-M3)**, integrating **CMSIS-DAP (SWD / JTAG)**, **USB-CDC Virtual Serial Port**, and a **High-Speed USB SD/TF Card Reader**.

## Reference Projects

Thanks to the developers of the following open-source projects:

1. USB protocol stack: [CherryUSB](https://github.com/cherry-embedded/CherryUSB)
2. RTOS: [rt-thread](https://github.com/RT-Thread/rt-thread)
3. Transport protocol: [DAPLink](https://github.com/ARMmbed/DAPLink)
4. SPI timing implementation: [vllink](https://github.com/vllogic/vllink_lite)

## Hardware & Memory Layout

- **MCU**: CH32F205 (ARM Cortex-M3, 144 MHz)
- **Memory**: 128 KB Flash, 32 KB SRAM
  - **Bootloader Partition**: `0x08000000 ~ 0x08001FFF` (`0x2000` / 8 KB)
  - **Application Partition**: `0x08002000 ~ 0x0801FFFF` (120 KB)
- **USB PHY**: On-chip USBHS (480 Mbps High-Speed)

## Repository Structure

```text
CherryLink/
├── application/        # Application logic (DAP, CDC bridge, SD card reader, USB descriptors)
├── board/              # CH32F205 board support package
│   ├── device/         # MCU register definitions and memory configuration
│   ├── drivers/        # Bare-metal peripheral drivers (clk/flash/usb/backup/time/watchdog/crc/sdio/dap/cdc_uart)
│   └── rtos/           # RT-Thread board port and Debug FinSH console driver
├── bootloader/         # 8 KB bare-metal WinUSB bootloader
├── cmsis-dap/          # CMSIS-DAP protocol handler and SWD/JTAG timing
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

## Features

### SWD / JTAG Debugging

1. Uses a driverless USB WinUSB interface on Windows 10 and above (Windows 7 requires manual WinUSB driver installation), compatible with Keil, IAR, OpenOCD, and pyOCD.
2. Maximum SWD clock speed: **18 Mb/s**.
3. Maximum JTAG clock speed: **9 Mb/s**.

### USB-CDC Virtual Serial Port

1. Standard USB-CDC ACM interface (driverless on Windows 10 and above; Windows 7 requires a CDC driver).
2. `Release` firmware provides high-speed DMA ping-pong / circular-buffered USB-CDC bridging up to **4.5 Mb/s** (hardware limit of `USART2` on 72 MHz APB1 without `OVER8`); `Debug` firmware uses the same UART for the RT-Thread FinSH console.

### SD / TF Card Reader (USB-MSC)

1. Built on USB 2.0 High-Speed Mass Storage and a 4-bit SDIO DMA driver with continuous streaming optimization and card-detect (CD) hotplug handling.

### WinUSB Bootloader

1. Built-in 8 KB bootloader using a custom WinUSB bulk protocol with hardware CRC verification, requiring no extra DFU driver.

## Pinout

| Pin Name | Description |
| :---: | :---: |
| RX | Virtual serial port RX (`FinSH` RX in Debug build) |
| TX | Virtual serial port TX (`FinSH` TX in Debug build) |
| TDI | JTAG TDI |
| TDO | JTAG TDO |
| TCK | JTAG TCK / SWD SWCLK |
| TMS | JTAG TMS / SWD SWDIO |
| GND*2 | Ground |
| 3.3V | 3.3V power output |
| RST | Target reset (nRST) |
| Vref | Target reference voltage input (max 5V; sets level-shifter I/O voltage) |
| 5V | 5V power output |

## Hardware Files

| File | Description |
| :---: | :--- |
| [hardware/SCH_CherryLink.pdf](hardware/SCH_CherryLink.pdf) | CherryLink hardware schematic (PDF) |

## TODO

1. Develop a companion host tool for the WinUSB bootloader to support one-click firmware updates.
2. Add SPI Flash programming support with host tool integration.
