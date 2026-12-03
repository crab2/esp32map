import SwiftUI

struct ContentView: View {
    @EnvironmentObject var ble: MotoPodBLEManager
    @EnvironmentObject var coordinator: NavigationCoordinator

    var body: some View {
        TabView {
            NavigationHomeView()
                .tabItem {
                    Label("导航", systemImage: "location.north.fill")
                }

            PodPreviewView()
                .tabItem {
                    Label("圆屏预览", systemImage: "circle.dashed.inset.filled")
                }

            DeviceControlView()
                .tabItem {
                    Label("设备", systemImage: ble.state.isConnected ? "antenna.radiowaves.left.and.right" : "dot.radiowaves.left.and.right")
                }

            SettingsView()
                .tabItem {
                    Label("设置", systemImage: "gearshape.fill")
                }
        }
        .tint(Color(red: 0.0, green: 0.90, blue: 1.0))
    }
}
