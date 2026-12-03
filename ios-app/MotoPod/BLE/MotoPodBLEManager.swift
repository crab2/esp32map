import Foundation
import CoreBluetooth
import Combine
import UIKit

struct DiscoveredPod: Identifiable, Equatable {
    let id: UUID
    let name: String
    var rssi: Int
    let peripheral: CBPeripheral

    static func == (lhs: DiscoveredPod, rhs: DiscoveredPod) -> Bool {
        lhs.id == rhs.id && lhs.name == rhs.name && lhs.rssi == rhs.rssi
    }
}

final class MotoPodBLEManager: NSObject, ObservableObject {
    enum ConnectionState: Equatable {
        case poweredOff
        case unauthorized
        case disconnected
        case scanning
        case connecting
        case connected(String)

        var label: String {
            switch self {
            case .poweredOff: return "蓝牙未开启"
            case .unauthorized: return "未授权蓝牙"
            case .disconnected: return "未连接"
            case .scanning: return "正在搜索 MotoPod-185..."
            case .connecting: return "正在连接..."
            case .connected(let name): return "已连接 · \(name)"
            }
        }

        var isConnected: Bool {
            if case .connected = self { return true }
            return false
        }
    }

    @Published var state: ConnectionState = .disconnected
    @Published var discoveredPods: [DiscoveredPod] = []
    @Published var telemetry: PodTelemetry = PodTelemetry()
    @Published var lastButtonEventText: String = ""
    @Published var packetsSent: Int = 0

    private let lastDeviceKey = "motopod.lastPeripheralUUID"
    private var central: CBCentralManager!
    private var activePeripheral: CBPeripheral?
    private var navStateChar: CBCharacteristic?
    private var polylineChar: CBCharacteristic?
    private var controlChar: CBCharacteristic?
    private var telemetryChar: CBCharacteristic?
    private var buttonChar: CBCharacteristic?

    private var lastNavSendDate: Date = .distantPast
    private var lastPolySendDate: Date = .distantPast
    private var reconnectWorkItem: DispatchWorkItem?
    private var userRequestedDisconnect = false

    override init() {
        super.init()
        UIDevice.current.isBatteryMonitoringEnabled = true
        central = CBCentralManager(
            delegate: self,
            queue: .main,
            options: [
                CBCentralManagerOptionRestoreIdentifierKey: "com.motopod.ble.central",
                CBCentralManagerOptionShowPowerAlertKey: true,
            ]
        )
    }

    // MARK: - Public Controls

    func startScan() {
        guard central.state == .poweredOn else { return }
        userRequestedDisconnect = false
        discoveredPods.removeAll()
        state = .scanning
        central.scanForPeripherals(
            withServices: [MotoPodUUID.service],
            options: [CBCentralManagerScanOptionAllowDuplicatesKey: false]
        )
    }

    func stopScan() {
        if central.isScanning {
            central.stopScan()
        }
        if case .scanning = state {
            state = .disconnected
        }
    }

    func connect(to pod: DiscoveredPod) {
        stopScan()
        userRequestedDisconnect = false
        activePeripheral = pod.peripheral
        activePeripheral?.delegate = self
        state = .connecting
        UserDefaults.standard.set(pod.id.uuidString, forKey: lastDeviceKey)
        central.connect(pod.peripheral, options: [
            CBConnectPeripheralOptionNotifyOnDisconnectionKey: true,
        ])
    }

    func disconnect() {
        userRequestedDisconnect = true
        reconnectWorkItem?.cancel()
        if let p = activePeripheral {
            central.cancelPeripheralConnection(p)
        }
        clearCharacteristics()
        state = .disconnected
    }

    func tryAutoReconnect() {
        guard central.state == .poweredOn, !userRequestedDisconnect, activePeripheral == nil else { return }
        if let uuidStr = UserDefaults.standard.string(forKey: lastDeviceKey),
           let uuid = UUID(uuidString: uuidStr) {
            let known = central.retrievePeripherals(withIdentifiers: [uuid])
            if let p = known.first {
                activePeripheral = p
                p.delegate = self
                state = .connecting
                central.connect(p, options: nil)
                return
            }
        }
        startScan()
    }

    // MARK: - Data Transmission

    func sendNavState(_ packet: NavStatePacket, force: Bool = false) {
        guard let peripheral = activePeripheral, let char = navStateChar else { return }
        let now = Date()
        if !force && now.timeIntervalSince(lastNavSendDate) < 0.28 { return }
        lastNavSendDate = now

        var enriched = packet
        let batLevel = UIDevice.current.batteryLevel
        if batLevel >= 0 {
            enriched.phoneBatteryPct = UInt8(clamping: Int((batLevel * 100).rounded()))
        }
        let payload = enriched.encode()
        let writeType: CBCharacteristicWriteType = char.properties.contains(.writeWithoutResponse) ? .withoutResponse : .withResponse
        peripheral.writeValue(payload, for: char, type: writeType)
        packetsSent += 1
    }

    func sendRoutePolyline(_ packet: RoutePolylinePacket, force: Bool = false) {
        guard let peripheral = activePeripheral, let char = polylineChar else { return }
        let now = Date()
        if !force && now.timeIntervalSince(lastPolySendDate) < 0.65 { return }
        lastPolySendDate = now

        let payload = packet.encode()
        let writeType: CBCharacteristicWriteType = char.properties.contains(.writeWithoutResponse) ? .withoutResponse : .withResponse
        peripheral.writeValue(payload, for: char, type: writeType)
    }

    func sendControl(_ command: PodControlCommand) {
        guard let peripheral = activePeripheral, let char = controlChar else { return }
        let payload = command.encode()
        let writeType: CBCharacteristicWriteType = char.properties.contains(.write) ? .withResponse : .withoutResponse
        peripheral.writeValue(payload, for: char, type: writeType)
    }

    private func clearCharacteristics() {
        navStateChar = nil
        polylineChar = nil
        controlChar = nil
        telemetryChar = nil
        buttonChar = nil
    }

    private func scheduleReconnect() {
        guard !userRequestedDisconnect else { return }
        reconnectWorkItem?.cancel()
        let item = DispatchWorkItem { [weak self] in
            self?.tryAutoReconnect()
        }
        reconnectWorkItem = item
        DispatchQueue.main.asyncAfter(deadline: .now() + 2.5, execute: item)
    }
}

// MARK: - CBCentralManagerDelegate

extension MotoPodBLEManager: CBCentralManagerDelegate {
    func centralManager(_ central: CBCentralManager, willRestoreState dict: [String: Any]) {
        if let peripherals = dict[CBCentralManagerRestoredStatePeripheralsKey] as? [CBPeripheral],
           let restored = peripherals.first {
            activePeripheral = restored
            restored.delegate = self
            if restored.state == .connected {
                state = .connected(restored.name ?? "MotoPod-185")
                restored.discoverServices([MotoPodUUID.service])
            }
        }
    }

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        switch central.state {
        case .poweredOn:
            state = .disconnected
            tryAutoReconnect()
        case .poweredOff:
            clearCharacteristics()
            state = .poweredOff
        case .unauthorized:
            state = .unauthorized
        default:
            state = .disconnected
        }
    }

    func centralManager(
        _ central: CBCentralManager,
        didDiscover peripheral: CBPeripheral,
        advertisementData: [String: Any],
        rssi RSSI: NSNumber
    ) {
        let name = peripheral.name ?? (advertisementData[CBAdvertisementDataLocalNameKey] as? String) ?? "MotoPod-185"
        let pod = DiscoveredPod(id: peripheral.identifier, name: name, rssi: RSSI.intValue, peripheral: peripheral)
        if let idx = discoveredPods.firstIndex(where: { $0.id == pod.id }) {
            discoveredPods[idx] = pod
        } else {
            discoveredPods.append(pod)
        }

        // Auto-connect immediately if it matches last paired MotoPod
        if let saved = UserDefaults.standard.string(forKey: lastDeviceKey),
           saved == peripheral.identifier.uuidString,
           !userRequestedDisconnect {
            connect(to: pod)
        }
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        state = .connected(peripheral.name ?? "MotoPod-185")
        peripheral.delegate = self
        peripheral.discoverServices([MotoPodUUID.service])
    }

    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        activePeripheral = nil
        clearCharacteristics()
        state = .disconnected
        scheduleReconnect()
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        activePeripheral = nil
        clearCharacteristics()
        state = .disconnected
        scheduleReconnect()
    }
}

// MARK: - CBPeripheralDelegate

extension MotoPodBLEManager: CBPeripheralDelegate {
    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        guard error == nil, let services = peripheral.services else { return }
        for service in services where service.uuid == MotoPodUUID.service {
            peripheral.discoverCharacteristics([
                MotoPodUUID.navState,
                MotoPodUUID.routePolyline,
                MotoPodUUID.control,
                MotoPodUUID.telemetry,
                MotoPodUUID.buttonEvent,
            ], for: service)
        }
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        guard error == nil, let chars = service.characteristics else { return }
        for c in chars {
            switch c.uuid {
            case MotoPodUUID.navState:
                navStateChar = c
            case MotoPodUUID.routePolyline:
                polylineChar = c
            case MotoPodUUID.control:
                controlChar = c
            case MotoPodUUID.telemetry:
                telemetryChar = c
                peripheral.setNotifyValue(true, for: c)
                peripheral.readValue(for: c)
            case MotoPodUUID.buttonEvent:
                buttonChar = c
                peripheral.setNotifyValue(true, for: c)
            default:
                break
            }
        }
        // Automatically sync iPhone time to ESP32 PCF85063 hardware RTC on connect
        if controlChar != nil {
            sendControl(.syncTime(Date()))
        }
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard error == nil, let data = characteristic.value else { return }
        if characteristic.uuid == MotoPodUUID.telemetry {
            if let decoded = PodTelemetry.decode(from: data) {
                telemetry = decoded
            }
        } else if characteristic.uuid == MotoPodUUID.buttonEvent, let code = data.first {
            switch code {
            case 1: lastButtonEventText = "按键: 切换显示模式"
            case 2: lastButtonEventText = "按键: 切换亮度档位"
            case 3: lastButtonEventText = "按键: 倾角已归零"
            case 4: lastButtonEventText = "按键: 屏幕息屏/唤醒"
            default: break
            }
        }
    }
}
