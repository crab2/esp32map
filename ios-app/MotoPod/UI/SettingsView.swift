import SwiftUI
import UIKit

struct SettingsView: View {
    @EnvironmentObject var coordinator: NavigationCoordinator

    @State private var apiKeyDraft: String = ""
    @State private var plateDraft: String = ""
    @State private var ccDraft: Int = 250
    @State private var savedBanner: String = ""

    var body: some View {
        NavigationStack {
            Form {
                Section {
                    HStack {
                        Text("Bundle ID")
                        Spacer()
                        Text(coordinator.bundleIdentifier)
                            .font(.caption.monospaced())
                            .foregroundStyle(.cyan)
                            .textSelection(.enabled)
                        Button {
                            UIPasteboard.general.string = coordinator.bundleIdentifier
                            savedBanner = "已复制 Bundle ID"
                        } label: {
                            Image(systemName: "doc.on.doc")
                        }
                    }

                    SecureField("粘贴高德开放平台 iOS API Key", text: $apiKeyDraft)
                        .textInputAutocapitalization(.never)
                        .autocorrectionDisabled()

                    Button("保存并激活高德 SDK") {
                        coordinator.saveSettings(apiKey: apiKeyDraft, plate: plateDraft, cc: ccDraft)
                        savedBanner = coordinator.isAMapConfigured ? "高德 SDK 已生效" : "已切换为 Apple MapKit"
                    }
                    .buttonStyle(.borderedProminent)

                    if !savedBanner.isEmpty {
                        Text(savedBanner)
                            .font(.caption)
                            .foregroundStyle(.green)
                    }
                } header: {
                    Text("高德地图 iOS SDK 配置")
                } footer: {
                    Text("在 lbs.amap.com 控制台创建「iOS 平台」应用并填入上方 Bundle ID 即可免费获得 Key。若需摩托车专属算路规则，请在控制台开通相应服务；未开通时 App 会自动回退至「避高速驾车」算路。未填 Key 时也可使用 Apple MapKit 或内置模拟骑行。")
                }

                Section("摩托车信息（用于高德限行与算路）") {
                    TextField("车牌号（可选，如：京A88888）", text: $plateDraft)
                        .textInputAutocapitalization(.characters)
                    Stepper("排量：\(ccDraft) cc", value: $ccDraft, in: 50...2000, step: 50)
                }

                Section("硬件按键速查（Waveshare ESP32-S3-LCD-1.85）") {
                    VStack(alignment: .leading, spacing: 6) {
                        Text("• BOOT 短按：循环切换 转向HUD / 路线雷达 / 倾角车速 / 时钟")
                        Text("• BOOT 双击：切换背光亮度（35% / 70% / 100%）")
                        Text("• BOOT 长按 1.2s：摩托车直立倾角归零校准")
                        Text("• PWR 短按：屏幕息屏 / 唤醒")
                        Text("• PWR 长按 2.5s：安全断电关机")
                    }
                    .font(.caption)
                    .foregroundStyle(.secondary)
                }

                Section("关于") {
                    HStack {
                        Text("目标硬件")
                        Spacer()
                        Text("Waveshare ESP32-S3-LCD-1.85")
                            .foregroundStyle(.secondary)
                    }
                    HStack {
                        Text("高德 SDK")
                        Spacer()
                        Text("AMapNavi-NO-IDFA 11.3.300")
                            .foregroundStyle(.secondary)
                    }
                }
            }
            .navigationTitle("设置")
            .navigationBarTitleDisplayMode(.inline)
            .onAppear {
                apiKeyDraft = coordinator.amapAPIKey
                plateDraft = coordinator.licensePlate
                ccDraft = coordinator.motorcycleCC
            }
        }
    }
}
