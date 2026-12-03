import Foundation
import CoreBluetooth

// MARK: - BLE Service & Characteristic UUIDs (mirrors protocol/ble-protocol.md)

enum MotoPodUUID {
    static let service       = CBUUID(string: "8D740001-9A2B-4E1C-B6D0-185000000001")
    static let navState      = CBUUID(string: "8D740002-9A2B-4E1C-B6D0-185000000001")
    static let routePolyline = CBUUID(string: "8D740003-9A2B-4E1C-B6D0-185000000001")
    static let control       = CBUUID(string: "8D740004-9A2B-4E1C-B6D0-185000000001")
    static let telemetry     = CBUUID(string: "8D740005-9A2B-4E1C-B6D0-185000000001")
    static let buttonEvent   = CBUUID(string: "8D740006-9A2B-4E1C-B6D0-185000000001")
}

// MARK: - Shared Enums

enum NavStatus: UInt8, CaseIterable {
    case idle       = 0
    case navigating = 1
    case simulating = 2
    case rerouting  = 3
    case arrived    = 4
    case gpsWeak    = 5

    var displayName: String {
        switch self {
        case .idle: return "待机"
        case .navigating: return "实时导航"
        case .simulating: return "模拟导航"
        case .rerouting: return "偏航重算"
        case .arrived: return "已到达"
        case .gpsWeak: return "GPS 信号弱"
        }
    }
}

enum ManeuverIcon: UInt8, CaseIterable, Identifiable {
    case none            = 0
    case straight        = 1
    case turnLeft        = 2
    case turnRight       = 3
    case slightLeft      = 4
    case slightRight     = 5
    case sharpLeft       = 6
    case sharpRight      = 7
    case uTurnLeft       = 8
    case uTurnRight      = 9
    case roundaboutEnter = 10
    case roundaboutExit  = 11
    case mergeLeft       = 12
    case mergeRight      = 13
    case tunnel          = 14
    case tollGate        = 15
    case serviceArea     = 16
    case waypoint        = 17
    case destination     = 18

    var id: UInt8 { rawValue }

    var zhTitle: String {
        switch self {
        case .none: return "待机"
        case .straight: return "直行"
        case .turnLeft: return "左转"
        case .turnRight: return "右转"
        case .slightLeft: return "左前方"
        case .slightRight: return "右前方"
        case .sharpLeft: return "左后急转"
        case .sharpRight: return "右后急转"
        case .uTurnLeft: return "左掉头"
        case .uTurnRight: return "右掉头"
        case .roundaboutEnter: return "进入环岛"
        case .roundaboutExit: return "驶出环岛"
        case .mergeLeft: return "靠左汇入"
        case .mergeRight: return "靠右汇入"
        case .tunnel: return "进入隧道"
        case .tollGate: return "收费站"
        case .serviceArea: return "服务区"
        case .waypoint: return "途经点"
        case .destination: return "到达目的地"
        }
    }

    var sfSymbol: String {
        switch self {
        case .none, .straight: return "arrow.up"
        case .turnLeft: return "arrow.turn.up.left"
        case .turnRight: return "arrow.turn.up.right"
        case .slightLeft: return "arrow.up.left"
        case .slightRight: return "arrow.up.right"
        case .sharpLeft: return "arrow.down.left"
        case .sharpRight: return "arrow.down.right"
        case .uTurnLeft: return "arrow.uturn.left"
        case .uTurnRight: return "arrow.uturn.right"
        case .roundaboutEnter, .roundaboutExit: return "arrow.triangle.2.circlepath"
        case .mergeLeft: return "arrow.merge"
        case .mergeRight: return "arrow.merge"
        case .tunnel: return "road.lanes"
        case .tollGate: return "creditcard"
        case .serviceArea: return "fuelpump"
        case .waypoint: return "mappin.circle"
        case .destination: return "flag.checkered"
        }
    }
}

enum PodScreenMode: UInt8, CaseIterable, Identifiable {
    case autoHud   = 0
    case hud       = 1
    case radarMap  = 2
    case telemetry = 3
    case clock     = 4

    var id: UInt8 { rawValue }

    var title: String {
        switch self {
        case .autoHud: return "自动 HUD"
        case .hud: return "转向导航"
        case .radarMap: return "矢量雷达"
        case .telemetry: return "倾角车速"
        case .clock: return "待机时钟"
        }
    }
}

enum PodThemeMode: UInt8, CaseIterable, Identifiable {
    case auto = 0
    case dark = 1
    case day  = 2

    var id: UInt8 { rawValue }

    var title: String {
        switch self {
        case .auto: return "跟随日夜"
        case .dark: return "暗色座舱"
        case .day: return "日光高亮"
        }
    }
}

enum PodCameraType: UInt8 {
    case none          = 0
    case speed         = 1
    case redLight      = 2
    case busLane       = 3
    case surveillance  = 4
    case intervalSpeed = 5
}

struct NavStateFlags: OptionSet {
    let rawValue: UInt8
    static let nightMode    = NavStateFlags(rawValue: 1 << 0)
    static let chimeTrigger = NavStateFlags(rawValue: 1 << 1)
    static let overSpeed    = NavStateFlags(rawValue: 1 << 2)
    static let trafficJam   = NavStateFlags(rawValue: 1 << 3)
    static let amapSource   = NavStateFlags(rawValue: 1 << 4)
}

// MARK: - NavState Packet (iPhone -> ESP32)

struct NavStatePacket: Equatable {
    var status: NavStatus = .idle
    var maneuver: ManeuverIcon = .none
    var nextManeuver: ManeuverIcon = .none
    var stepRemainDistM: UInt32 = 0
    var routeRemainDistM: UInt32 = 0
    var routeRemainTimeS: UInt32 = 0
    var speedKmh: Double = 0
    var speedLimitKmh: UInt8 = 0
    var cameraType: PodCameraType = .none
    var cameraDistM: UInt16 = 0
    var progressPct: UInt8 = 0
    var headingDeg: UInt16 = 0
    var phoneBatteryPct: UInt8 = 255
    var flags: NavStateFlags = []
    var nextRoadName: String = ""
    var currRoadName: String = ""
    var lanes: [UInt8] = []

    func encode() -> Data {
        var data = Data()
        data.reserveCapacity(128)
        data.append(0x01)  // version
        data.append(status.rawValue)
        data.append(maneuver.rawValue)
        data.append(nextManeuver.rawValue)
        data.appendLE(stepRemainDistM)
        data.appendLE(routeRemainDistM)
        data.appendLE(routeRemainTimeS)
        let spd10 = UInt16(clamping: Int((max(0, speedKmh) * 10.0).rounded()))
        data.appendLE(spd10)
        data.append(speedLimitKmh)
        data.append(cameraType.rawValue)
        data.appendLE(cameraDistM)
        data.append(min(progressPct, 100))
        data.appendLE(headingDeg % 360)
        data.append(phoneBatteryPct)
        data.append(flags.rawValue)

        let nextUtf8 = truncatedUTF8(nextRoadName, maxBytes: 64)
        data.append(UInt8(nextUtf8.count))
        data.append(nextUtf8)

        let currUtf8 = truncatedUTF8(currRoadName, maxBytes: 48)
        data.append(UInt8(currUtf8.count))
        data.append(currUtf8)

        let clampedLanes = Array(lanes.prefix(8))
        data.append(UInt8(clampedLanes.count))
        data.append(contentsOf: clampedLanes)
        return data
    }

    private func truncatedUTF8(_ str: String, maxBytes: Int) -> Data {
        var out = Data()
        for ch in str {
            let bytes = Data(String(ch).utf8)
            if out.count + bytes.count > maxBytes { break }
            out.append(bytes)
        }
        return out
    }
}

// MARK: - RoutePolyline Packet (iPhone -> ESP32)

struct LocalPolyPoint: Equatable {
    let dx: Int8  // -120..+120 (+right)
    let dy: Int8  // -120..+120 (+forward)
}

struct RoutePolylinePacket: Equatable {
    var seq: UInt8 = 0
    var scaleMeters: UInt16 = 300
    var turnPointIdx: UInt8 = 255
    var points: [LocalPolyPoint] = []

    func encode() -> Data {
        let clamped = Array(points.prefix(64))
        var data = Data()
        data.reserveCapacity(6 + clamped.count * 2)
        data.append(0x01)  // version
        data.append(seq)
        data.appendLE(scaleMeters)
        data.append(UInt8(clamped.count))
        data.append(turnPointIdx)
        for pt in clamped {
            data.append(UInt8(bitPattern: pt.dx))
            data.append(UInt8(bitPattern: pt.dy))
        }
        return data
    }
}

// MARK: - Control Commands (iPhone -> ESP32)

enum PodControlCommand {
    case syncTime(Date)
    case setBrightness(UInt8)
    case setScreenMode(PodScreenMode)
    case setTheme(PodThemeMode)
    case setAudio(enabled: Bool, volume: UInt8, testTone: UInt8)
    case calibrateImu
    case setRotation(UInt8)

    func encode() -> Data {
        var data = Data()
        switch self {
        case .syncTime(let date):
            let cal = Calendar.current
            let c = cal.dateComponents([.year, .month, .day, .weekday, .hour, .minute, .second], from: date)
            data.append(0x01)
            data.appendLE(UInt16(clamping: c.year ?? 2026))
            data.append(UInt8(clamping: c.month ?? 1))
            data.append(UInt8(clamping: c.day ?? 1))
            // Calendar weekday: 1=Sun..7=Sat -> protocol 0=Sun..6=Sat
            data.append(UInt8(((c.weekday ?? 1) - 1) % 7))
            data.append(UInt8(clamping: c.hour ?? 0))
            data.append(UInt8(clamping: c.minute ?? 0))
            data.append(UInt8(clamping: c.second ?? 0))
        case .setBrightness(let pct):
            data.append(0x02)
            data.append(min(max(pct, 5), 100))
        case .setScreenMode(let mode):
            data.append(0x03)
            data.append(mode.rawValue)
        case .setTheme(let theme):
            data.append(0x04)
            data.append(theme.rawValue)
        case .setAudio(let enabled, let volume, let testTone):
            data.append(0x05)
            data.append(enabled ? 1 : 0)
            data.append(min(volume, 100))
            data.append(testTone)
        case .calibrateImu:
            data.append(0x06)
        case .setRotation(let rot):
            data.append(0x07)
            data.append(rot & 0x03)
        }
        return data
    }
}

// MARK: - Telemetry Packet (ESP32 -> iPhone)

struct PodTelemetry: Equatable {
    var batteryMv: UInt16 = 0
    var batteryPct: UInt8 = 0
    var activePage: UInt8 = 4
    var brightness: UInt8 = 80
    var leanAngleDeg: Double = 0
    var maxLeftLeanDeg: Double = 0
    var maxRightLeanDeg: Double = 0
    var pitchDeg: Double = 0
    var chimeEnabled: Bool = true
    var usbPowered: Bool = false
    var imuReady: Bool = false
    var rtcReady: Bool = false
    var fwVersion: String = "--"

    static func decode(from data: Data) -> PodTelemetry? {
        guard data.count >= 17, data[0] == 0x01 else { return nil }
        var t = PodTelemetry()
        t.batteryMv       = data.readUInt16LE(at: 1)
        t.batteryPct      = data[3]
        t.activePage      = data[4]
        t.brightness      = data[5]
        t.leanAngleDeg    = Double(Int16(bitPattern: data.readUInt16LE(at: 6))) / 10.0
        t.maxLeftLeanDeg  = Double(data.readUInt16LE(at: 8)) / 10.0
        t.maxRightLeanDeg = Double(data.readUInt16LE(at: 10)) / 10.0
        t.pitchDeg        = Double(Int16(bitPattern: data.readUInt16LE(at: 12))) / 10.0
        let flags         = data[14]
        t.chimeEnabled    = (flags & (1 << 0)) != 0
        t.usbPowered      = (flags & (1 << 1)) != 0
        t.imuReady        = (flags & (1 << 2)) != 0
        t.rtcReady        = (flags & (1 << 3)) != 0
        t.fwVersion       = "v\(data[15]).\(data[16])"
        return t
    }
}

// MARK: - Data Little-Endian Helpers

private extension Data {
    mutating func appendLE(_ value: UInt16) {
        var v = value.littleEndian
        Swift.withUnsafeBytes(of: &v) { append(contentsOf: $0) }
    }

    mutating func appendLE(_ value: UInt32) {
        var v = value.littleEndian
        Swift.withUnsafeBytes(of: &v) { append(contentsOf: $0) }
    }

    func readUInt16LE(at offset: Int) -> UInt16 {
        let lo = UInt16(self[offset])
        let hi = UInt16(self[offset + 1])
        return lo | (hi << 8)
    }
}
