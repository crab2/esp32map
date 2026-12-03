import Foundation
import CoreLocation
import Combine
import UIKit

enum NavigationProvider: String, CaseIterable, Identifiable {
    case amap   = "高德导航 SDK"
    case mapKit = "Apple MapKit"
    var id: String { rawValue }
}

enum RoutePreference: Int, CaseIterable, Identifiable {
    case motoAvoidHighway = 0
    case motoDefault      = 1
    case carAvoidHighway  = 2
    case carDefault       = 3

    var id: Int { rawValue }
    var title: String {
        switch self {
        case .motoAvoidHighway: return "摩托 · 避高速"
        case .motoDefault:      return "摩托 · 默认"
        case .carAvoidHighway:  return "驾车 · 避高速"
        case .carDefault:       return "驾车 · 最快"
        }
    }

    var amapProfile: MPAMapRouteProfile {
        MPAMapRouteProfile(rawValue: rawValue) ?? .motorcycleAvoidHighway
    }
}

struct SearchDestination: Identifiable, Equatable {
    enum Source { case amap, appleMapKit }
    let id: String
    let poiId: String?
    let name: String
    let subtitle: String
    let coordinate: CLLocationCoordinate2D
    let source: Source

    static func == (lhs: SearchDestination, rhs: SearchDestination) -> Bool {
        lhs.id == rhs.id && lhs.name == rhs.name
    }
}

final class NavigationCoordinator: NSObject, ObservableObject {
    @Published var provider: NavigationProvider = .amap
    @Published var routePreference: RoutePreference = .motoAvoidHighway
    @Published var amapAPIKey: String = ""
    @Published var privacyAccepted: Bool = true
    @Published var licensePlate: String = ""
    @Published var motorcycleCC: Int = 250

    @Published var searchQuery: String = ""
    @Published var searchResults: [SearchDestination] = []
    @Published var selectedDestination: SearchDestination?
    @Published var statusBanner: String = "就绪 · 可选择目的地或一键启动模拟骑行"
    @Published var statusIsError: Bool = false

    @Published var liveNav: NavStatePacket = NavStatePacket()
    @Published var livePolyline: RoutePolylinePacket = RoutePolylinePacket()
    @Published var isSimulatingDemo: Bool = false

    let ble: MotoPodBLEManager
    private let amapBridge = MPAMapBridge()
    private let mapKitEngine = MapKitNavigationEngine()
    private let demoSimulator = DemoRouteSimulator()
    private var amapRouteCoords: [CLLocationCoordinate2D] = []
    private var polySeq: UInt8 = 0

    private let kKeyStorage   = "motopod.amapAPIKey"
    private let kPlateStorage = "motopod.licensePlate"
    private let kCCStorage    = "motopod.motorcycleCC"

    init(ble: MotoPodBLEManager) {
        self.ble = ble
        super.init()

        // Priority: UserDefaults runtime key > Info.plist CI-injected key
        let savedKey = UserDefaults.standard.string(forKey: kKeyStorage) ?? ""
        let plistKey = (Bundle.main.object(forInfoDictionaryKey: "AMAP_API_KEY") as? String) ?? ""
        self.amapAPIKey = savedKey.isEmpty ? plistKey : savedKey
        self.licensePlate = UserDefaults.standard.string(forKey: kPlateStorage) ?? ""
        let savedCC = UserDefaults.standard.integer(forKey: kCCStorage)
        self.motorcycleCC = savedCC > 0 ? savedCC : 250

        amapBridge.delegate = self
        if !amapAPIKey.isEmpty {
            amapBridge.configure(withAPIKey: amapAPIKey)
            provider = .amap
        } else {
            provider = .mapKit
        }

        mapKitEngine.onSearchResults = { [weak self] results in
            self?.searchResults = results
        }
        mapKitEngine.onStatus = { [weak self] msg, isErr in
            self?.statusBanner = msg
            self?.statusIsError = isErr
        }
        mapKitEngine.onUpdate = { [weak self] nav, poly in
            guard let self else { return }
            self.liveNav = nav
            self.livePolyline = poly
            self.ble.sendNavState(nav)
            self.ble.sendRoutePolyline(poly)
        }
        mapKitEngine.onStop = { [weak self] in
            self?.resetToIdle()
        }
        mapKitEngine.requestLocationPermission()
    }

    var isAMapConfigured: Bool {
        amapBridge.isConfigured && !amapAPIKey.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
    }

    var bundleIdentifier: String {
        Bundle.main.bundleIdentifier ?? "com.motopod.companion"
    }

    func saveSettings(apiKey: String, plate: String, cc: Int) {
        let trimmed = apiKey.trimmingCharacters(in: .whitespacesAndNewlines)
        amapAPIKey = trimmed
        licensePlate = plate.trimmingCharacters(in: .whitespacesAndNewlines)
        motorcycleCC = max(50, min(2500, cc))

        UserDefaults.standard.set(trimmed, forKey: kKeyStorage)
        UserDefaults.standard.set(licensePlate, forKey: kPlateStorage)
        UserDefaults.standard.set(motorcycleCC, forKey: kCCStorage)

        if !trimmed.isEmpty {
            amapBridge.configure(withAPIKey: trimmed)
            provider = .amap
            statusBanner = "高德 SDK 已激活（Bundle ID: \(bundleIdentifier)）"
            statusIsError = false
        } else {
            provider = .mapKit
            statusBanner = "已清空高德 Key，当前使用 Apple MapKit 兜底导航"
            statusIsError = false
        }
    }

    func performSearch() {
        let q = searchQuery.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !q.isEmpty else {
            searchResults = []
            return
        }
        if provider == .amap && isAMapConfigured {
            amapBridge.searchKeyword(q, city: nil)
        } else {
            mapKitEngine.search(keyword: q)
        }
    }

    func startCompositeAMapNavigation(to dest: SearchDestination, presenter: UIViewController?) {
        stopAllNavigation()
        selectedDestination = dest
        guard isAMapConfigured else {
            statusBanner = "未配置高德 API Key，请先在「设置」填写，或切换至 Apple MapKit"
            statusIsError = true
            return
        }
        guard let vc = presenter ?? Self.topViewController() else {
            statusBanner = "无法获取当前界面控制器"
            statusIsError = true
            return
        }
        amapBridge.presentCompositeNavigation(
            toLatitude: dest.coordinate.latitude,
            longitude: dest.coordinate.longitude,
            name: dest.name,
            poiId: dest.poiId,
            profile: routePreference.amapProfile,
            licensePlate: licensePlate.isEmpty ? nil : licensePlate,
            motorcycleCC: motorcycleCC,
            fromPresenter: vc
        )
    }

    func startNavigation(to dest: SearchDestination, emulator: Bool = false) {
        stopAllNavigation()
        selectedDestination = dest
        if provider == .amap && isAMapConfigured {
            amapBridge.startDirectNavigation(
                toLatitude: dest.coordinate.latitude,
                longitude: dest.coordinate.longitude,
                poiId: dest.poiId,
                profile: routePreference.amapProfile,
                licensePlate: licensePlate.isEmpty ? nil : licensePlate,
                motorcycleCC: motorcycleCC,
                emulator: emulator
            )
        } else {
            let avoidHw = (routePreference == .motoAvoidHighway || routePreference == .carAvoidHighway)
            mapKitEngine.startNavigation(to: dest, avoidHighways: avoidHw)
        }
    }

    func toggleDemoSimulation() {
        if isSimulatingDemo {
            stopAllNavigation()
            return
        }
        stopAllNavigation()
        isSimulatingDemo = true
        statusBanner = "内置西湖模拟骑行运行中（无需 API Key）"
        statusIsError = false
        demoSimulator.start { [weak self] nav, poly in
            guard let self else { return }
            self.liveNav = nav
            self.livePolyline = poly
            self.ble.sendNavState(nav)
            self.ble.sendRoutePolyline(poly)
        }
    }

    func sendTestManeuver(_ icon: ManeuverIcon, road: String, distM: UInt32) {
        var pkt = NavStatePacket()
        pkt.status = .simulating
        pkt.maneuver = icon
        pkt.stepRemainDistM = distM
        pkt.routeRemainDistM = 4800
        pkt.routeRemainTimeS = 540
        pkt.speedKmh = 54
        pkt.speedLimitKmh = 60
        pkt.progressPct = 36
        pkt.nextRoadName = road
        pkt.flags = [.nightMode, .chimeTrigger]
        liveNav = pkt
        ble.sendNavState(pkt, force: true)
    }

    func stopAllNavigation() {
        demoSimulator.stop()
        isSimulatingDemo = false
        amapBridge.stopNavigation()
        mapKitEngine.stopNavigation()
        resetToIdle()
    }

    private func resetToIdle() {
        var idle = NavStatePacket()
        idle.status = .idle
        liveNav = idle
        livePolyline = RoutePolylinePacket()
        ble.sendNavState(idle, force: true)
    }

    private static func topViewController() -> UIViewController? {
        let scenes = UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }
        let root = scenes.first(where: { $0.activationState == .foregroundActive })?.windows.first(where: { $0.isKeyWindow })?.rootViewController
            ?? scenes.first?.windows.first?.rootViewController
        var top = root
        while let presented = top?.presentedViewController {
            top = presented
        }
        return top
    }
}

// MARK: - MPAMapBridgeDelegate

extension NavigationCoordinator: MPAMapBridgeDelegate {
    func amapBridgeDidUpdate(_ snapshot: MPAMapNaviSnapshot, triggerChime: Bool) {
        var pkt = NavStatePacket()
        if snapshot.arrived {
            pkt.status = .arrived
        } else if snapshot.rerouting {
            pkt.status = .rerouting
        } else if snapshot.gpsWeak {
            pkt.status = .gpsWeak
        } else if snapshot.naviMode == 1 {
            pkt.status = .navigating
        } else if snapshot.naviMode == 2 {
            pkt.status = .simulating
        } else {
            pkt.status = .idle
        }

        pkt.maneuver = Self.mapAMapIcon(snapshot.iconType)
        pkt.nextManeuver = Self.mapAMapIcon(snapshot.nextIconType)
        pkt.stepRemainDistM = UInt32(max(0, snapshot.stepRemainDistM))
        pkt.routeRemainDistM = UInt32(max(0, snapshot.routeRemainDistM))
        pkt.routeRemainTimeS = UInt32(max(0, snapshot.routeRemainTimeS))
        pkt.speedKmh = snapshot.speedKmh
        pkt.speedLimitKmh = UInt8(clamping: max(0, snapshot.speedLimitKmh))
        pkt.cameraType = Self.mapAMapCamera(snapshot.cameraType)
        pkt.cameraDistM = UInt16(clamping: max(0, snapshot.cameraDistM))
        if snapshot.totalRouteDistM > 0 {
            let done = max(0, snapshot.totalRouteDistM - snapshot.routeRemainDistM)
            pkt.progressPct = UInt8(clamping: Int(Double(done) / Double(snapshot.totalRouteDistM) * 100.0))
        }
        pkt.headingDeg = UInt16(clamping: Int(snapshot.headingDeg.rounded())) % 360
        pkt.nextRoadName = snapshot.nextRoadName
        pkt.currRoadName = snapshot.currentRoadName
        pkt.lanes = Self.packLanes(back: snapshot.laneBackInfo, select: snapshot.laneSelectInfo)

        var flags: NavStateFlags = [.amapSource]
        if snapshot.isNightMode { flags.insert(.nightMode) }
        if triggerChime { flags.insert(.chimeTrigger) }
        if pkt.speedLimitKmh > 0 && pkt.speedKmh > Double(pkt.speedLimitKmh) + 3 {
            flags.insert(.overSpeed)
        }
        pkt.flags = flags

        liveNav = pkt
        ble.sendNavState(pkt, force: triggerChime)

        if snapshot.hasLocation && !amapRouteCoords.isEmpty {
            polySeq &+= 1
            let poly = PolylineProjector.project(
                route: amapRouteCoords,
                rider: CLLocationCoordinate2D(latitude: snapshot.latitude, longitude: snapshot.longitude),
                headingDeg: snapshot.headingDeg,
                speedKmh: snapshot.speedKmh,
                turnCoordinate: nil,
                seq: polySeq
            )
            livePolyline = poly
            ble.sendRoutePolyline(poly)
        }
    }

    func amapBridgeDidUpdateRouteCoordinates(_ coordinates: [CLLocation]) {
        amapRouteCoords = coordinates.map { $0.coordinate }
    }

    func amapBridgeDidUpdateSearchResults(_ results: [MPPlaceItem]) {
        searchResults = results.map { item in
            SearchDestination(
                id: item.uid.isEmpty ? UUID().uuidString : item.uid,
                poiId: item.uid.isEmpty ? nil : item.uid,
                name: item.name,
                subtitle: item.subtitle,
                coordinate: CLLocationCoordinate2D(latitude: item.latitude, longitude: item.longitude),
                source: .amap
            )
        }
    }

    func amapBridgeDidReceiveStatusMessage(_ message: String, isError: Bool) {
        statusBanner = message
        statusIsError = isError
    }

    func amapBridgeDidStopNavigation() {
        resetToIdle()
    }

    private static func mapAMapIcon(_ raw: Int) -> ManeuverIcon {
        switch raw {
        case 2: return .turnLeft
        case 3: return .turnRight
        case 4: return .slightLeft
        case 5: return .slightRight
        case 6: return .sharpLeft
        case 7: return .sharpRight
        case 8: return .uTurnLeft
        case 9, 20: return .straight
        case 10: return .waypoint
        case 11, 17, 21...28: return .roundaboutEnter
        case 12, 18: return .roundaboutExit
        case 13: return .serviceArea
        case 14: return .tollGate
        case 15: return .destination
        case 16: return .tunnel
        case 19: return .uTurnRight
        case 65: return .mergeLeft
        case 66: return .mergeRight
        default: return .straight
        }
    }

    private static func mapAMapCamera(_ raw: Int) -> PodCameraType {
        switch raw {
        case 0, 10: return .speed
        case 1: return .surveillance
        case 2: return .redLight
        case 4: return .busLane
        case 8, 9: return .intervalSpeed
        default: return .none
        }
    }

    private static func packLanes(back: String, select: String) -> [UInt8] {
        guard !back.isEmpty else { return [] }
        let bArr = back.split(separator: "|").compactMap { Int($0) }
        let sArr = select.split(separator: "|").compactMap { Int($0) }
        var packed: [UInt8] = []
        for i in 0..<min(bArr.count, 8) {
            let bVal = bArr[i]
            let sVal = i < sArr.count ? sArr[i] : 255
            let isRec = (sVal != 255)
            let code: UInt8
            switch bVal {
            case 0: code = 0       // straight
            case 1: code = 1       // left
            case 3: code = 2       // right
            case 2: code = 3       // straight+left
            case 4: code = 4       // straight+right
            case 5, 8: code = 5    // u-turn
            case 6: code = 6       // left+right
            case 7: code = 7       // straight+left+right
            default: code = 0
            }
            packed.append(code | (isRec ? 0x80 : 0x00))
        }
        return packed
    }
}
