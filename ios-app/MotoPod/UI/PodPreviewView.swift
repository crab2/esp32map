import SwiftUI

/// Live 1:1 circular preview mirroring what the Waveshare ESP32-S3-LCD-1.85
/// 360x360 display renders right now, plus quick maneuver test triggers.
struct PodPreviewView: View {
    @EnvironmentObject var ble: MotoPodBLEManager
    @EnvironmentObject var coordinator: NavigationCoordinator
    @State private var previewMode: PodScreenMode = .hud

    var body: some View {
        NavigationStack {
            ScrollView {
                VStack(spacing: 18) {
                    Picker("预览视图", selection: $previewMode) {
                        Text("转向 HUD").tag(PodScreenMode.hud)
                        Text("矢量雷达").tag(PodScreenMode.radarMap)
                        Text("倾角车速").tag(PodScreenMode.telemetry)
                    }
                    .pickerStyle(.segmented)
                    .onChange(of: previewMode) { newMode in
                        ble.sendControl(.setScreenMode(newMode))
                    }

                    // Simulated Ø48mm circular display bezel
                    ZStack {
                        Circle()
                            .fill(Color(red: 0.02, green: 0.03, blue: 0.06))
                            .overlay(
                                Circle().stroke(Color.white.opacity(0.18), lineWidth: 10)
                            )
                            .shadow(color: .cyan.opacity(0.2), radius: 18)

                        // Outer progress ring
                        Circle()
                            .trim(from: 0, to: CGFloat(coordinator.liveNav.progressPct) / 100.0)
                            .stroke(Color.cyan, style: StrokeStyle(lineWidth: 5, lineCap: .round))
                            .rotationEffect(.degrees(-90))
                            .padding(10)

                        switch previewMode {
                        case .hud, .autoHud, .clock:
                            hudPreviewContent
                        case .radarMap:
                            radarPreviewContent
                        case .telemetry:
                            telemetryPreviewContent
                        }
                    }
                    .frame(width: 296, height: 296)
                    .clipShape(Circle())

                    // Instant maneuver push buttons for hardware testing
                    VStack(alignment: .leading, spacing: 10) {
                        Text("点击推送测试画面到圆屏")
                            .font(.caption.weight(.semibold))
                            .foregroundStyle(.secondary)

                        LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible()), GridItem(.flexible())], spacing: 10) {
                            testBtn("左转 120m", icon: .turnLeft, road: "中山北路", dist: 120)
                            testBtn("右转 80m", icon: .turnRight, road: "杨公堤", dist: 80)
                            testBtn("环岛 200m", icon: .roundaboutExit, road: "西湖环岛", dist: 200)
                            testBtn("掉头 90m", icon: .uTurnLeft, road: "北山街", dist: 90)
                            testBtn("隧道 300m", icon: .tunnel, road: "灵溪隧道", dist: 300)
                            testBtn("到达目的地", icon: .destination, road: "观景台", dist: 0)
                        }
                    }
                    .padding(14)
                    .background(Color.white.opacity(0.06), in: RoundedRectangle(cornerRadius: 16))
                }
                .padding(16)
            }
            .background(Color(red: 0.02, green: 0.03, blue: 0.06).ignoresSafeArea())
            .navigationTitle("1.85\" 圆屏镜像")
            .navigationBarTitleDisplayMode(.inline)
        }
    }

    private func testBtn(_ title: String, icon: ManeuverIcon, road: String, dist: UInt32) -> some View {
        Button {
            coordinator.sendTestManeuver(icon, road: road, distM: dist)
        } label: {
            VStack(spacing: 4) {
                Image(systemName: icon.sfSymbol)
                    .font(.title3)
                Text(title)
                    .font(.caption2)
            }
            .frame(maxWidth: .infinity)
            .padding(.vertical, 10)
            .background(Color.white.opacity(0.08), in: RoundedRectangle(cornerRadius: 12))
        }
        .foregroundStyle(.primary)
    }

    private var hudPreviewContent: some View {
        VStack(spacing: 6) {
            HStack(spacing: 6) {
                Circle().fill(ble.state.isConnected ? Color.cyan : Color.gray).frame(width: 7, height: 7)
                Text(Date.now, style: .time)
                    .font(.caption.monospacedDigit())
                    .foregroundStyle(.secondary)
                Text("\(ble.telemetry.batteryPct)%")
                    .font(.caption2.monospacedDigit())
                    .foregroundStyle(.secondary)
            }
            .padding(.top, 16)

            Spacer(minLength: 2)

            ZStack {
                Image(systemName: coordinator.liveNav.maneuver.sfSymbol)
                    .font(.system(size: 56, weight: .bold))
                    .foregroundStyle(coordinator.liveNav.stepRemainDistM > 0 && coordinator.liveNav.stepRemainDistM <= 120 ? .orange : .cyan)

                if coordinator.liveNav.speedLimitKmh > 0 {
                    Text("\(coordinator.liveNav.speedLimitKmh)")
                        .font(.caption.bold().monospacedDigit())
                        .foregroundStyle(.black)
                        .frame(width: 34, height: 34)
                        .background(Color.white, in: Circle())
                        .overlay(Circle().stroke(Color.red, lineWidth: 3.5))
                        .offset(x: 78, y: 0)
                }
            }

            Text(formatDist(coordinator.liveNav.stepRemainDistM))
                .font(.system(size: 32, weight: .bold, design: .rounded).monospacedDigit())

            Text(coordinator.liveNav.nextRoadName.isEmpty ? "等待开始导航" : coordinator.liveNav.nextRoadName)
                .font(.headline)
                .lineLimit(1)
                .padding(.horizontal, 28)

            Spacer(minLength: 2)

            Text("\(Int(coordinator.liveNav.speedKmh.rounded())) km/h")
                .font(.title3.bold().monospacedDigit())
            Text("\(formatDist(coordinator.liveNav.routeRemainDistM)) · \(max(1, Int(coordinator.liveNav.routeRemainTimeS / 60)))分")
                .font(.caption)
                .foregroundStyle(.secondary)
                .padding(.bottom, 18)
        }
    }

    private var radarPreviewContent: some View {
        VStack(spacing: 4) {
            Text("\(coordinator.liveNav.maneuver.zhTitle) \(formatDist(coordinator.liveNav.stepRemainDistM))")
                .font(.caption.weight(.semibold))
                .padding(.top, 24)

            Canvas { ctx, size in
                let cx = size.width / 2
                let cy = size.height * 0.58
                let r = min(size.width, size.height) / 2 - 4

                ctx.stroke(
                    Path(ellipseIn: CGRect(x: cx - r, y: size.height / 2 - r, width: r * 2, height: r * 2)),
                    with: .color(.cyan.opacity(0.25)), lineWidth: 1.5
                )
                ctx.stroke(
                    Path(ellipseIn: CGRect(x: cx - r / 2, y: cy - r / 2, width: r, height: r)),
                    with: .color(.cyan.opacity(0.15)), lineWidth: 1
                )

                let pts = coordinator.livePolyline.points
                if pts.count >= 2 {
                    let scale = (r - 10) / 120.0
                    var path = Path()
                    for (i, pt) in pts.enumerated() {
                        let p = CGPoint(x: cx + Double(pt.dx) * scale, y: cy - Double(pt.dy) * scale)
                        if i == 0 { path.move(to: p) } else { path.addLine(to: p) }
                    }
                    ctx.stroke(path, with: .color(.cyan), style: StrokeStyle(lineWidth: 5, lineCap: .round, lineJoin: .round))
                }

                var bike = Path()
                bike.move(to: CGPoint(x: cx, y: cy - 11))
                bike.addLine(to: CGPoint(x: cx - 8, y: cy + 8))
                bike.addLine(to: CGPoint(x: cx + 8, y: cy + 8))
                bike.closeSubpath()
                ctx.fill(bike, with: .color(.white))
            }
            .frame(width: 190, height: 190)

            Text("\(Int(coordinator.liveNav.speedKmh.rounded())) km/h · \(coordinator.livePolyline.scaleMeters)m")
                .font(.caption.monospacedDigit())
                .foregroundStyle(.secondary)
                .padding(.bottom, 22)
        }
    }

    private var telemetryPreviewContent: some View {
        VStack(spacing: 6) {
            Text("\(Int(coordinator.liveNav.speedKmh.rounded()))")
                .font(.system(size: 56, weight: .bold, design: .rounded).monospacedDigit())
            Text("km/h")
                .font(.caption)
                .foregroundStyle(.secondary)
            Text(String(format: "%@ %.0f°", ble.telemetry.leanAngleDeg < 0 ? "L" : "R", abs(ble.telemetry.leanAngleDeg)))
                .font(.title.bold().monospacedDigit())
                .foregroundStyle(.cyan)
            Text(String(format: "MAX L %.0f° | R %.0f°", ble.telemetry.maxLeftLeanDeg, ble.telemetry.maxRightLeanDeg))
                .font(.caption.monospacedDigit())
                .foregroundStyle(.secondary)
        }
    }

    private func formatDist(_ m: UInt32) -> String {
        if m >= 1000 {
            return String(format: "%.1f km", Double(m) / 1000.0)
        }
        return "\(m) m"
    }
}
