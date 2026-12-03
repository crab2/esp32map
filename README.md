# MotoPod-185 — ESP32-S3-LCD-1.85 摩托车磁吸圆屏导航仪全家桶

基于 **Waveshare ESP32-S3-LCD-1.85（非触控圆屏，SKU 28511）** 打造的开源摩托车磁吸仪表/导航终端，包含：

- **`ios-app/`**：Apple iOS 伴侣应用（SwiftUI + **高德地图导航 SDK `AMapNavi-NO-IDFA` 11.3.300** + **Apple MapKit 兜底** + **内置零配置桌面模拟骑行** + CoreBluetooth 锁屏后台推送）
- **`firmware/`**：ESP32-S3-LCD-1.85 PlatformIO 固件（ST77916 QSPI 双玻璃版本自适应驱动 + TCA9554 + QMI8658 倾角仪 + PCF85063 硬件时钟 + PCM5101 转向提示音 + NimBLE + LVGL 360×360 圆屏座舱 + 3,885 字 SIL OFL 中文路名字库）
- **`esp32-s3-lcd-185-enclosure/`**：Ø68mm 磁吸可打印 3D 外壳（STEP / STL / 参数化脚本 / 干涉校验）
- **`protocol/`**：iPhone ↔ ESP32 低功耗蓝牙二进制通信协议规范
- **`.github/workflows/`**：GitHub Actions 自动云端打包 **iOS `.ipa`** 与 **ESP32-S3 单文件合并固件 `.bin`**

---

## 系统架构

```mermaid
flowchart LR
  subgraph iPhone ["iPhone · MotoPod App (SwiftUI)"]
    AMap["高德导航 SDK (AMapNavi 9.8.1)\n摩托车 / 驾车避高速 / 全屏组件"]
    MK["Apple MapKit / 内置模拟骑行\n(无 Key 兜底)"]
    Proj["局部车头朝上矢量投影\nPolylineProjector"]
    BLE_C["CoreBluetooth Central\n(支持锁屏后台持续同步)"]
    AMap --> Proj
    MK --> Proj
    AMap --> BLE_C
    MK --> BLE_C
    Proj --> BLE_C
  end

  subgraph ESP32 ["Waveshare ESP32-S3-LCD-1.85"]
    BLE_S["NimBLE GATT Server\n(MotoPod-185)"]
    UI["LVGL 8.3 · 360×360 圆屏\nHUD / 矢量雷达 / 倾角车速 / 时钟"]
    IMU["QMI8658 六轴倾角融合"]
    RTC["PCF85063 硬件时钟"]
    DAC["PCM5101 I2S 提示音"]
    PWR["GPIO7 电源自锁 + BOOT/PWR 按键 + GPIO8 电池 ADC"]
    BLE_S <--> UI
    IMU --> UI
    IMU --> BLE_S
    RTC --> UI
    PWR --> UI
    PWR --> BLE_S
    BLE_S --> DAC
  end

  BLE_C <==>|"BLE 5.0 GATT (不占用手机 Wi-Fi / 蜂窝网络)"| BLE_S
```

---

## 核心特性

### 1. ESP32-S3-LCD-1.85 固件 (`firmware/`)
- **兼容 V1 / V2 / V2.1 硬件与双批次 ST77916 面板**：启动自动读取寄存器 `0x04` 匹配 Waveshare 两种玻璃初始化序列。
- **电源自锁与安全关机**：上电立即拉高 `GPIO7` 维持锂电池供电，短按 `PWR` 息屏/唤醒，长按 `PWR`（2.5s）显示关机画面并释放锁存。
- **手套友好单键操作（BOOT / GPIO0）**：
  - 短按：循环切换 **转向 HUD → 矢量路线雷达 → 倾角车速表 → 待机时钟**
  - 双击：快速切换背光亮度（`35% / 70% / 100%`）
  - 长按 1.2s：摩托车直立倾角归零校准（NVS 掉电保存）
- **原生中文道路名显示**：内嵌基于 SIL OFL 1.1 `Noto Sans CJK SC` 生成的 3,885 字 2bpp 抗锯齿字库（GB2312 一级字库 + 交通路名补充字），长路名自动环形滚动。
- **板载硬件全利用**：QMI8658 实时左右倾角与峰值记录、PCF85063 自动同步手机时间、PCM5101 喇叭合成转向/电子眼/到达双音提示、GPIO8 电池电压平滑滤波。

### 2. Apple iOS 伴侣应用 (`ios-app/`)
- **高德导航 SDK 深度集成**：
  - 使用 `AMapNavi-NO-IDFA` 11.3.300 + `AMapSearch-NO-IDFA` 9.8.1（无 IDFA，完整隐私合规前置调用）。
  - 支持直接唤起**高德官方全屏导航组件**（路线选择、实时路况、语音播报），同时通过 `AMapNaviDriveDataRepresentable` 自动将转向箭头、下一路口距离、中文路名、车道引导、电子眼/限速与车头朝上矢量路线推送至圆屏。
  - 支持**摩托车配置（排量/车牌/避高速）**；若个人高德 Key 未开通商用摩托车算路权限，自动平滑回退为「避高速驾车」算路。
- **开箱即用无需硬编码密钥**：公开仓库不包含任何高德 API Key。用户下载 GitHub Actions 打包的 `.ipa` 后，可在 App 内「设置」页随时粘贴自己的高德 iOS Key，也可直接切换 Apple MapKit 或点击「内置模拟骑行」3 秒联调圆屏。
- **实时 1.85 寸圆屏预览与远程控制**：支持亮度调节、屏幕 0°/90°/180°/270° 旋转（适配磁吸不同朝向）、声音开关、倾角归零与手动测试转向图标。

---

## GitHub Actions 自动打包说明

本仓库内置两条自动化工作流：

### A. iOS 自动打包 (`.github/workflows/ios-build.yml`)
- 每次推送 `ios-app/` 或发布 GitHub Release 时，在 `macos-15` 上自动执行 `xcodegen generate` → `pod install` → `xcodebuild archive`。
- **默认产出未签名 `MotoPod-unsigned.ipa`**（位于 Actions Artifacts 及 Release 附件）：
  - 下载后可使用 **Sideloadly**、**AltStore**、**SideStore** 或 **TrollStore（巨魔）** 直接安装到 iPhone。
- **可选自动签名打包**：若你有 Apple Developer 付费证书，在仓库 `Settings → Secrets and variables → Actions` 添加以下 Secrets，工作流将自动额外产出已签名 `MotoPod-signed.ipa`：
  - `BUILD_CERTIFICATE_BASE64`（`.p12` 证书 Base64）
  - `P12_PASSWORD`（`.p12` 密码）
  - `PROVISIONING_PROFILE_BASE64`（`.mobileprovision` 描述文件 Base64）
  - `AMAP_API_KEY`（可选：编译期预置高德 iOS Key；不配置时可在 App 内手动输入）

### B. ESP32-S3 固件自动编译 (`.github/workflows/firmware-build.yml`)
- 自动编译并合成单文件烧录镜像 **`motopod185-merged.bin`**（含 bootloader + partition table + app，从偏移 `0x0` 一次烧录即可启动）。

---

## 快速开始

### 1. 烧录 ESP32-S3-LCD-1.85 固件

**方式一：直接下载 GitHub Actions / Release 的 `motopod185-merged.bin`**
```bash
esptool.py --chip esp32s3 --baud 921600 write_flash 0x0 motopod185-merged.bin
```

**方式二：本地使用 PlatformIO 编译并烧录**
```bash
cd firmware
pio run -t upload
```

### 2. 安装 iOS App 并配置高德 Key
1. 从 GitHub Actions Artifact 或 Releases 下载 `MotoPod-unsigned.ipa`，使用 Sideloadly / AltStore 安装至 iPhone。
2. 如需启用高德导航：前往 [高德开放平台控制台](https://lbs.amap.com/) 创建应用 → 添加 **iOS 平台 Key** → 填入 App「设置」页显示的 Bundle ID（默认 `com.motopod.companion`，若侧载工具改写了 Bundle ID 请复制实际显示的 Bundle ID）。
3. 打开 MotoPod App，在「设备」页连接 `MotoPod-185`，点击「内置模拟骑行」即可立即在 1.85 寸圆屏上看到实时转向、中文路名与矢量路线雷达！

---

## 硬件引脚速查（ESP32-S3-LCD-1.85）

| 外设 | 引脚 |
|---|---|
| ST77916 QSPI LCD | SCK=`40`, CS=`21`, D0..D3=`46/45/42/41`, TE=`18`, BL=`5`, RST=`TCA9554 EXIO2` |
| 共享 I2C 总线 | SCL=`10`, SDA=`11`（TCA9554 `0x20`, PCF85063 `0x51`, QMI8658 `0x6B`） |
| 电源自锁与按键 | PWR_KEY=`6`, PWR_LATCH=`7`, BOOT=`0`, BAT_ADC=`8` |
| PCM5101 I2S 音频 | DOUT=`47`, BCLK=`48`, LRCK=`38` |
| MicroSD 卡槽 | SCLK=`14`, MISO=`16`, MOSI=`17`, CS=`TCA9554 EXIO3` |

详细 BLE 协议见 [protocol/ble-protocol.md](protocol/ble-protocol.md)，3D 打印磁吸外壳见 [esp32-s3-lcd-185-enclosure/README.md](esp32-s3-lcd-185-enclosure/README.md)。
