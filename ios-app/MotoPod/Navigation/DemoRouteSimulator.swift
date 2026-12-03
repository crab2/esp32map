import Foundation
import CoreLocation

/// Built-in zero-API-key simulated motorcycle ride so users can verify the
/// ESP32-S3-LCD-1.85 HUD, Radar mini-map, speed limits, cameras, and chimes
/// on their desk within seconds of flashing.
final class DemoRouteSimulator {
    struct Step {
        let roadName: String
        let nextRoadName: String
        let icon: ManeuverIcon
        let lengthM: Double
        let speedKmh: Double
        let speedLimit: UInt8
        let cameraType: PodCameraType
        let lanes: [UInt8]
        let startCoord: CLLocationCoordinate2D
        let endCoord: CLLocationCoordinate2D
    }

    private var timer: Timer?
    private var stepIndex = 0
    private var stepProgressM = 0.0
    private var seq: UInt8 = 0
    private var lastChimeStep = -1

    // Scenic West Lake / Hangzhou winding motorcycle test loop
    private let steps: [Step] = [
        Step(
            roadName: "北山街", nextRoadName: "杨公堤",
            icon: .turnLeft, lengthM: 320, speedKmh: 48, speedLimit: 60,
            cameraType: .none, lanes: [0x81, 0x00, 0x02],
            startCoord: .init(latitude: 30.2610, longitude: 120.1450),
            endCoord:   .init(latitude: 30.2610, longitude: 120.1417)
        ),
        Step(
            roadName: "杨公堤", nextRoadName: "龙井路",
            icon: .slightRight, lengthM: 420, speedKmh: 56, speedLimit: 50,
            cameraType: .speed, lanes: [0x00, 0x84],
            startCoord: .init(latitude: 30.2610, longitude: 120.1417),
            endCoord:   .init(latitude: 30.2572, longitude: 120.1417)
        ),
        Step(
            roadName: "龙井路", nextRoadName: "梅灵北路隧道",
            icon: .tunnel, lengthM: 360, speedKmh: 52, speedLimit: 60,
            cameraType: .none, lanes: [0x80, 0x80],
            startCoord: .init(latitude: 30.2572, longitude: 120.1417),
            endCoord:   .init(latitude: 30.2550, longitude: 120.1385)
        ),
        Step(
            roadName: "梅灵北路", nextRoadName: "之江路环岛",
            icon: .roundaboutExit, lengthM: 280, speedKmh: 42, speedLimit: 60,
            cameraType: .redLight, lanes: [0x01, 0x80, 0x82],
            startCoord: .init(latitude: 30.2550, longitude: 120.1385),
            endCoord:   .init(latitude: 30.2525, longitude: 120.1392)
        ),
        Step(
            roadName: "之江路", nextRoadName: "钱塘江大桥观景台",
            icon: .destination, lengthM: 240, speedKmh: 38, speedLimit: 60,
            cameraType: .none, lanes: [],
            startCoord: .init(latitude: 30.2525, longitude: 120.1392),
            endCoord:   .init(latitude: 30.2525, longitude: 120.1417)
        ),
    ]

    private var fullRoute: [CLLocationCoordinate2D] {
        var pts: [CLLocationCoordinate2D] = []
        for s in steps {
            for k in 0..<12 {
                let t = Double(k) / 12.0
                pts.append(CLLocationCoordinate2D(
                    latitude: s.startCoord.latitude + (s.endCoord.latitude - s.startCoord.latitude) * t,
                    longitude: s.startCoord.longitude + (s.endCoord.longitude - s.startCoord.longitude) * t
                ))
            }
        }
        if let last = steps.last { pts.append(last.endCoord) }
        return pts
    }

    var isRunning: Bool { timer != nil }

    func start(onUpdate: @escaping (NavStatePacket, RoutePolylinePacket) -> Void) {
        stop()
        stepIndex = 0
        stepProgressM = 0
        lastChimeStep = -1
        let routePts = fullRoute
        let totalLen = steps.reduce(0.0) { $0 + $1.lengthM }

        timer = Timer.scheduledTimer(withTimeInterval: 0.5, repeats: true) { [weak self] _ in
            guard let self else { return }
            if self.stepIndex >= self.steps.count {
                self.stepIndex = 0
                self.stepProgressM = 0
                self.lastChimeStep = -1
            }

            let step = self.steps[self.stepIndex]
            let deltaM = (step.speedKmh / 3.6) * 0.5
            self.stepProgressM += deltaM

            if self.stepProgressM >= step.lengthM {
                self.stepIndex += 1
                self.stepProgressM = 0
                if self.stepIndex >= self.steps.count {
                    var arrived = NavStatePacket()
                    arrived.status = .arrived
                    arrived.maneuver = .destination
                    arrived.progressPct = 100
                    arrived.nextRoadName = "已到达目的地"
                    arrived.flags = [.nightMode, .chimeTrigger]
                    onUpdate(arrived, RoutePolylinePacket(seq: self.seq, scaleMeters: 250, turnPointIdx: 255, points: []))
                    return
                }
            }

            let cur = self.steps[self.stepIndex]
            let stepRemain = max(0, cur.lengthM - self.stepProgressM)
            let completed = self.steps.prefix(self.stepIndex).reduce(0.0) { $0 + $1.lengthM } + self.stepProgressM
            let routeRemain = max(0, totalLen - completed)
            let etaS = routeRemain / max(5.0, cur.speedKmh / 3.6)

            let t = min(1.0, self.stepProgressM / max(1.0, cur.lengthM))
            let rider = CLLocationCoordinate2D(
                latitude: cur.startCoord.latitude + (cur.endCoord.latitude - cur.startCoord.latitude) * t,
                longitude: cur.startCoord.longitude + (cur.endCoord.longitude - cur.startCoord.longitude) * t
            )
            let heading = Self.bearingDegrees(from: cur.startCoord, to: cur.endCoord)

            var flags: NavStateFlags = [.nightMode]
            if cur.speedLimit > 0 && cur.speedKmh > Double(cur.speedLimit) + 3 {
                flags.insert(.overSpeed)
            }
            if stepRemain <= 110 && self.lastChimeStep != self.stepIndex {
                self.lastChimeStep = self.stepIndex
                flags.insert(.chimeTrigger)
            }

            var nav = NavStatePacket()
            nav.status = .simulating
            nav.maneuver = cur.icon
            nav.nextManeuver = (self.stepIndex + 1 < self.steps.count) ? self.steps[self.stepIndex + 1].icon : .destination
            nav.stepRemainDistM = UInt32(stepRemain.rounded())
            nav.routeRemainDistM = UInt32(routeRemain.rounded())
            nav.routeRemainTimeS = UInt32(etaS.rounded())
            nav.speedKmh = cur.speedKmh + sin(completed / 45.0) * 3.5
            nav.speedLimitKmh = cur.speedLimit
            nav.cameraType = (cur.cameraType != .none && stepRemain < 260) ? cur.cameraType : .none
            nav.cameraDistM = (nav.cameraType != .none) ? UInt16(min(600, max(10, Int(stepRemain)))) : 0
            nav.progressPct = UInt8(clamping: Int((completed / max(1.0, totalLen) * 100.0).rounded()))
            nav.headingDeg = UInt16(clamping: Int(heading.rounded()) % 360)
            nav.flags = flags
            nav.nextRoadName = cur.nextRoadName
            nav.currRoadName = cur.roadName
            nav.lanes = cur.lanes

            self.seq &+= 1
            let poly = PolylineProjector.project(
                route: routePts,
                rider: rider,
                headingDeg: heading,
                speedKmh: nav.speedKmh,
                turnCoordinate: cur.endCoord,
                seq: self.seq
            )
            onUpdate(nav, poly)
        }
    }

    func stop() {
        timer?.invalidate()
        timer = nil
    }

    private static func bearingDegrees(from a: CLLocationCoordinate2D, to b: CLLocationCoordinate2D) -> Double {
        let lat1 = a.latitude * .pi / 180.0
        let lat2 = b.latitude * .pi / 180.0
        let dLon = (b.longitude - a.longitude) * .pi / 180.0
        let y = sin(dLon) * cos(lat2)
        let x = cos(lat1) * sin(lat2) - sin(lat1) * cos(lat2) * cos(dLon)
        let deg = atan2(y, x) * 180.0 / .pi
        return (deg + 360.0).truncatingRemainder(dividingBy: 360.0)
    }
}
