# MotoPod-185 ESP32-S3-LCD-1.85 固件

针对 **Waveshare ESP32-S3-LCD-1.85（非触控版，SKU 28511，兼容 V1 / V2 / V2.1）** 开发的 PlatformIO 固件。

## 硬件驱动清单
- **ST77916 360×360 圆屏 QSPI 驱动** (`src/bsp/esp_lcd_st77916.c`, `src/bsp/bsp_display.cpp`)：自动读取 `0x04` 寄存器兼容新旧玻璃批次，DMA 双缓冲 + PWM 背光 (`GPIO5`) + 0°/90°/180°/270° 旋转。
- **TCA9554PWR I2C IO 扩展** (`src/bsp/bsp_tca9554.cpp`)：共享 `SDA=11, SCL=10` 总线（修正官方 Arduino 例程中的 `Wire1` 不一致问题），控制 `EXIO2` LCD 复位。
- **电源自锁与按键管理** (`src/bsp/bsp_power.cpp`)：启动立即锁存 `GPIO7=HIGH`，支持 `PWR (GPIO6)` 息屏/2.5s 安全关机、`BOOT (GPIO0)` 短按切屏/双击调亮/长按归零，`GPIO8` 锂电池电压平滑滤波。
- **QMI8658 六轴姿态传感器** (`src/bsp/bsp_imu.cpp`)：50 Hz 互补滤波计算摩托车实时倾角，支持 NVS 掉电保存直立零点与单次骑行最大左右倾角记录。
- **PCF85063ATL 硬件 RTC** (`src/bsp/bsp_rtc.cpp`)：连接 iPhone 后自动同步当前时间。
- **PCM5101A I2S 音频 DAC** (`src/bsp/bsp_audio.cpp`)：板载喇叭合成转向叮咚、电子眼警报、到达与配对提示音。
- **3,885 字中文抗锯齿字库** (`src/ui/font_cjk_20.c`)：基于 SIL OFL 1.1 `Noto Sans CJK SC` 通过 `tools/gen_cjk_font.py` 生成。

## 本地编译与烧录

```bash
cd firmware
pio run -e esp32-s3-lcd-185
pio run -e esp32-s3-lcd-185 -t upload
```

编译完成后会自动在 `.pio/build/esp32-s3-lcd-185/` 生成单文件全量镜像 `motopod185-merged.bin`（直接从 `0x0` 地址烧录即可）。
