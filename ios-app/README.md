# MotoPod iOS 伴侣应用

配合 **Waveshare ESP32-S3-LCD-1.85** 使用的 SwiftUI iOS 伴侣应用（支持 iOS 16+）。

## 依赖架构
- **XcodeGen** (`project.yml`)：跨平台声明式生成 Xcode 工程，零 `.pbxproj` 合并冲突。
- **CocoaPods** (`Podfile`)：
  - `AMapNavi-NO-IDFA` (`11.3.300`)：高德导航 SDK（内置 3D 地图与 Foundation，无 IDFA，适配 Xcode 16）
  - `AMapSearch-NO-IDFA` (`9.8.1`)：高德 POI 与关键字搜索 SDK
- **Apple 原生框架**：`SwiftUI`、`CoreBluetooth`（支持后台状态恢复与锁屏同步）、`MapKit` / `CoreLocation`（无高德 Key 时的兜底导航）。

## 本地 macOS 编译步骤

```bash
cd ios-app
brew install xcodegen cocoapods
xcodegen generate
pod install
open MotoPod.xcworkspace
```

## GitHub Actions 云端打包
无需 Mac，只需推送代码或发布 Release，`.github/workflows/ios-build.yml` 会在 GitHub `macos-15` Runner 上自动生成 `MotoPod-unsigned.ipa`。详见仓库根目录 [README.md](../README.md)。
