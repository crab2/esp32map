import Foundation
import MapKit
import CoreLocation

/// Built-in Apple MapKit navigation fallback engine.
/// Works worldwide without any third-party API key and streams real-time GPS
/// turn-by-turn guidance + vector route polyline to MotoPod-185.
final class MapKitNavigationEngine: NSObject {
    var onSearchResults: (([SearchDestination]) -> Void)?
    var onUpdate: ((NavStatePacket, RoutePolylinePacket) -> Void)?
    var onStatus: ((String, Bool) -> Void)?
    var onStop: (() -> Void)?

    private let locationManager = CLLocationManager()
    private var activeRoute: MKRoute?
    private var routeCoords: [CLLocationCoordinate2D] = []
    private var activeStepIdx = 0
    private var seq: UInt8 = 0
    private var lastChimeStep = -1
    private var lastLocation: CLLocation?

    override init() {
        super.init()
        locationManager.delegate = self
        locationManager.desiredAccuracy = kCLLocationAccuracyBestForNavigation
        locationManager.activityType = .automotiveNavigation
        locationManager.allowsBackgroundLocationUpdates = true
        locationManager.pausesLocationUpdatesAutomatically = false
    }

    func requestLocationPermission() {
        locationManager.requestAlwaysAuthorization()
        locationManager.startUpdatingLocation()
    }

    func currentCoordinate() -> CLLocationCoordinate2D? {
        locationManager.location?.coordinate ?? lastLocation?.coordinate
    }

    func search(keyword: String) {
        let req = MKLocalSearch.Request()
        req.naturalLanguageQuery = keyword
        if let coord = currentCoordinate() {
            req.region = MKCoordinateRegion(center: coord, latitudinalMeters: 30_000, longitudinalMeters: 30_000)
        }
        MKLocalSearch(request: req).start { [weak self] response, error in
            DispatchQueue.main.async {
                if let error {
                    self?.onStatus?("Apple 地图搜索失败: \(error.localizedDescription)", true)
                    return
                }
                let items = (response?.mapItems ?? []).map { mi in
                    SearchDestination(
                        id: UUID().uuidString,
                        poiId: nil,
                        name: mi.name ?? "未知地点",
                        subtitle: mi.placemark.title ?? "",
                        coordinate: mi.placemark.coordinate,
                        source: .appleMapKit
                    )
                }
                self?.onSearchResults?(items)
            }
        }
    }

    func startNavigation(to destination: SearchDestination, avoidHighways: Bool) {
        requestLocationPermission()
        guard let origin = currentCoordinate() else {
            onStatus?("尚未获取到手机 GPS 定位，请开启定位权限后重试", true)
            return
        }

        let req = MKDirections.Request()
        req.source = MKMapItem(placemark: MKPlacemark(coordinate: origin))
        req.destination = MKMapItem(placemark: MKPlacemark(coordinate: destination.coordinate))
        req.transportType = .automobile
        req.requestsAlternateRoutes = false

        onStatus?("正在通过 Apple MapKit 规划路线...", false)
        MKDirections(request: req).calculate { [weak self] resp, err in
            DispatchQueue.main.async {
                guard let self else { return }
                if let err {
                    self.onStatus?("MapKit 算路失败: \(err.localizedDescription)", true)
                    return
                }
                guard let route = resp?.routes.first else {
                    self.onStatus?("未找到可用路线", true)
                    return
                }
                self.activeRoute = route
                self.activeStepIdx = 0
                self.lastChimeStep = -1
                self.routeCoords = Self.extractCoordinates(from: route.polyline)
                self.locationManager.startUpdatingLocation()
                self.onStatus?("Apple MapKit 导航已启动（\(Int(route.distance / 1000)) km）", false)
                if let loc = self.locationManager.location {
                    self.processLocation(loc)
                }
            }
        }
    }

    func stopNavigation() {
        activeRoute = nil
        routeCoords = []
        activeStepIdx = 0
        onStop?()
    }

    private static func extractCoordinates(from polyline: MKPolyline) -> [CLLocationCoordinate2D] {
        var coords = Array(repeating: kCLLocationCoordinate2DInvalid, count: polyline.pointCount)
        polyline.getCoordinates(&coords, range: NSRange(location: 0, length: polyline.pointCount))
        return coords
    }

    private func processLocation(_ loc: CLLocation) {
        lastLocation = loc
        guard let route = activeRoute, !route.steps.isEmpty else { return }

        // Advance active step when within 30m of step endpoint
        while activeStepIdx + 1 < route.steps.count {
            let stepEnd = Self.endCoordinate(of: route.steps[activeStepIdx])
            let d = loc.distance(from: CLLocation(latitude: stepEnd.latitude, longitude: stepEnd.longitude))
            if d < 30 {
                activeStepIdx += 1
            } else {
                break
            }
        }

        let curStep = route.steps[min(activeStepIdx, route.steps.count - 1)]
        let nextStep = (activeStepIdx + 1 < route.steps.count) ? route.steps[activeStepIdx + 1] : nil
        let turnCoord = Self.endCoordinate(of: curStep)
        let stepDist = max(0, loc.distance(from: CLLocation(latitude: turnCoord.latitude, longitude: turnCoord.longitude)))

        let remainingTail = route.steps.dropFirst(activeStepIdx + 1).reduce(0.0) { $0 + $1.distance }
        let routeRemain = stepDist + remainingTail
        let arrived = (activeStepIdx == route.steps.count - 1 && stepDist < 28)

        let speedKmh = max(0, loc.speed * 3.6)
        let estSpeedMs = max(speedKmh / 3.6, 8.5)
        let etaS = routeRemain / estSpeedMs
        let progress = route.distance > 1 ? max(0, min(100, Int(((route.distance - routeRemain) / route.distance) * 100))) : 0

        let icon = arrived ? .destination : Self.inferIcon(from: (nextStep ?? curStep).instructions)
        var flags: NavStateFlags = [.nightMode]
        if stepDist <= 120 && lastChimeStep != activeStepIdx {
            lastChimeStep = activeStepIdx
            flags.insert(.chimeTrigger)
        }

        var nav = NavStatePacket()
        nav.status = arrived ? .arrived : .navigating
        nav.maneuver = icon
        nav.stepRemainDistM = UInt32(stepDist.rounded())
        nav.routeRemainDistM = UInt32(routeRemain.rounded())
        nav.routeRemainTimeS = UInt32(etaS.rounded())
        nav.speedKmh = speedKmh
        nav.progressPct = UInt8(progress)
        nav.headingDeg = UInt16(max(0, Int(loc.course.rounded())) % 360)
        nav.flags = flags
        nav.nextRoadName = (nextStep ?? curStep).instructions.isEmpty ? "沿当前道路行驶" : (nextStep ?? curStep).instructions
        nav.currRoadName = curStep.instructions

        seq &+= 1
        let poly = PolylineProjector.project(
            route: routeCoords,
            rider: loc.coordinate,
            headingDeg: loc.course >= 0 ? loc.course : 0,
            speedKmh: speedKmh,
            turnCoordinate: turnCoord,
            seq: seq
        )
        onUpdate?(nav, poly)
    }

    private static func endCoordinate(of step: MKRoute.Step) -> CLLocationCoordinate2D {
        let n = step.polyline.pointCount
        guard n > 0 else { return CLLocationCoordinate2D() }
        var coord = kCLLocationCoordinate2DInvalid
        step.polyline.getCoordinates(&coord, range: NSRange(location: n - 1, length: 1))
        return coord
    }

    private static func inferIcon(from text: String) -> ManeuverIcon {
        let lower = text.lowercased()
        if text.contains("掉头") || lower.contains("u-turn") { return .uTurnLeft }
        if text.contains("环岛") || lower.contains("roundabout") { return .roundaboutExit }
        if text.contains("左转") || lower.contains("turn left") { return .turnLeft }
        if text.contains("右转") || lower.contains("turn right") { return .turnRight }
        if text.contains("左前") || lower.contains("slight left") || lower.contains("keep left") { return .slightLeft }
        if text.contains("右前") || lower.contains("slight right") || lower.contains("keep right") { return .slightRight }
        if text.contains("目的地") || lower.contains("destination") || lower.contains("arrive") { return .destination }
        return .straight
    }
}

extension MapKitNavigationEngine: CLLocationManagerDelegate {
    func locationManager(_ manager: CLLocationManager, didUpdateLocations locations: [CLLocation]) {
        guard let loc = locations.last else { return }
        processLocation(loc)
    }
}
