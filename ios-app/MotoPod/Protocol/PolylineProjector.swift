import Foundation
import CoreLocation

/// Projects a geographic route polyline into a rider-centered, heading-up local
/// radar coordinate slice (`[-120, +120]`) suitable for single-packet BLE transfer.
enum PolylineProjector {
    private static let earthRadiusM = 6_371_000.0

    static func project(
        route: [CLLocationCoordinate2D],
        rider: CLLocationCoordinate2D,
        headingDeg: Double,
        speedKmh: Double,
        turnCoordinate: CLLocationCoordinate2D?,
        seq: UInt8
    ) -> RoutePolylinePacket {
        // Dynamic radar zoom based on riding speed
        let radiusM: Double
        if speedKmh >= 75 {
            radiusM = 800
        } else if speedKmh >= 45 {
            radiusM = 450
        } else {
            radiusM = 250
        }

        guard route.count >= 2 else {
            return RoutePolylinePacket(seq: seq, scaleMeters: UInt16(radiusM), turnPointIdx: 255, points: [])
        }

        // 1. Find nearest vertex index to rider
        var nearestIdx = 0
        var bestDist2 = Double.greatestFiniteMagnitude
        let cosLat = cos(rider.latitude * .pi / 180.0)
        for (idx, pt) in route.enumerated() {
            let dLat = (pt.latitude - rider.latitude)
            let dLon = (pt.longitude - rider.longitude) * cosLat
            let d2 = dLat * dLat + dLon * dLon
            if d2 < bestDist2 {
                bestDist2 = d2
                nearestIdx = idx
            }
        }

        // 2. Collect local window: slightly behind rider (~35m) to ~1.25 * radius ahead
        let startIdx = max(0, nearestIdx - 4)
        var slice: [CLLocationCoordinate2D] = []
        var accDist = 0.0
        slice.append(route[startIdx])
        for i in (startIdx + 1)..<route.count {
            let prev = route[i - 1]
            let cur = route[i]
            let seg = approxDistanceMeters(from: prev, to: cur, cosLat: cosLat)
            if i > nearestIdx {
                accDist += seg
            }
            // Decimate closely spaced vertices (< 6m) to maximize look-ahead within 64 points
            if let last = slice.last, approxDistanceMeters(from: last, to: cur, cosLat: cosLat) >= 6.0 || i == route.count - 1 {
                slice.append(cur)
            }
            if accDist > radiusM * 1.25 || slice.count >= 64 {
                break
            }
        }

        // 3. Rotate ENU meters by -headingDeg so +Y points along rider heading
        let headingRad = headingDeg * .pi / 180.0
        let cosH = cos(headingRad)
        let sinH = sin(headingRad)

        var localPts: [LocalPolyPoint] = []
        localPts.reserveCapacity(slice.count)

        var turnIdx: UInt8 = 255
        var bestTurnDist = 45.0  // snap turn marker within 45m

        for (idx, coord) in slice.enumerated() {
            let eastM  = (coord.longitude - rider.longitude) * (.pi / 180.0) * earthRadiusM * cosLat
            let northM = (coord.latitude - rider.latitude) * (.pi / 180.0) * earthRadiusM

            // Heading-up rotation: forward = north*cosH + east*sinH; right = east*cosH - north*sinH
            let forwardM = northM * cosH + eastM * sinH
            let rightM   = eastM * cosH - northM * sinH

            let nx = Int((rightM / radiusM * 120.0).rounded())
            let ny = Int((forwardM / radiusM * 120.0).rounded())
            let clampedX = Int8(max(-120, min(120, nx)))
            let clampedY = Int8(max(-120, min(120, ny)))
            localPts.append(LocalPolyPoint(dx: clampedX, dy: clampedY))

            if let turnCoord = turnCoordinate {
                let d = approxDistanceMeters(from: coord, to: turnCoord, cosLat: cosLat)
                if d < bestTurnDist {
                    bestTurnDist = d
                    turnIdx = UInt8(idx)
                }
            }
        }

        return RoutePolylinePacket(
            seq: seq,
            scaleMeters: UInt16(radiusM),
            turnPointIdx: turnIdx,
            points: localPts
        )
    }

    private static func approxDistanceMeters(
        from a: CLLocationCoordinate2D,
        to b: CLLocationCoordinate2D,
        cosLat: Double
    ) -> Double {
        let dx = (b.longitude - a.longitude) * (.pi / 180.0) * earthRadiusM * cosLat
        let dy = (b.latitude - a.latitude) * (.pi / 180.0) * earthRadiusM
        return hypot(dx, dy)
    }
}
