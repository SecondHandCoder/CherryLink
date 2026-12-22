# CherryLink

[English](README_EN.md)

基于 **CH32F205 (ARM Cortex-M3)** 的开源高速调试器 / 编程器，集 **CMSIS-DAP（SWD / JTAG）**、**串行存储与语音芯片编程器（25/95 SPI、24 I2C、ISD2360）**、**USB-CDC 虚拟串口** 与 **USB 高速 TF/SD 读卡器** 于一体。

## 参考项目

感谢以下开源项目及其开发人员：

1. USB 协议栈：[CherryUSB](https://github.com/cherry-embedded/CherryUSB)
2. 实时操作系统：[rt-thread](https://github.com/RT-Thread/rt-thread)
3. 传输协议：[DAPLink](https://github.com/ARMmbed/DAPLink)
4. SPI 模拟接口时序：[vllink](https://github.com/vllogic/vllink_lite)

## 硬件规格与分区

- **主控芯片**：CH32F205（ARM Cortex-M3，144 MHz，片内 96-bit 唯一 ID `0x1FFFF7E8`）
- **存储资源**：Flash 128 KB、SRAM 32 KB
  - **Bootloader 分区**：`0x08000000 ~ 0x08001FFF`（`0x2000` / 8 KB）
  - **Application 分区**：`0x08002000 ~ 0x0801FFFF`（120 KB）
- **USB 接口**：片上 USBHS（480 Mbps 高速 PHY），`VID=0x1A86`、`PID=0x0204`
  - **Application 模式**：`bcdDevice=0x0100`，5 接口复合设备（WinUSB DAP v2 / Programmer + CDC ACM + USB-MSC + HID DAP v1）
  - **Bootloader 模式**：`bcdDevice=0x0101`，单接口 WinUSB
  - **唯一序列号**：App 与 Bootloader 均基于片内 96-bit UID 动态生成 24 位大写十六进制 `iSerialNumber`，支持多设备并联区分与同机状态追踪

## 目录结构

```text
CherryLink/
├── application/        # 应用层主逻辑（DAP、CDC、SD 读卡器、USB 描述符）
├── board/              # CH32F205 板级支持
│   ├── device/         # 芯片寄存器定义与内存/UID 配置
│   ├── drivers/        # 裸机外设驱动（clk/flash/usb/backup/time/watchdog/crc/sdio/dap/cdc_uart/prog_bus）
│   └── rtos/           # RT-Thread 板级适配与 Debug FinSH 控制台驱动
├── bootloader/         # 8 KB 裸机 WinUSB Bootloader
├── cmsis-dap/          # CMSIS-DAP 协议解析、SWD/JTAG 时序及 Vendor 指令分派
├── programmer/         # 串行存储与语音芯片编程器（SPI / I2C / ISD2360 + 片上 CRC32）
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

## 版本发布

- **发布地址**：[CherryLink Releases](https://github.com/SecondHandCoder/CherryLink/releases)
- **版本命名规范**：以日期 `vYYYYMMDD` 作为发布标签与固件产品版本号（当前版本：`v20261222`），可通过 `ID_DAP_Info (0x00)` 查询 `DAP_ID_PRODUCT_FW_VER (0x09)` 获取。

## 功能描述

### SWD / JTAG 调试

1. 同时提供 **CMSIS-DAP v2（WinUSB 批量传输，512 B 包长，协议版本 `"2.0.0"`，接口名 `"CherryLink CMSIS-DAP v2"`）** 与 **CMSIS-DAP v1（HID 中断传输，64 B 报告，协议版本 `"1.2.0"`，接口名 `"CherryLink CMSIS-DAP v1"`）** 双接口，自动兼容高/低版本 Keil、IAR、OpenOCD、pyOCD 等主流调试工具（Windows 10 及以上全免驱，Windows 7 下 v1 HID 即插即用、v2 需手动安装 WinUSB 驱动）。
2. SWD 接口最高支持 **18 Mb/s**，JTAG 接口最高支持 **9 Mb/s**。
3. **上电默认高阻态**：`dap_init()` 默认初始化为 `DAP_PORT_DISABLED`，所有目标接口引脚与电平转换方向脚均保持高阻输入，直至收到 `ID_DAP_Connect (0x02)` 后才输出驱动，断开时发送 `ID_DAP_Disconnect (0x03)` 即回归高阻。
4. 完整支持 `ID_DAP_Info` 设备信息查询（`0x01` Vendor、`0x02` Product、`0x03` 24 位 UID 序列号、`0x04` 按通道动态返回 `"2.0.0"` / `"1.2.0"`、`0x09` 产品固件版本 `vYYYYMMDD`）。
5. **硬件级联高精度时间戳**：片上采用 `TIM2 + TIM3` 硬件级联 32-bit（144 MHz）定时器提供 CMSIS-DAP 时间戳与微秒基准，不占用调试器 DWT 模块。

### 串行存储与语音芯片编程器（SPI / I2C / ISD2360）

1. 通过 CMSIS-DAP 扩展指令 `ID_DAP_Vendor2 (0x82)` 复用 WinUSB DAP 批量端点通信，协议版本 `1.0`，支持通过 `PROG_SUB_GET_INFO (0x00)` 动态查询设备能力位掩码。
2. **25 / 95 系列 SPI Flash & EEPROM（`0x10 ~ 0x14`）**：基于硬件 `SPI2` + `DMA1`（最高 **18 MHz**），支持 `2 × 2048 B` 双缓冲高速流式读写（`0x11` / `0x12`）、扇区/整片擦除及片上硬件 CRC32 校验。
3. **24 系列 I2C EEPROM（`0x20 ~ 0x23`）**：软件模拟双向 I2C 总线，支持自定义速率读写及片上硬件 CRC32 校验。**注意**：设备端 I2C 引脚无板载上拉电阻，连接目标板时需确保外部已接上拉电阻（推荐 2.2 kΩ ~ 4.7 kΩ 至 `Vref`）。
4. **ISD2360 语音芯片烧写（`0x30 ~ 0x34`）**：5 线直连接口（`TCK=SCLK`、`TDI=MOSI`、`TDO=MISO`、`TMS=SSB`、`RX=RDY/BSYB`，`INTB` 悬空），硬件 `SPI2` 运行于 **Mode 3 (`CPOL=1, CPHA=1`)**，支持透传控制、硬件 `RDY` 流控（或微秒延时流控）、MISO `INT` 位实时错误捕获、2 KB 乒乓流式烧写/回读及片上 CRC32 校验。进入 ISD2360 模式时自动互斥 DAP 与暂停 USB-CDC 串口（保留 TF 读卡器正常使用），退出或 USB 复位后自动恢复。
5. **目标复位与互斥控制**：支持进入/退出总线模式（`PROG_SUB_ENTER` / `PROG_SUB_EXIT`）与手动控制 `RST` / `CS` 引脚（`PROG_SUB_SET_PIN`），并与 SWD/JTAG 调试端口互斥安全切换，退出后自动恢复高阻态。

### USB-CDC 虚拟串口

1. 采用标准 USB-CDC ACM 接口（Windows 10 及以上免驱，Windows 7 需安装 CDC 驱动）。
2. `Release` 固件启用高速 DMA 乒乓/环形缓冲 USB-CDC 串口透传，最高支持 **4.5 Mb/s**（受限于 CH32F205 `USART2` 挂载于 72 MHz APB1 且无 `OVER8` 模式）；`Debug` 固件将该串口用作 RT-Thread FinSH 调试终端。

### SD / TF 读卡器（USB-MSC）

1. 基于 USB 2.0 高速 Mass Storage 接口与硬件 SDIO 4-bit DMA 驱动，支持连续 `CMD18`/`CMD25` 流式读写加速。
2. 支持 **EXTI 中断 + 250 ms 周期巡检**热插拔识别与自动重初始化，兼容消费级 TF 卡高达 `3000 ms` 的内部 GC 忙等待，并在传输出现瞬态错误时自动执行卡状态恢复与阶梯降频重试（36 -> 24 -> 18 -> 12 MHz）。

### WinUSB Bootloader

1. 内置 8 KB 轻量级 Bootloader，使用自定义 WinUSB 批量传输协议与硬件 CRC32 校验实现固件更新，无需安装额外 DFU 驱动。
2. Bootloader 与 App 共享同一 24 位硬件 UID 序列号并区分 `bcdDevice`（Bootloader `0x0101` / App `0x0100`），避免 Windows 描述符缓存冲突。
3. **安全取消与防变砖**：支持 `BOOT_CMD_ABORT (0x40)` 退出指令——在未擦写 Flash 且原 App 向量表完整前允许安全退出并复位回 App；一旦开始擦写即拒绝退出以保护固件完整性，异常断电重启后仍可自动驻留 Bootloader 重新刷写恢复。

## 接口描述

| 接口名称 | 调试模式（SWD / JTAG） | 编程器模式（25/95 SPI） | 编程器模式（24 I2C） | 编程器模式（ISD2360） | 通用 / 串口 |
| :---: | :---: | :---: | :---: | :---: | :---: |
| RX | - | - | - | `RDY/BSYB`（硬件流控，CDC 暂停） | 虚拟串口 RX（Debug 为 FinSH RX） |
| TX | - | - | - | -（`INTB` 悬空不接） | 虚拟串口 TX（Debug 为 FinSH TX） |
| TDI | JTAG `TDI` | `MOSI` | - | `MOSI` | - |
| TDO | JTAG `TDO` | `MISO` | - | `MISO` | - |
| TCK | SWD `SWCLK` / JTAG `TCK` | `CLK` | `SCL`（需外部上拉） | `SCLK`（SPI Mode 3） | - |
| TMS | SWD `SWDIO` / JTAG `TMS` | `CS#`（低有效） | `SDA`（需外部上拉） | `SSB`（低有效） | - |
| RST | 复位脚（`nRST`） | 可选目标板 `nRST` 控制 | 可选目标板 `nRST` 控制 | 可选目标板 `nRST` 控制 | 开漏输出（10 kΩ 上拉至 `Vref`） |
| Vref | - | - | - | 参考电压（支持 2.4V~5.5V） | 参考电压输入（最高 5V，决定电平转换 I/O 电平） |
| 3.3V | - | - | - | 3.3V 电源输出 | 3.3V 电源输出 |
| 5V | - | - | - | 5V 电源输出 | 5V 电源输出 |
| GND*2 | - | - | - | 地脚 | 地脚 |

## 指示灯状态说明

硬件除 `LED2`（3.3V 电源指示灯常亮）外，板载双色指示灯 `LED1` 由 `CON_LED`（`PC7`，连接/模式指示）与 `STA_LED`（`PC6`，状态/活动指示）组成：

| 功能 / 状态 | `CON_LED` (`PC7`) | `STA_LED` (`PC6`) | 退出 / 恢复 |
| :---: | :---: | :---: | :--- |
| **空闲待机** | 灭 | 灭 | 仅 `LED2` 电源灯亮 |
| **CMSIS-DAP（v2 / v1）** | 常亮 | 10 Hz 闪烁（总线活动）；`HostStatus(Running)` 常亮 | `DAP_Disconnect` / 切出 / USB 复位立即全灭 |
| **编程器（SPI / I2C / ISD2360）** | 2 Hz 慢闪 | 10 Hz 闪烁（擦/写/读/校验） | `PROG_SUB_EXIT` / USB 复位立即全灭 |
| **USB-CDC 虚拟串口** | 保持当前主模式 | 10 Hz 闪烁（TX/RX 数据收发） | 停止收发 40 ms 后自动熄灭 |
| **TF 读卡器（USB-MSC）** | 保持当前主模式 | 10 Hz 闪烁（扇区/流式读写） | 读写结束 40 ms 后自动熄灭 |

## 硬件文件说明

| 文件名称 | 文件说明 |
| :---: | :--- |
| [hardware/SCH_CherryLink.pdf](hardware/SCH_CherryLink.pdf) | CherryLink 硬件原理图 PDF |
