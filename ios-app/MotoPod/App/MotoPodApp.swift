import SwiftUI

@main
struct MotoPodApp: App {
    @StateObject private var bleManager: MotoPodBLEManager
    @StateObject private var coordinator: NavigationCoordinator

    init() {
        let ble = MotoPodBLEManager()
        _bleManager = StateObject(wrappedValue: ble)
        _coordinator = StateObject(wrappedValue: NavigationCoordinator(ble: ble))
    }

    var body: some Scene {
        WindowGroup {
            ContentView()
                .environmentObject(bleManager)
                .environmentObject(coordinator)
                .preferredColorScheme(.dark)
        }
    }
}
