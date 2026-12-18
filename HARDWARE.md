# 硬件
ESP32-S3 V2，16MB Flash、8MB OPI PSRAM；ST7789 LCD，CST3530触摸，QMI8658与PCF85063。官方驱动复制自独立工作副本。详见 ~/esp32/README.md。已接入 RTC 只读模式，以及 QMI8658C 加速度采样。

## 真机记录
- ESP32-S3 MAC `7c:0c:5f:49:1b:48`，USB 串口为 `/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_7C:0C:5F:49:1B:48-if00`。
- 应用启动日志确认 PSRAM 8,388,608 字节，RGB565 缓冲区分配成功，CST3530 探测成功；横屏方向、色序和触摸位置仍待现场验收。
- 出厂备份：`~/esp32/firmware/factory-20261217-7c0c5f491b48.bin`，16,777,216 字节。SHA256 `5c4db09bb978ec4ae08b07a8d613b70973bf913a0653a384222bbbc18394b2b6`，已校验。
- PCF85063A 通过 Wire 的 SDA11/SCL10 读时钟（与 V2 触摸的 Wire1 分离），不写入时钟。停振标志、停止计数与无效时间会使画面回退到白天。参考 [NXP 数据手册](https://www.nxp.com/docs/en/data-sheet/PCF85063A.pdf)。
- LCD 维持 240×320 原生地址窗口；320×240 场景在发送时旋转，面板与触摸映射互逆。RAMCTRL 保持官方 `00 E8`，发送低字节再高字节。
- QMI8658C 使用加速度通道，开机第一笔样本为中立姿态。传感器若不可用，仍能正常观看和触摸投食。
