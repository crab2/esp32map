import SwiftUI
import MapKit

struct NavigationHomeView: View {
    @EnvironmentObject var ble: MotoPodBLEManager
    @EnvironmentObject var coordinator: NavigationCoordinator

    @State private var mapRegion = MKCoordinateRegion(
        center: CLLocationCoordinate2D(latitude: 30.258, longitude: 120.143),
        span: MKCoordinateSpan(latitudeDelta: 0.035, longitudeDelta: 0.035)
    )

    var body: some View {
        NavigationStack {
            ScrollView {
                VStack(spacing: 16) {
                    connectionHeaderCard
                    searchCard
                    if !coordinator.searchResults.isEmpty {
                        searchResultsList
                    }
                    if let dest = coordinator.selectedDestination {
                        selectedDestinationCard(dest)
                    }
                    quickActionsCard
                    liveSummaryCard
                }
                .padding(.horizontal, 16)
                .padding(.vertical, 12)
            }
            .background(Color(red: 0.02, green: 0.03, blue: 0.06).ignoresSafeArea())
            .navigationTitle("MotoPod 导航")
            .navigationBarTitleDisplayMode(.inline)
        }
    }

    private var connectionHeaderCard: some View {
        HStack(spacing: 12) {
            Circle()
                .fill(ble.state.isConnected ? Color.green : Color.orange)
                .frame(width: 10, height: 10)
            VStack(alignment: .leading, spacing: 2) {
                Text(ble.state.label)
                    .font(.subheadline.weight(.semibold))
                Text(coordinator.statusBanner)
                    .font(.caption)
                    .foregroundStyle(coordinator.statusIsError ? .red : .secondary)
                    .lineLimit(2)
            }
            Spacer()
            if ble.state.isConnected {
                Label("\(ble.telemetry.batteryPct)%", systemImage: "battery.75")
                    .font(.caption.monospacedDigit())
                    .padding(.horizontal, 8)
                    .padding(.vertical, 4)
                    .background(Color.white.opacity(0.08), in: Capsule())
            } else {
                Button("重连") {
                    ble.startScan()
                }
                .font(.caption.weight(.semibold))
                .buttonStyle(.borderedProminent)
                .controlSize(.small)
            }
        }
        .padding(14)
        .background(Color.white.opacity(0.06), in: RoundedRectangle(cornerRadius: 16))
    }

    private var searchCard: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                Picker("引擎", selection: $coordinator.provider) {
                    ForEach(NavigationProvider.allCases) { p in
                        Text(p.rawValue).tag(p)
                    }
                }
                .pickerStyle(.segmented)
            }

            HStack(spacing: 8) {
                Image(systemName: "magnifyingglass")
                    .foregroundStyle(.secondary)
                TextField("搜索目的地（如：西湖、加油站、观景台）", text: $coordinator.searchQuery)
                    .submitLabel(.search)
                    .onSubmit { coordinator.performSearch() }
                if !coordinator.searchQuery.isEmpty {
                    Button {
                        coordinator.searchQuery = ""
                        coordinator.searchResults = []
                    } label: {
                        Image(systemName: "xmark.circle.fill")
                            .foregroundStyle(.secondary)
                    }
                }
                Button("搜索") {
                    coordinator.performSearch()
                }
                .buttonStyle(.borderedProminent)
                .controlSize(.small)
            }
            .padding(10)
            .background(Color.white.opacity(0.08), in: RoundedRectangle(cornerRadius: 12))

            ScrollView(.horizontal, showsIndicators: false) {
                HStack(spacing: 8) {
                    ForEach(RoutePreference.allCases) { pref in
                        Button {
                            coordinator.routePreference = pref
                        } label: {
                            Text(pref.title)
                                .font(.caption.weight(.medium))
                                .padding(.horizontal, 10)
                                .padding(.vertical, 6)
                                .background(
                                    coordinator.routePreference == pref
                                        ? Color.cyan.opacity(0.25)
                                        : Color.white.opacity(0.06),
                                    in: Capsule()
                                )
                                .overlay(
                                    Capsule().stroke(
                                        coordinator.routePreference == pref ? Color.cyan : Color.clear,
                                        lineWidth: 1
                                    )
                                )
                        }
                        .foregroundStyle(.primary)
                    }
                }
            }

            if coordinator.provider == .amap && !coordinator.isAMapConfigured {
                HStack(spacing: 8) {
                    Image(systemName: "key.fill").foregroundStyle(.yellow)
                    Text("尚未配置高德 Key：请前往「设置」填入，或切至 Apple MapKit / 一键模拟骑行。")
                        .font(.caption)
                        .foregroundStyle(.yellow.opacity(0.9))
                }
            }
        }
        .padding(14)
        .background(Color.white.opacity(0.06), in: RoundedRectangle(cornerRadius: 16))
    }

    private var searchResultsList: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text("搜索结果")
                .font(.caption.weight(.semibold))
                .foregroundStyle(.secondary)
            ForEach(coordinator.searchResults.prefix(8)) { item in
                Button {
                    coordinator.selectedDestination = item
                    mapRegion.center = item.coordinate
                    coordinator.searchResults = []
                } label: {
                    HStack {
                        Image(systemName: "mappin.and.ellipse")
                            .foregroundStyle(.cyan)
                        VStack(alignment: .leading, spacing: 2) {
                            Text(item.name)
                                .font(.subheadline.weight(.medium))
                                .foregroundStyle(.primary)
                            if !item.subtitle.isEmpty {
                                Text(item.subtitle)
                                    .font(.caption)
                                    .foregroundStyle(.secondary)
                                    .lineLimit(1)
                            }
                        }
                        Spacer()
                        Image(systemName: "chevron.right")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                    .padding(10)
                    .background(Color.white.opacity(0.05), in: RoundedRectangle(cornerRadius: 12))
                }
            }
        }
        .padding(14)
        .background(Color.white.opacity(0.06), in: RoundedRectangle(cornerRadius: 16))
    }

    private func selectedDestinationCard(_ dest: SearchDestination) -> some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                VStack(alignment: .leading, spacing: 3) {
                    Text(dest.name)
                        .font(.headline)
                    if !dest.subtitle.isEmpty {
                        Text(dest.subtitle)
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                }
                Spacer()
                Button("清除") {
                    coordinator.selectedDestination = nil
                }
                .font(.caption)
                .foregroundStyle(.secondary)
            }

            Map(coordinateRegion: $mapRegion, annotationItems: [dest]) { pin in
                MapMarker(coordinate: pin.coordinate, tint: .cyan)
            }
            .frame(height: 140)
            .clipShape(RoundedRectangle(cornerRadius: 12))
            .allowsHitTesting(false)

            HStack(spacing: 10) {
                if coordinator.provider == .amap && coordinator.isAMapConfigured {
                    Button {
                        coordinator.startCompositeAMapNavigation(to: dest, presenter: nil)
                    } label: {
                        Label("高德全屏导航", systemImage: "map.fill")
                            .frame(maxWidth: .infinity)
                    }
                    .buttonStyle(.borderedProminent)

                    Button {
                        coordinator.startNavigation(to: dest, emulator: true)
                    } label: {
                        Label("模拟推屏", systemImage: "play.circle")
                    }
                    .buttonStyle(.bordered)
                } else {
                    Button {
                        coordinator.startNavigation(to: dest, emulator: false)
                    } label: {
                        Label("开始实时导航", systemImage: "location.north.fill")
                            .frame(maxWidth: .infinity)
                    }
                    .buttonStyle(.borderedProminent)
                }
            }
        }
        .padding(14)
        .background(Color.cyan.opacity(0.10), in: RoundedRectangle(cornerRadius: 16))
        .overlay(RoundedRectangle(cornerRadius: 16).stroke(Color.cyan.opacity(0.35), lineWidth: 1))
    }

    private var quickActionsCard: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("快速联调与演示")
                .font(.caption.weight(.semibold))
                .foregroundStyle(.secondary)

            HStack(spacing: 10) {
                Button {
                    coordinator.toggleDemoSimulation()
                } label: {
                    Label(
                        coordinator.isSimulatingDemo ? "停止模拟骑行" : "内置模拟骑行",
                        systemImage: coordinator.isSimulatingDemo ? "stop.circle.fill" : "bicycle.circle.fill"
                    )
                    .frame(maxWidth: .infinity)
                }
                .buttonStyle(.borderedProminent)
                .tint(coordinator.isSimulatingDemo ? .red : .cyan)

                if coordinator.liveNav.status != .idle {
                    Button {
                        coordinator.stopAllNavigation()
                    } label: {
                        Label("结束导航", systemImage: "xmark.circle")
                    }
                    .buttonStyle(.bordered)
                    .tint(.orange)
                }
            }
        }
        .padding(14)
        .background(Color.white.opacity(0.06), in: RoundedRectangle(cornerRadius: 16))
    }

    private var liveSummaryCard: some View {
        VStack(alignment: .leading, spacing: 10) {
            HStack {
                Text("当前推送至 ESP32-S3-LCD-1.85")
                    .font(.caption.weight(.semibold))
                    .foregroundStyle(.secondary)
                Spacer()
                Text(coordinator.liveNav.status.displayName)
                    .font(.caption.weight(.semibold))
                    .foregroundStyle(.cyan)
            }

            HStack(spacing: 16) {
                Image(systemName: coordinator.liveNav.maneuver.sfSymbol)
                    .font(.system(size: 34, weight: .bold))
                    .foregroundStyle(.cyan)
                    .frame(width: 52, height: 52)
                    .background(Color.cyan.opacity(0.12), in: Circle())

                VStack(alignment: .leading, spacing: 4) {
                    Text(coordinator.liveNav.nextRoadName.isEmpty ? "待机中" : coordinator.liveNav.nextRoadName)
                        .font(.headline)
                        .lineLimit(1)
                    HStack(spacing: 12) {
                        Text("下一路口 \(coordinator.liveNav.stepRemainDistM)m")
                        Text("剩余 \(String(format: "%.1f", Double(coordinator.liveNav.routeRemainDistM) / 1000.0))km")
                    }
                    .font(.caption.monospacedDigit())
                    .foregroundStyle(.secondary)
                }
                Spacer()
                VStack(alignment: .trailing) {
                    Text("\(Int(coordinator.liveNav.speedKmh.rounded()))")
                        .font(.title2.bold().monospacedDigit())
                    Text("km/h")
                        .font(.caption2)
                        .foregroundStyle(.secondary)
                }
            }
        }
        .padding(14)
        .background(Color.white.opacity(0.06), in: RoundedRectangle(cornerRadius: 16))
    }
}
