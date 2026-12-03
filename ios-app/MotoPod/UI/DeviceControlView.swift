import SwiftUI

struct DeviceControlView: View {
    @EnvironmentObject var ble: MotoPodBLEManager

    @State private var brightness: Double = 80
    @State private var screenMode: PodScreenMode = .autoHud
    @State private var themeMode: PodThemeMode = .auto
    @State private var rotation: Int = 0
    @State private var chimeEnabled: Bool = true
    @State private var chimeVolume: Double = 65

    var body: some View {
        NavigationStack {
            List {
                // Connection section
                Section("ESP32-S3-LCD-1.85 连接") {
                    HStack {
                        Image(systemName: ble.state.isConnected ? "checkmark.circle.fill" : "dot.radiowaves.left.and.right")
                            .foregroundStyle(ble.state.isConnected ? .green : .orange)
                        VStack(alignment: .leading) {
                            Text(ble.state.label)
                                .font(.headline)
                            if ble.state.isConnected {
                                Text("固件 \(ble.telemetry.fwVersion) · 已发帧 \(ble.packetsSent)")
                                    .font(.caption)
                                    .foregroundStyle(.secondary)
                            }
                        }
                        Spacer()
                        if ble.state.isConnected {
                            Button("断开", role: .destructive) { ble.disconnect() }
                                .buttonStyle(.bordered)
                        } else {
                            Button("扫描") { ble.startScan() }
                                .buttonStyle(.borderedProminent)
                        }
                    }

                    if !ble.state.isConnected && !ble.discoveredPods.isEmpty {
                        ForEach(ble.discoveredPods) { pod in
                            Button {
                                ble.connect(to: pod)
                            } label: {
                                HStack {
                                    Text(pod.name)
                                    Spacer()
                                    Text("\(pod.rssi) dBm")
                                        .font(.caption.monospacedDigit())
                                        .foregroundStyle(.secondary)
                                }
                            }
                        }
                    }

                    if !ble.lastButtonEventText.isEmpty {
                        Label(ble.lastButtonEventText, systemImage: "hand.tap")
                            .font(.caption)
                            .foregroundStyle(.cyan)
                    }
                }

                // Live hardware telemetry from ESP32
                Section("硬件实时遥测") {
                    telemetryRow("锂电池电量", "\(ble.telemetry.batteryPct)% (\(String(format: "%.2fV", Double(ble.telemetry.batteryMv) / 1000.0)))")
                    telemetryRow("供电状态", ble.telemetry.usbPowered ? "USB 5V 供电" : "机内 3.7V 电池")
                    telemetryRow("QMI8658 实时倾角", String(format: "%.1f°（最大 左 %.1f° / 右 %.1f°）",
                                                         ble.telemetry.leanAngleDeg,
                                                         ble.telemetry.maxLeftLeanDeg,
                                                         ble.telemetry.maxRightLeanDeg))
                    telemetryRow("PCF85063 硬件时钟", ble.telemetry.rtcReady ? "正常" : "未就绪")
                }

                // Display controls
                Section("圆屏显示控制") {
                    VStack(alignment: .leading) {
                        HStack {
                            Text("背光亮度")
                            Spacer()
                            Text("\(Int(brightness))%")
                                .foregroundStyle(.secondary)
                        }
                        Slider(value: $brightness, in: 5...100, step: 5) { editing in
                            if !editing {
                                ble.sendControl(.setBrightness(UInt8(brightness)))
                            }
                        }
                    }

                    Picker("显示页面", selection: $screenMode) {
                        ForEach(PodScreenMode.allCases) { m in
                            Text(m.title).tag(m)
                        }
                    }
                    .onChange(of: screenMode) { m in
                        ble.sendControl(.setScreenMode(m))
                    }

                    Picker("界面主题", selection: $themeMode) {
                        ForEach(PodThemeMode.allCases) { t in
                            Text(t.title).tag(t)
                        }
                    }
                    .onChange(of: themeMode) { t in
                        ble.sendControl(.setTheme(t))
                    }

                    Picker("磁吸安装旋转角度", selection: $rotation) {
                        Text("0°（USB朝下）").tag(0)
                        Text("90°").tag(1)
                        Text("180°").tag(2)
                        Text("270°").tag(3)
                    }
                    .onChange(of: rotation) { r in
                        ble.sendControl(.setRotation(UInt8(r)))
                    }
                }

                // Audio & IMU calibration
                Section("声音提示与传感器") {
                    Toggle("转向 / 电子眼蜂鸣提示 (PCM5101)", isOn: $chimeEnabled)
                        .onChange(of: chimeEnabled) { en in
                            ble.sendControl(.setAudio(enabled: en, volume: UInt8(chimeVolume), testTone: 0))
                        }

                    VStack(alignment: .leading) {
                        HStack {
                            Text("提示音量")
                            Spacer()
                            Text("\(Int(chimeVolume))%").foregroundStyle(.secondary)
                        }
                        Slider(value: $chimeVolume, in: 10...100, step: 5) { editing in
                            if !editing {
                                ble.sendControl(.setAudio(enabled: chimeEnabled, volume: UInt8(chimeVolume), testTone: 0))
                            }
                        }
                    }

                    HStack {
                        Button("测试转向音") {
                            ble.sendControl(.setAudio(enabled: true, volume: UInt8(chimeVolume), testTone: 1))
                        }
                        .buttonStyle(.bordered)

                        Button("测试测速警报") {
                            ble.sendControl(.setAudio(enabled: true, volume: UInt8(chimeVolume), testTone: 2))
                        }
                        .buttonStyle(.bordered)
                    }

                    Button {
                        ble.sendControl(.calibrateImu)
                    } label: {
                        Label("车辆直立倾角归零校准", systemImage: "gyroscope")
                    }

                    Button {
                        ble.sendControl(.syncTime(Date()))
                    } label: {
                        Label("同步手机时间到硬件 RTC", systemImage: "clock.arrow.circlepath")
                    }
                }
            }
            .navigationTitle("ESP32 设备控制")
            .navigationBarTitleDisplayMode(.inline)
        }
    }

    private func telemetryRow(_ label: String, _ value: String) -> some View {
        HStack {
            Text(label)
            Spacer()
            Text(value)
                .foregroundStyle(.secondary)
                .font(.subheadline.monospacedDigit())
        }
    }
}
