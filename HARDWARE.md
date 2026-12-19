# 硬件
ESP32-S3 V2，16MB Flash、8MB OPI PSRAM；ST7789 LCD，CST3530触摸，QMI8658与PCF85063。官方驱动复制自独立工作副本。详见 ~/esp32/README.md。已接入 RTC 只读模式，以及 QMI8658C 加速度采样。

## 真机记录
- ESP32-S3 MAC `7c:0c:5f:49:1b:48`，USB 串口为 `/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_7C:0C:5F:49:1B:48-if00`。
- 应用启动日志确认 PSRAM 8,388,608 字节，RGB565 缓冲区分配成功，CST3530 探测成功；横屏方向、色序和触摸位置仍待现场验收。
- 出厂备份：`~/esp32/firmware/factory-20261217-7c0c5f491b48.bin`，16,777,216 字节。SHA256 `5c4db09bb978ec4ae08b07a8d613b70973bf913a0653a384222bbbc18394b2b6`，已校验。
- PCF85063A 通过 Wire 的 SDA11/SCL10 读时钟（与 V2 触摸的 Wire1 分离），不写入时钟。停振标志、停止计数与无效时间会使画面回退到白天。参考 [NXP 数据手册](https://www.nxp.com/docs/en/data-sheet/PCF85063A.pdf)。
- LCD 维持 240×320 原生地址窗口；320×240 场景在发送时旋转，面板与触摸映射互逆。RAMCTRL 保持官方 `00 E8`，发送低字节再高字节。
- QMI8658C 使用加速度通道，开机第一笔样本为中立姿态。传感器若不可用，仍能正常观看和触摸投食。
- PCM5101A I2S 音频 DAC：`DOUT=GPIO47`、`BCLK=GPIO48`、`LRC=GPIO38`，Core 0 DMA 异步合成轻量水底音效（安静模式/手动静音自动停止发声）。
- 电源与电池电路（已核实官方原理图 `ESP32-S3-Touch-LCD-2.8.pdf` 与本地 V2 例程）：
  - `GPIO6 (Key_BAT)`：外接 `R1=10K` 上拉至 `3V3`，经肖特基二极管 `D2 (B5819WS)` 接按键 `Key1` 到 `GND`，**低电平有效**。
  - `GPIO7 (BAT_Control)`：经 `R9=1K` 驱动 NPN `T2 (S8050)`（基极 `R12=10K` 下拉）拉低 P-MOS `Q1 (AO3401)` 栅极，**高电平保持供电、低电平释放断电**。开机在 `setup()` 最前端立即拉高保持。
  - `GPIO8 (BAT_ADC)`：`ADC1_CH7`，分压网络 `R5=200K ±1%`（上）+ `R11=100K ±1%`（下）+ `C5=100nF`，分压比 `1/3`（`V_BAT = V_ADC × 3.0`），使用 ESP32-S3 出厂 eFuse 校准的 `analogReadMilliVolts()` + 8 次去极值均值与 EMA 滤波。
  - USB 供电路径：`USB_5V` 经 `D3 (B5819WS)` 直接供给 `VCC` 并拉高 `Q2 (AO3401)` 栅极隔离电池放电路径；原理图无独立 VBUS 检测 GPIO，故关机拉低 `BAT_Control` 且松开按键后：纯电池立即硬件断电，USB 供电则仍保持运行并转入低功耗软关机待机（保持 `BAT_Control=LOW`，拔出 USB 即完全断电，再次按 `Key1` 可唤醒）。
