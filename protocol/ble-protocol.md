# MotoPod-185 BLE 通信协议规范 (v1.0)

本文档定义 Apple iOS 伴侣应用 (**MotoPod**) 与 **Waveshare ESP32-S3-LCD-1.85** 固件之间的低功耗蓝牙（BLE 5.0 GATT）二进制协议。

设计目标：
- **不占用手机 Wi-Fi**：iPhone 正常保持 5G/4G 蜂窝网络运行高德实时路况与算路，后台锁屏可持续通过 BLE 推送。
- **单包高效传输**：利用 BLE 5.0 MTU ≥ 247 字节特性，核心导航状态与矢量迷你地图均可在单帧内完成更新。
- **大小端约定**：所有多字节整数均为 **Little-Endian（小端序）**；字符串为 **UTF-8**（不含结尾 `\0`）。

---

## 1. 广播与 GATT 服务

- **设备广播名**：`MotoPod-185`
- **主服务 UUID**：`8D740001-9A2B-4E1C-B6D0-185000000001`（包含在主广播包中，支持 iOS 后台恢复连接）

| 特征名称 | UUID | 方向 | 属性 | 典型频率 |
|---|---|---|---|---|
| **NavState** | `8D740002-9A2B-4E1C-B6D0-185000000001` | iPhone → ESP32 | Write / WriteNoResp | 1~2 Hz |
| **RoutePolyline** | `8D740003-9A2B-4E1C-B6D0-185000000001` | iPhone → ESP32 | Write / WriteNoResp | 1 Hz |
| **Control** | `8D740004-9A2B-4E1C-B6D0-185000000001` | iPhone → ESP32 | Write | 按需 |
| **Telemetry** | `8D740005-9A2B-4E1C-B6D0-185000000001` | ESP32 → iPhone | Read / Notify | 2 Hz |
| **ButtonEvent** | `8D740006-9A2B-4E1C-B6D0-185000000001` | ESP32 → iPhone | Notify | 按键触发 |

---

## 2. 特征载荷定义

### 2.1 NavState (`8D740002-...`)

| 偏移 | 类型 | 字段 | 说明 |
|---:|---|---|---|
| 0 | `uint8` | `version` | 协议版本，固定 `0x01` |
| 1 | `uint8` | `navStatus` | `0=Idle` `1=Navigating` `2=Simulating` `3=Rerouting` `4=Arrived` `5=GpsWeak` |
| 2 | `uint8` | `maneuverIcon` | 下一转向动作图标 ID（见第 3 节） |
| 3 | `uint8` | `nextManeuverIcon` | 随后转向动作图标 ID（`0=None`） |
| 4..7 | `uint32` | `stepRemainDistM` | 距下一路口距离（米） |
| 8..11 | `uint32` | `routeRemainDistM` | 距终点剩余总距离（米） |
| 12..15 | `uint32` | `routeRemainTimeS` | 预计剩余时间（秒） |
| 16..17 | `uint16` | `speedKmh10` | 当前车速 × 10（km/h，例如 `625` = `62.5 km/h`） |
| 18 | `uint8` | `speedLimitKmh` | 当前限速（km/h，`0` 表示无限速信息） |
| 19 | `uint8` | `cameraType` | `0=None` `1=测速` `2=闯红灯` `3=公交道` `4=监控` `5=区间测速` |
| 20..21 | `uint16` | `cameraDistM` | 距前方电子眼距离（米，`0` 表示无） |
| 22 | `uint8` | `progressPct` | 行程完成进度 `0..100` |
| 23..24 | `uint16` | `headingDeg` | 真北航向角 `0..359` |
| 25 | `uint8` | `phoneBatteryPct` | 手机电量 `0..100`（`255` 未知） |
| 26 | `uint8` | `flags` | bit0: `nightMode`, bit1: `chimeTrigger`, bit2: `overSpeed`, bit3: `trafficJam`, bit4: `amapSource` |
| 27 | `uint8` | `nextRoadLen` | `nextRoadName` UTF-8 字节长度（0..64） |
| 28.. | `bytes` | `nextRoadName` | 下一进入道路名称（UTF-8） |
| +0 | `uint8` | `currRoadLen` | `currRoadName` UTF-8 字节长度（0..48） |
| +1.. | `bytes` | `currRoadName` | 当前所在道路名称（UTF-8） |
| +0 | `uint8` | `laneCount` | 车道数量（0..8） |
| +1.. | `uint8[]` | `lanes` | 每字节 1 车道：bit7=`recommended`，low 4 bits=`0:直行 1:左转 2:右转 3:直左 4:直右 5:掉头 6:左右 7:直左右` |

### 2.2 RoutePolyline (`8D740003-...`)

车头朝上（Heading-Up）的局部路线切片，骑手位于局部坐标 `(0, 0)`，`+Y` 为车头前方，`+X` 为右侧，坐标归一化到 `[-120, +120]`：

| 偏移 | 类型 | 字段 | 说明 |
|---:|---|---|---|
| 0 | `uint8` | `version` | 固定 `0x01` |
| 1 | `uint8` | `seq` | 递增序号 |
| 2..3 | `uint16` | `scaleMeters` | 雷达视野半径（米，如 `200`/`400`/`800`） |
| 4 | `uint8` | `pointCount` | 折线顶点数 `0..64` |
| 5 | `uint8` | `turnPointIdx` | 下一转向点索引（`255` 表示不在当前视野内） |
| 6.. | `(int8, int8)[]` | `points` | 依次排列的 `(dx, dy)` 归一化局部坐标 |

### 2.3 Control (`8D740004-...`)

首字节为命令码 `cmdId`：

| `cmdId` | 名称 | 载荷 |
|---|---|---|
| `0x01` | 同步 RTC 时间 | `uint16 year, uint8 month, day, weekday(0=Sun), hour, minute, second` |
| `0x02` | 设置背光亮度 | `uint8 percent (5..100)` |
| `0x03` | 切换显示页面 | `uint8 mode (0=自动HUD, 1=转向HUD, 2=矢量雷达, 3=倾角车速, 4=待机时钟)` |
| `0x04` | 设置显示主题 | `uint8 theme (0=跟随导航日夜, 1=暗色座舱, 2=高亮白天)` |
| `0x05` | 音频提示控制 | `uint8 enabled(0/1), uint8 volume(0..100), uint8 testTone(0=无, 1=转向叮咚, 2=电子眼警报, 3=到达提示)` |
| `0x06` | IMU 倾角归零校准 | 无附加载荷（车辆直立静止时校准） |
| `0x07` | 屏幕旋转角度 | `uint8 rot (0=0°, 1=90°, 2=180°, 3=270°)` |

### 2.4 Telemetry (`8D740005-...`)

| 偏移 | 类型 | 字段 | 说明 |
|---:|---|---|---|
| 0 | `uint8` | `version` | 固定 `0x01` |
| 1..2 | `uint16` | `batteryMv` | 电池电压（mV，来自 GPIO8 ADC 分压实测） |
| 3 | `uint8` | `batteryPct` | 电池电量百分比（0..100） |
| 4 | `uint8` | `screenMode` | 当前页面（1..4） |
| 5 | `uint8` | `brightness` | 当前亮度（5..100） |
| 6..7 | `int16` | `leanAngleDeg10` | 实时倾角 × 10（负=左倾，正=右倾） |
| 8..9 | `uint16` | `maxLeftLean10` | 本次骑行最大左倾角 × 10 |
| 10..11 | `uint16` | `maxRightLean10` | 本次骑行最大右倾角 × 10 |
| 12..13 | `int16` | `pitchDeg10` | 俯仰角 × 10 |
| 14 | `uint8` | `flags` | bit0:`chimeOn`, bit1:`usbPower`, bit2:`imuOk`, bit3:`rtcOk` |
| 15 | `uint8` | `fwMajor` | 固件主版本号 |
| 16 | `uint8` | `fwMinor` | 固件次版本号 |

### 2.5 ButtonEvent (`8D740006-...`)

单字节事件码：`1=BOOT短按切屏`、`2=BOOT双击调亮度`、`3=BOOT长按倾角归零`、`4=PWR短按息屏/唤醒`。

---

## 3. 转向动作枚举 (`maneuverIcon`)

| ID | 枚举名 | 中文语义 | 高德 `AMapNaviIconType` 映射 |
|---:|---|---|---|
| 0 | `None` | 无 | `None` / `Default` |
| 1 | `Straight` | 直行 | `Straight`, `SpecialContinue` |
| 2 | `TurnLeft` | 左转 | `Left` |
| 3 | `TurnRight` | 右转 | `Right` |
| 4 | `SlightLeft` | 左前方 | `LeftFront` |
| 5 | `SlightRight` | 右前方 | `RightFront` |
| 6 | `SharpLeft` | 左后方急转 | `LeftBack` |
| 7 | `SharpRight` | 右后方急转 | `RightBack` |
| 8 | `UTurnLeft` | 左掉头 | `LeftAndAround` |
| 9 | `UTurnRight` | 右掉头 | `UTurnRight` |
| 10 | `RoundaboutEnter` | 进入环岛 | `EnterRoundabout`, `EntryLeftRing`, `EntryRing*` |
| 11 | `RoundaboutExit` | 驶出环岛 | `OutRoundabout`, `LeaveLeftRing` |
| 12 | `MergeLeft` | 靠左汇入 | `MergeLeft` |
| 13 | `MergeRight` | 靠右汇入 | `MergeRight` |
| 14 | `Tunnel` | 进入隧道 | `ArrivedTunnel` |
| 15 | `TollGate` | 收费站 | `ArrivedTollGate` |
| 16 | `ServiceArea` | 服务区 | `ArrivedServiceArea` |
| 17 | `Waypoint` | 到达途经点 | `ArrivedWayPoint` |
| 18 | `Destination` | 到达目的地 | `ArrivedDestination` |
