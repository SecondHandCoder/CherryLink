# CherryLink

[English](README_EN.md)

基于 **CH32F205 (ARM Cortex-M3)** 的开源高速调试器/编程器，集 **CMSIS-DAP（SWD / JTAG）**、**USB-CDC 虚拟串口** 与 **USB 高速 TF/SD 读卡器** 于一体。

## 参考项目

感谢以下开源项目及其开发人员：

1. USB 协议栈：[CherryUSB](https://github.com/cherry-embedded/CherryUSB)
2. 实时操作系统：[rt-thread](https://github.com/RT-Thread/rt-thread)
3. 传输协议：[DAPLink](https://github.com/ARMmbed/DAPLink)
4. SPI 模拟接口时序：[vllink](https://github.com/vllogic/vllink_lite)

## 硬件规格与分区

- **主控芯片**：CH32F205（ARM Cortex-M3，144 MHz）
- **存储资源**：Flash 128 KB、SRAM 32 KB
  - **Bootloader 分区**：`0x08000000 ~ 0x08001FFF`（`0x2000` / 8 KB）
  - **Application 分区**：`0x08002000 ~ 0x0801FFFF`（120 KB）
- **USB 接口**：片上 USBHS（480 Mbps 高速 PHY）

## 目录结构

```text
CherryLink/
├── application/        # 应用层主逻辑（DAP、CDC、SD 读卡器与 USB 描述符）
├── board/              # CH32F205 板级支持
│   ├── device/         # 芯片寄存器定义与内存配置
│   ├── drivers/        # 裸机外设驱动（clk/flash/usb/backup/time/watchdog/crc/sdio/dap/cdc_uart）
│   └── rtos/           # RT-Thread 板级适配与 Debug FinSH 控制台驱动
├── bootloader/         # 8 KB 裸机 WinUSB Bootloader
├── cmsis-dap/          # CMSIS-DAP 协议解析与 SWD/JTAG 时序实现
├── startup/            # 公共 C 启动代码及 GCC 汇编启动文件（startup/gcc/）
├── linker/             # GCC 链接脚本（CherryLinkBoot.lds / CherryLinkApp.lds）
├── cmake/              # GCC 工具链配置与 CMake 原生固件合并脚本
├── third_party/        # 裁剪后的第三方依赖（cherry-usb / rt-thread / CMSIS_6）
└── hardware/           # 硬件原理图归档
```

## 开发环境与构建路线

版本库面向跨平台（Windows / Linux / WSL）构建，采用 **CMake + Ninja + `arm-none-eabi-gcc`** 作为开源主构建路线：

- **工具链**：`arm-none-eabi-gcc`（Arm GNU Toolchain）、`CMake`（>= 3.20）、`Ninja`
- **一键构建与整包合成**：
  ```bash
  cmake -B build -G Ninja
  cmake --build build
  ```
- **构建产物（位于 `build/output/`）**：
  - `CherryLinkBoot.elf/.bin/.hex`：8 KB 裸机引导程序（`-Os`）
  - `CherryLinkApp_Debug.elf/.bin/.hex`：带 RT-Thread FinSH 调试终端的应用固件（`-Og`）
  - `CherryLinkApp_Release.elf/.bin/.hex`：启用 USB-CDC 虚拟串口桥接的发布固件（`-Ofast`）
  - `CherryLinkBootApp.bin/.hex`：由 CMake 原生配合 `arm-none-eabi-objcopy` 将 `Boot` 用 `0xFF` 填充至 `0x2000` 后与 `App Release` 拼接生成的整包固件
- **按需编译单个目标**：
  ```bash
  cmake --build build --target CherryLinkBoot
  cmake --build build --target CherryLinkApp_Debug
  cmake --build build --target CherryLinkApp_Release
  ```

## 功能描述

### SWD / JTAG 调试

1. 采用 USB WinUSB 免驱接口（Windows 10 及以上免驱，Windows 7 需手动安装 WinUSB 驱动），兼容 Keil、IAR、OpenOCD、pyOCD 等主流调试工具。
2. SWD 接口最高支持 **18 Mb/s**。
3. JTAG 接口最高支持 **9 Mb/s**。

### USB-CDC 虚拟串口

1. 采用标准 USB-CDC ACM 接口（Windows 10 及以上免驱，Windows 7 需安装 CDC 驱动）。
2. `Release` 固件启用高速 DMA 乒乓/环形缓冲 USB-CDC 串口透传，最高支持 **4.5 Mb/s**（受限于 CH32F205 `USART2` 挂载于 72 MHz APB1 且无 `OVER8` 模式）；`Debug` 固件将该串口用作 RT-Thread FinSH 调试终端。

### SD / TF 读卡器（USB-MSC）

1. 基于 USB 2.0 高速 Mass Storage 接口与硬件 SDIO 4-bit DMA 驱动，支持连续流式读写加速与卡检测（CD）热插拔识别。

### WinUSB Bootloader

1. 内置 8 KB 轻量级 Bootloader，使用自定义 WinUSB 批量传输协议与硬件 CRC 校验实现固件更新，无需安装额外 DFU 驱动。

## 接口描述

| 接口名称 | 功能描述 |
| :---: | :---: |
| RX | 虚拟串口接收脚（Debug 模式为 FinSH RX） |
| TX | 虚拟串口发送脚（Debug 模式为 FinSH TX） |
| TDI | JTAG 接口 TDI 脚 |
| TDO | JTAG 接口 TDO 脚 |
| TCK | JTAG 接口或 SWD 接口 TCK/SWCLK 脚 |
| TMS | JTAG 接口或 SWD 接口 TMS/SWDIO 脚 |
| GND*2 | 地脚 |
| 3.3V | 3.3V 输出脚 |
| RST | 复位脚（nRST） |
| Vref | 参考电压输入脚（最高 5V，决定外部电平转换输出电平） |
| 5V | 5V 输出脚 |

## 硬件文件说明

| 文件名称 | 文件说明 |
| :---: | :--- |
| [hardware/SCH_CherryLink.pdf](hardware/SCH_CherryLink.pdf) | CherryLink 硬件原理图 PDF |

## 后续计划

1. 开发配套上位机工具以配合 WinUSB Bootloader 实现免调试器一键固件升级。
2. 增加 SPI Flash 烧录支持及配套上位机功能。
