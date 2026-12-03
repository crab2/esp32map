#include "ui_manager.h"
#include "fonts.h"
#include "nav_icons.h"
#include "../bsp/bsp_pins.h"

#include <Arduino.h>
#include <lvgl.h>
#include <esp_heap_caps.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace motopod {

constexpr uint16_t MANEUVER_CANVAS_SZ = 88;
constexpr uint16_t RADAR_CANVAS_SZ    = 216;

struct Palette {
    lv_color_t bg;
    lv_color_t card;
    lv_color_t textPrimary;
    lv_color_t textSecondary;
    lv_color_t accent;
    lv_color_t accentDim;
    lv_color_t warn;
    lv_color_t danger;
    lv_color_t success;
};

static Palette getPalette(bool dark) {
    if (dark) {
        return {
            lv_color_hex(0x05080F),
            lv_color_hex(0x101A2B),
            lv_color_hex(0xFFFFFF),
            lv_color_hex(0x8FA3BF),
            lv_color_hex(0x00E5FF),
            lv_color_hex(0x1A3550),
            lv_color_hex(0xFFB300),
            lv_color_hex(0xFF3D5A),
            lv_color_hex(0x00E676),
        };
    }
    return {
        lv_color_hex(0xF3F7FC),
        lv_color_hex(0xDCE6F2),
        lv_color_hex(0x0A1220),
        lv_color_hex(0x475A74),
        lv_color_hex(0x0066DD),
        lv_color_hex(0xB8CBE0),
        lv_color_hex(0xD97706),
        lv_color_hex(0xDC2626),
        lv_color_hex(0x059669),
    };
}

// Root screen + shared chrome
static lv_obj_t* s_root = nullptr;
static lv_obj_t* s_progressArc = nullptr;
static lv_obj_t* s_topBleDot = nullptr;
static lv_obj_t* s_topTimeLbl = nullptr;
static lv_obj_t* s_topBatLbl = nullptr;
static lv_obj_t* s_toastBox = nullptr;
static lv_obj_t* s_toastLbl = nullptr;
static uint32_t  s_toastHideMs = 0;

// Page 1: TBT HUD
static lv_obj_t* s_pageHud = nullptr;
static lv_obj_t* s_maneuverCanvas = nullptr;
static lv_color_t* s_maneuverBuf = nullptr;
static lv_obj_t* s_hudDistLbl = nullptr;
static lv_obj_t* s_hudRoadLbl = nullptr;
static lv_obj_t* s_hudLaneLbl = nullptr;
static lv_obj_t* s_hudLimitBadge = nullptr;
static lv_obj_t* s_hudLimitLbl = nullptr;
static lv_obj_t* s_hudSpeedLbl = nullptr;
static lv_obj_t* s_hudEtaLbl = nullptr;
static lv_obj_t* s_hudStatusBanner = nullptr;

// Page 2: Vector Route Radar
static lv_obj_t* s_pageRadar = nullptr;
static lv_obj_t* s_radarCanvas = nullptr;
static lv_color_t* s_radarBuf = nullptr;
static lv_obj_t* s_radarTopLbl = nullptr;
static lv_obj_t* s_radarScaleLbl = nullptr;
static lv_obj_t* s_radarBottomLbl = nullptr;

// Page 3: Moto Telemetry / Lean Angle
static lv_obj_t* s_pageTelemetry = nullptr;
static lv_obj_t* s_leanArcLeft = nullptr;
static lv_obj_t* s_leanArcRight = nullptr;
static lv_obj_t* s_telSpeedLbl = nullptr;
static lv_obj_t* s_telUnitLbl = nullptr;
static lv_obj_t* s_telLeanLbl = nullptr;
static lv_obj_t* s_telMaxLbl = nullptr;
static lv_obj_t* s_telBatLbl = nullptr;

// Page 4: Standby Clock / Pairing
static lv_obj_t* s_pageClock = nullptr;
static lv_obj_t* s_clockRing = nullptr;
static lv_obj_t* s_clockTimeLbl = nullptr;
static lv_obj_t* s_clockDateLbl = nullptr;
static lv_obj_t* s_clockBleBadge = nullptr;
static lv_obj_t* s_clockBleLbl = nullptr;
static lv_obj_t* s_clockHintLbl = nullptr;

// State
static ScreenMode s_requestedMode = ScreenMode::AutoHud;
static ThemeMode  s_themeMode = ThemeMode::Auto;
static bool       s_currentDark = true;
static uint8_t    s_activePage = 4;  // 1=HUD, 2=Radar, 3=Telemetry, 4=Clock
static ManeuverIcon s_lastIcon = ManeuverIcon::None;
static bool       s_lastIconUrgent = false;
static bool       s_lastIconDark = true;
static uint32_t   s_lastRadarDrawMs = 0;

static void formatDistance(uint32_t meters, char* buf, size_t sz) {
    if (meters >= 10000) {
        snprintf(buf, sz, "%lu km", static_cast<unsigned long>(meters / 1000));
    } else if (meters >= 1000) {
        snprintf(buf, sz, "%.1f km", meters / 1000.0f);
    } else if (meters >= 100) {
        uint32_t rounded = ((meters + 5) / 10) * 10;
        snprintf(buf, sz, "%lu m", static_cast<unsigned long>(rounded));
    } else {
        snprintf(buf, sz, "%lu m", static_cast<unsigned long>(meters));
    }
}

static void formatEta(uint32_t sec, char* buf, size_t sz) {
    if (sec < 60) {
        snprintf(buf, sz, "<1分");
    } else if (sec < 3600) {
        snprintf(buf, sz, "%lu分", static_cast<unsigned long>((sec + 30) / 60));
    } else {
        unsigned long h = sec / 3600;
        unsigned long m = (sec % 3600) / 60;
        snprintf(buf, sz, "%lu时%02lu分", h, m);
    }
}

static const char* maneuverShortZh(ManeuverIcon icon) {
    switch (icon) {
        case ManeuverIcon::Straight:        return "直行";
        case ManeuverIcon::TurnLeft:        return "左转";
        case ManeuverIcon::TurnRight:       return "右转";
        case ManeuverIcon::SlightLeft:      return "左前方";
        case ManeuverIcon::SlightRight:     return "右前方";
        case ManeuverIcon::SharpLeft:       return "左后转";
        case ManeuverIcon::SharpRight:      return "右后转";
        case ManeuverIcon::UTurnLeft:       return "左掉头";
        case ManeuverIcon::UTurnRight:      return "右掉头";
        case ManeuverIcon::RoundaboutEnter: return "进环岛";
        case ManeuverIcon::RoundaboutExit:  return "出环岛";
        case ManeuverIcon::MergeLeft:       return "靠左";
        case ManeuverIcon::MergeRight:      return "靠右";
        case ManeuverIcon::Tunnel:          return "进隧道";
        case ManeuverIcon::TollGate:        return "收费站";
        case ManeuverIcon::ServiceArea:     return "服务区";
        case ManeuverIcon::Waypoint:        return "途经点";
        case ManeuverIcon::Destination:     return "目的地";
        default:                            return "导航中";
    }
}

static lv_obj_t* createFullPage(lv_obj_t* parent) {
    lv_obj_t* p = lv_obj_create(parent);
    lv_obj_remove_style_all(p);
    lv_obj_set_size(p, LCD_WIDTH, LCD_HEIGHT);
    lv_obj_center(p);
    lv_obj_clear_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    return p;
}

static void applyThemeColors(bool dark) {
    s_currentDark = dark;
    const Palette pal = getPalette(dark);

    lv_obj_set_style_bg_color(s_root, pal.bg, 0);
    lv_obj_set_style_arc_color(s_progressArc, pal.accentDim, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_progressArc, pal.accent, LV_PART_INDICATOR);

    lv_obj_set_style_text_color(s_topTimeLbl, pal.textSecondary, 0);
    lv_obj_set_style_text_color(s_topBatLbl, pal.textSecondary, 0);

    // HUD
    lv_obj_set_style_text_color(s_hudDistLbl, pal.textPrimary, 0);
    lv_obj_set_style_text_color(s_hudRoadLbl, pal.textPrimary, 0);
    lv_obj_set_style_text_color(s_hudLaneLbl, pal.accent, 0);
    lv_obj_set_style_text_color(s_hudSpeedLbl, pal.textPrimary, 0);
    lv_obj_set_style_text_color(s_hudEtaLbl, pal.textSecondary, 0);

    // Radar
    lv_obj_set_style_text_color(s_radarTopLbl, pal.textPrimary, 0);
    lv_obj_set_style_text_color(s_radarScaleLbl, pal.textSecondary, 0);
    lv_obj_set_style_text_color(s_radarBottomLbl, pal.textPrimary, 0);

    // Telemetry
    lv_obj_set_style_arc_color(s_leanArcLeft, pal.card, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_leanArcRight, pal.card, LV_PART_MAIN);
    lv_obj_set_style_text_color(s_telSpeedLbl, pal.textPrimary, 0);
    lv_obj_set_style_text_color(s_telUnitLbl, pal.textSecondary, 0);
    lv_obj_set_style_text_color(s_telLeanLbl, pal.accent, 0);
    lv_obj_set_style_text_color(s_telMaxLbl, pal.textSecondary, 0);
    lv_obj_set_style_text_color(s_telBatLbl, pal.textSecondary, 0);

    // Clock
    lv_obj_set_style_arc_color(s_clockRing, pal.accentDim, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_clockRing, pal.accent, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(s_clockTimeLbl, pal.textPrimary, 0);
    lv_obj_set_style_text_color(s_clockDateLbl, pal.textSecondary, 0);
    lv_obj_set_style_bg_color(s_clockBleBadge, pal.card, 0);
    lv_obj_set_style_text_color(s_clockHintLbl, pal.textSecondary, 0);

    // Force icon redraw on next update
    s_lastIconDark = !dark;
}

static void showOnlyPage(uint8_t page1to4) {
    s_activePage = page1to4;
    auto setVis = [](lv_obj_t* obj, bool visible) {
        if (visible) lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    };
    setVis(s_pageHud, page1to4 == 1);
    setVis(s_pageRadar, page1to4 == 2);
    setVis(s_pageTelemetry, page1to4 == 3);
    setVis(s_pageClock, page1to4 == 4);
    setVis(s_progressArc, page1to4 == 1 || page1to4 == 2);
}

void uiInit() {
    s_root = lv_scr_act();
    lv_obj_remove_style_all(s_root);
    lv_obj_set_style_bg_opa(s_root, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_root, LV_OBJ_FLAG_SCROLLABLE);

    // Outer 360-degree route progress ring
    s_progressArc = lv_arc_create(s_root);
    lv_obj_set_size(s_progressArc, 352, 352);
    lv_obj_center(s_progressArc);
    lv_arc_set_rotation(s_progressArc, 270);
    lv_arc_set_bg_angles(s_progressArc, 0, 360);
    lv_arc_set_range(s_progressArc, 0, 100);
    lv_arc_set_value(s_progressArc, 0);
    lv_obj_remove_style(s_progressArc, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(s_progressArc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(s_progressArc, 6, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_progressArc, 6, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_progressArc, true, LV_PART_INDICATOR);

    // ===================== PAGE 1: TURN-BY-TURN HUD =====================
    s_pageHud = createFullPage(s_root);

    s_maneuverBuf = static_cast<lv_color_t*>(
        heap_caps_calloc(MANEUVER_CANVAS_SZ * MANEUVER_CANVAS_SZ, sizeof(lv_color_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_maneuverBuf) {
        s_maneuverBuf = static_cast<lv_color_t*>(calloc(MANEUVER_CANVAS_SZ * MANEUVER_CANVAS_SZ, sizeof(lv_color_t)));
    }
    s_maneuverCanvas = lv_canvas_create(s_pageHud);
    lv_canvas_set_buffer(s_maneuverCanvas, s_maneuverBuf, MANEUVER_CANVAS_SZ, MANEUVER_CANVAS_SZ, LV_IMG_CF_TRUE_COLOR);
    lv_obj_align(s_maneuverCanvas, LV_ALIGN_TOP_MID, 0, 52);

    // Speed limit / camera alert red-ring badge (right of arrow)
    s_hudLimitBadge = lv_obj_create(s_pageHud);
    lv_obj_remove_style_all(s_hudLimitBadge);
    lv_obj_set_size(s_hudLimitBadge, 54, 54);
    lv_obj_set_style_radius(s_hudLimitBadge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(s_hudLimitBadge, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(s_hudLimitBadge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_hudLimitBadge, lv_color_hex(0xE11D48), 0);
    lv_obj_set_style_border_width(s_hudLimitBadge, 5, 0);
    lv_obj_align(s_hudLimitBadge, LV_ALIGN_TOP_MID, 94, 68);
    s_hudLimitLbl = lv_label_create(s_hudLimitBadge);
    lv_obj_set_style_text_font(s_hudLimitLbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(s_hudLimitLbl, lv_color_hex(0x0A1220), 0);
    lv_label_set_text(s_hudLimitLbl, "60");
    lv_obj_center(s_hudLimitLbl);
    lv_obj_add_flag(s_hudLimitBadge, LV_OBJ_FLAG_HIDDEN);

    // Next maneuver distance (giant high-contrast)
    s_hudDistLbl = lv_label_create(s_pageHud);
    lv_obj_set_style_text_font(s_hudDistLbl, &lv_font_montserrat_40, 0);
    lv_label_set_text(s_hudDistLbl, "-- m");
    lv_obj_align(s_hudDistLbl, LV_ALIGN_TOP_MID, 0, 146);

    // Road name (20px OFL CJK font with circular marquee)
    s_hudRoadLbl = lv_label_create(s_pageHud);
    lv_obj_set_style_text_font(s_hudRoadLbl, &font_cjk_20, 0);
    lv_obj_set_width(s_hudRoadLbl, 274);
    lv_label_set_long_mode(s_hudRoadLbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(s_hudRoadLbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_hudRoadLbl, "等待开始导航");
    lv_obj_align(s_hudRoadLbl, LV_ALIGN_TOP_MID, 0, 198);

    // Lane guidance strip
    s_hudLaneLbl = lv_label_create(s_pageHud);
    lv_obj_set_style_text_font(s_hudLaneLbl, &font_cjk_20, 0);
    lv_label_set_text(s_hudLaneLbl, "");
    lv_obj_align(s_hudLaneLbl, LV_ALIGN_TOP_MID, 0, 228);

    // Status warning pill (Rerouting / GPS Weak / Simulating)
    s_hudStatusBanner = lv_label_create(s_pageHud);
    lv_obj_set_style_text_font(s_hudStatusBanner, &font_cjk_20, 0);
    lv_obj_set_style_text_color(s_hudStatusBanner, lv_color_hex(0xFFB300), 0);
    lv_label_set_text(s_hudStatusBanner, "");
    lv_obj_align(s_hudStatusBanner, LV_ALIGN_TOP_MID, 0, 228);

    // Bottom cockpit cluster: Speed + ETA
    s_hudSpeedLbl = lv_label_create(s_pageHud);
    lv_obj_set_style_text_font(s_hudSpeedLbl, &lv_font_montserrat_28, 0);
    lv_label_set_text(s_hudSpeedLbl, "0 km/h");
    lv_obj_align(s_hudSpeedLbl, LV_ALIGN_BOTTOM_MID, 0, -58);

    s_hudEtaLbl = lv_label_create(s_pageHud);
    lv_obj_set_style_text_font(s_hudEtaLbl, &font_cjk_20, 0);
    lv_label_set_text(s_hudEtaLbl, "-- km · --分");
    lv_obj_align(s_hudEtaLbl, LV_ALIGN_BOTTOM_MID, 0, -28);

    // ===================== PAGE 2: ROUTE RADAR =====================
    s_pageRadar = createFullPage(s_root);

    s_radarBuf = static_cast<lv_color_t*>(
        heap_caps_calloc(RADAR_CANVAS_SZ * RADAR_CANVAS_SZ, sizeof(lv_color_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_radarBuf) {
        s_radarBuf = static_cast<lv_color_t*>(calloc(RADAR_CANVAS_SZ * RADAR_CANVAS_SZ, sizeof(lv_color_t)));
    }
    s_radarCanvas = lv_canvas_create(s_pageRadar);
    lv_canvas_set_buffer(s_radarCanvas, s_radarBuf, RADAR_CANVAS_SZ, RADAR_CANVAS_SZ, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_style_radius(s_radarCanvas, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_clip_corner(s_radarCanvas, true, 0);
    lv_obj_align(s_radarCanvas, LV_ALIGN_CENTER, 0, 4);

    s_radarTopLbl = lv_label_create(s_pageRadar);
    lv_obj_set_style_text_font(s_radarTopLbl, &font_cjk_20, 0);
    lv_obj_set_width(s_radarTopLbl, 210);
    lv_label_set_long_mode(s_radarTopLbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(s_radarTopLbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(s_radarTopLbl, "路线雷达");
    lv_obj_align(s_radarTopLbl, LV_ALIGN_TOP_MID, 0, 44);

    s_radarScaleLbl = lv_label_create(s_pageRadar);
    lv_obj_set_style_text_font(s_radarScaleLbl, &lv_font_montserrat_12, 0);
    lv_label_set_text(s_radarScaleLbl, "300m");
    lv_obj_align(s_radarScaleLbl, LV_ALIGN_CENTER, 76, 86);

    s_radarBottomLbl = lv_label_create(s_pageRadar);
    lv_obj_set_style_text_font(s_radarBottomLbl, &font_cjk_20, 0);
    lv_label_set_text(s_radarBottomLbl, "0 km/h");
    lv_obj_align(s_radarBottomLbl, LV_ALIGN_BOTTOM_MID, 0, -24);

    // ===================== PAGE 3: MOTO TELEMETRY / LEAN =====================
    s_pageTelemetry = createFullPage(s_root);

    // Left lean gauge arc (bottom-left sweep: 180 -> 265 deg)
    s_leanArcLeft = lv_arc_create(s_pageTelemetry);
    lv_obj_set_size(s_leanArcLeft, 332, 332);
    lv_obj_center(s_leanArcLeft);
    lv_arc_set_bg_angles(s_leanArcLeft, 130, 230);
    lv_arc_set_mode(s_leanArcLeft, LV_ARC_MODE_REVERSE);
    lv_arc_set_range(s_leanArcLeft, 0, 55);
    lv_arc_set_value(s_leanArcLeft, 0);
    lv_obj_remove_style(s_leanArcLeft, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(s_leanArcLeft, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(s_leanArcLeft, 14, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_leanArcLeft, 14, LV_PART_INDICATOR);

    // Right lean gauge arc (right sweep: 310 -> 50 deg)
    s_leanArcRight = lv_arc_create(s_pageTelemetry);
    lv_obj_set_size(s_leanArcRight, 332, 332);
    lv_obj_center(s_leanArcRight);
    lv_arc_set_bg_angles(s_leanArcRight, 310, 50);
    lv_arc_set_range(s_leanArcRight, 0, 55);
    lv_arc_set_value(s_leanArcRight, 0);
    lv_obj_remove_style(s_leanArcRight, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(s_leanArcRight, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(s_leanArcRight, 14, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_leanArcRight, 14, LV_PART_INDICATOR);

    s_telSpeedLbl = lv_label_create(s_pageTelemetry);
    lv_obj_set_style_text_font(s_telSpeedLbl, &lv_font_montserrat_48, 0);
    lv_label_set_text(s_telSpeedLbl, "0");
    lv_obj_align(s_telSpeedLbl, LV_ALIGN_CENTER, 0, -48);

    s_telUnitLbl = lv_label_create(s_pageTelemetry);
    lv_obj_set_style_text_font(s_telUnitLbl, &lv_font_montserrat_16, 0);
    lv_label_set_text(s_telUnitLbl, "km/h");
    lv_obj_align(s_telUnitLbl, LV_ALIGN_CENTER, 0, -8);

    s_telLeanLbl = lv_label_create(s_pageTelemetry);
    lv_obj_set_style_text_font(s_telLeanLbl, &lv_font_montserrat_32, 0);
    lv_label_set_text(s_telLeanLbl, "0°");
    lv_obj_align(s_telLeanLbl, LV_ALIGN_CENTER, 0, 36);

    s_telMaxLbl = lv_label_create(s_pageTelemetry);
    lv_obj_set_style_text_font(s_telMaxLbl, &lv_font_montserrat_16, 0);
    lv_label_set_text(s_telMaxLbl, "MAX L 0°  |  R 0°");
    lv_obj_align(s_telMaxLbl, LV_ALIGN_CENTER, 0, 76);

    s_telBatLbl = lv_label_create(s_pageTelemetry);
    lv_obj_set_style_text_font(s_telBatLbl, &lv_font_montserrat_14, 0);
    lv_label_set_text(s_telBatLbl, "BAT 3.90V (80%)");
    lv_obj_align(s_telBatLbl, LV_ALIGN_BOTTOM_MID, 0, -34);

    // ===================== PAGE 4: STANDBY CLOCK =====================
    s_pageClock = createFullPage(s_root);

    s_clockRing = lv_arc_create(s_pageClock);
    lv_obj_set_size(s_clockRing, 336, 336);
    lv_obj_center(s_clockRing);
    lv_arc_set_rotation(s_clockRing, 270);
    lv_arc_set_bg_angles(s_clockRing, 0, 360);
    lv_arc_set_range(s_clockRing, 0, 100);
    lv_arc_set_value(s_clockRing, 80);
    lv_obj_remove_style(s_clockRing, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(s_clockRing, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(s_clockRing, 6, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_clockRing, 6, LV_PART_INDICATOR);

    s_clockTimeLbl = lv_label_create(s_pageClock);
    lv_obj_set_style_text_font(s_clockTimeLbl, &lv_font_montserrat_48, 0);
    lv_label_set_text(s_clockTimeLbl, "--:--");
    lv_obj_align(s_clockTimeLbl, LV_ALIGN_CENTER, 0, -34);

    s_clockDateLbl = lv_label_create(s_pageClock);
    lv_obj_set_style_text_font(s_clockDateLbl, &lv_font_montserrat_18, 0);
    lv_label_set_text(s_clockDateLbl, "MotoPod-185");
    lv_obj_align(s_clockDateLbl, LV_ALIGN_CENTER, 0, 16);

    s_clockBleBadge = lv_obj_create(s_pageClock);
    lv_obj_remove_style_all(s_clockBleBadge);
    lv_obj_set_size(s_clockBleBadge, 196, 36);
    lv_obj_set_style_radius(s_clockBleBadge, 18, 0);
    lv_obj_set_style_bg_opa(s_clockBleBadge, LV_OPA_COVER, 0);
    lv_obj_align(s_clockBleBadge, LV_ALIGN_CENTER, 0, 62);
    s_clockBleLbl = lv_label_create(s_clockBleBadge);
    lv_obj_set_style_text_font(s_clockBleLbl, &font_cjk_20, 0);
    lv_label_set_text(s_clockBleLbl, "蓝牙等待配对");
    lv_obj_center(s_clockBleLbl);

    s_clockHintLbl = lv_label_create(s_pageClock);
    lv_obj_set_style_text_font(s_clockHintLbl, &font_cjk_20, 0);
    lv_label_set_text(s_clockHintLbl, "请打开 iPhone MotoPod");
    lv_obj_align(s_clockHintLbl, LV_ALIGN_BOTTOM_MID, 0, -38);

    // ===================== SHARED TOP STATUS BAR =====================
    s_topBleDot = lv_obj_create(s_root);
    lv_obj_remove_style_all(s_topBleDot);
    lv_obj_set_size(s_topBleDot, 10, 10);
    lv_obj_set_style_radius(s_topBleDot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_topBleDot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_topBleDot, lv_color_hex(0x64748B), 0);
    lv_obj_align(s_topBleDot, LV_ALIGN_TOP_MID, -56, 23);

    s_topTimeLbl = lv_label_create(s_root);
    lv_obj_set_style_text_font(s_topTimeLbl, &lv_font_montserrat_16, 0);
    lv_label_set_text(s_topTimeLbl, "--:--");
    lv_obj_align(s_topTimeLbl, LV_ALIGN_TOP_MID, -6, 18);

    s_topBatLbl = lv_label_create(s_root);
    lv_obj_set_style_text_font(s_topBatLbl, &lv_font_montserrat_14, 0);
    lv_label_set_text(s_topBatLbl, "100%");
    lv_obj_align(s_topBatLbl, LV_ALIGN_TOP_MID, 54, 19);

    // ===================== FLOATING TOAST OVERLAY =====================
    s_toastBox = lv_obj_create(s_root);
    lv_obj_remove_style_all(s_toastBox);
    lv_obj_set_size(s_toastBox, 210, 42);
    lv_obj_set_style_radius(s_toastBox, 21, 0);
    lv_obj_set_style_bg_color(s_toastBox, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_bg_opa(s_toastBox, LV_OPA_90, 0);
    lv_obj_set_style_border_color(s_toastBox, lv_color_hex(0x00E5FF), 0);
    lv_obj_set_style_border_width(s_toastBox, 2, 0);
    lv_obj_align(s_toastBox, LV_ALIGN_CENTER, 0, 96);
    s_toastLbl = lv_label_create(s_toastBox);
    lv_obj_set_style_text_font(s_toastLbl, &font_cjk_20, 0);
    lv_obj_set_style_text_color(s_toastLbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(s_toastLbl);
    lv_obj_add_flag(s_toastBox, LV_OBJ_FLAG_HIDDEN);

    applyThemeColors(true);
    showOnlyPage(4);
}

void uiSetScreenMode(ScreenMode mode) {
    s_requestedMode = mode;
    if (mode != ScreenMode::AutoHud) {
        showOnlyPage(static_cast<uint8_t>(mode));
    }
}

ScreenMode uiGetScreenMode() {
    return s_requestedMode;
}

uint8_t uiGetActivePageIndex() {
    return s_activePage;
}

void uiCyclePage() {
    uint8_t next = (s_activePage % 4) + 1;
    s_requestedMode = static_cast<ScreenMode>(next);
    showOnlyPage(next);
    static const char* kNames[] = {"", "转向导航", "路线雷达", "倾角车速", "待机时钟"};
    uiShowToast(kNames[next], 1200);
}

void uiSetThemeMode(ThemeMode theme) {
    s_themeMode = theme;
}

void uiShowToast(const char* text, uint32_t durationMs) {
    if (!s_toastBox || !s_toastLbl) return;
    lv_label_set_text(s_toastLbl, text);
    lv_obj_clear_flag(s_toastBox, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_toastBox);
    s_toastHideMs = millis() + durationMs;
}

void uiShowShutdownOverlay() {
    lv_obj_t* ov = lv_obj_create(s_root);
    lv_obj_remove_style_all(ov);
    lv_obj_set_size(ov, LCD_WIDTH, LCD_HEIGHT);
    lv_obj_set_style_bg_color(ov, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(ov, LV_OPA_COVER, 0);
    lv_obj_t* lbl = lv_label_create(ov);
    lv_obj_set_style_text_font(lbl, &font_cjk_20, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(lbl, "正在关机...");
    lv_obj_center(lbl);
    lv_refr_now(nullptr);
}

void uiUpdate(
    bool bleConnected,
    const NavState& nav,
    const RoutePolyline& poly,
    const bsp::BatteryStatus& bat,
    const bsp::ImuTelemetry& imu,
    const bsp::DateTime& dt)
{
    const uint32_t now = millis();

    // Auto hide toast
    if (s_toastHideMs != 0 && now >= s_toastHideMs) {
        s_toastHideMs = 0;
        lv_obj_add_flag(s_toastBox, LV_OBJ_FLAG_HIDDEN);
    }

    // Theme resolution
    bool wantDark = true;
    if (s_themeMode == ThemeMode::Day) {
        wantDark = false;
    } else if (s_themeMode == ThemeMode::Dark) {
        wantDark = true;
    } else {
        // Auto: follow nav flag if navigating, else dark cockpit
        if (nav.status != NavStatus::Idle) {
            wantDark = (nav.flags & FLAG_NIGHT_MODE) != 0;
        } else {
            wantDark = true;
        }
    }
    if (wantDark != s_currentDark) {
        applyThemeColors(wantDark);
    }

    const Palette pal = getPalette(s_currentDark);

    // Auto page switching when in AutoHud mode
    const bool navActive = bleConnected && (nav.status == NavStatus::Navigating ||
                                            nav.status == NavStatus::Simulating ||
                                            nav.status == NavStatus::Rerouting ||
                                            nav.status == NavStatus::Arrived ||
                                            nav.status == NavStatus::GpsWeak);
    if (s_requestedMode == ScreenMode::AutoHud) {
        uint8_t target = navActive ? 1 : 4;
        if (target != s_activePage) {
            showOnlyPage(target);
        }
    }

    // Shared top status bar
    lv_obj_set_style_bg_color(s_topBleDot, bleConnected ? pal.accent : lv_color_hex(0x64748B), 0);
    char timeBuf[16];
    if (dt.valid) {
        snprintf(timeBuf, sizeof(timeBuf), "%02u:%02u", dt.hour, dt.minute);
    } else {
        snprintf(timeBuf, sizeof(timeBuf), "--:--");
    }
    lv_label_set_text(s_topTimeLbl, timeBuf);

    char batBuf[16];
    snprintf(batBuf, sizeof(batBuf), "%s%u%%", bat.usbPowered ? "+" : "", bat.percent);
    lv_label_set_text(s_topBatLbl, batBuf);
    lv_obj_set_style_text_color(s_topBatLbl, bat.percent <= 15 ? pal.danger : pal.textSecondary, 0);

    // Progress arc
    lv_arc_set_value(s_progressArc, navActive ? nav.progressPct : 0);

    // ---- Update Active Page Only ----
    if (s_activePage == 1) {
        // HUD Page
        const bool urgent = navActive && (nav.stepRemainDistM > 0 && nav.stepRemainDistM <= 120);
        if (nav.maneuver != s_lastIcon || urgent != s_lastIconUrgent || s_currentDark != s_lastIconDark) {
            s_lastIcon = nav.maneuver;
            s_lastIconUrgent = urgent;
            s_lastIconDark = s_currentDark;
            lv_color_t iconCol = urgent ? pal.warn : pal.accent;
            if (nav.status == NavStatus::Arrived) iconCol = pal.success;
            drawManeuverCanvas(s_maneuverCanvas, MANEUVER_CANVAS_SZ, nav.maneuver, iconCol, pal.bg, pal.textSecondary);
        }

        char distBuf[24];
        if (nav.status == NavStatus::Arrived) {
            snprintf(distBuf, sizeof(distBuf), "到达");
        } else if (navActive) {
            formatDistance(nav.stepRemainDistM, distBuf, sizeof(distBuf));
        } else {
            snprintf(distBuf, sizeof(distBuf), "-- m");
        }
        lv_label_set_text(s_hudDistLbl, distBuf);
        lv_obj_set_style_text_color(s_hudDistLbl, urgent ? pal.warn : pal.textPrimary, 0);

        if (navActive && nav.nextRoadName[0] != '\0') {
            lv_label_set_text(s_hudRoadLbl, nav.nextRoadName);
        } else if (navActive && nav.currRoadName[0] != '\0') {
            lv_label_set_text(s_hudRoadLbl, nav.currRoadName);
        } else if (navActive) {
            lv_label_set_text(s_hudRoadLbl, maneuverShortZh(nav.maneuver));
        } else {
            lv_label_set_text(s_hudRoadLbl, bleConnected ? "已连接 · 等待路线" : "蓝牙等待配对");
        }

        // Status banner vs Lane guidance
        if (nav.status == NavStatus::Rerouting) {
            lv_label_set_text(s_hudLaneLbl, "");
            lv_label_set_text(s_hudStatusBanner, "偏航重算中...");
            lv_obj_set_style_text_color(s_hudStatusBanner, pal.warn, 0);
        } else if (nav.status == NavStatus::GpsWeak) {
            lv_label_set_text(s_hudLaneLbl, "");
            lv_label_set_text(s_hudStatusBanner, "定位信号弱");
            lv_obj_set_style_text_color(s_hudStatusBanner, pal.danger, 0);
        } else if (nav.cameraType != 0 && nav.cameraDistM > 0 && nav.cameraDistM <= 600) {
            char camBuf[48];
            const char* camName = (nav.cameraType == 1 || nav.cameraType == 5) ? "测速" :
                                  (nav.cameraType == 2) ? "红绿灯" : "电子眼";
            snprintf(camBuf, sizeof(camBuf), "%s %um", camName, nav.cameraDistM);
            lv_label_set_text(s_hudLaneLbl, "");
            lv_label_set_text(s_hudStatusBanner, camBuf);
            lv_obj_set_style_text_color(s_hudStatusBanner, pal.danger, 0);
        } else if (nav.laneCount > 0) {
            char laneStr[48] = {0};
            size_t pos = 0;
            for (uint8_t i = 0; i < nav.laneCount && pos + 5 < sizeof(laneStr); ++i) {
                bool rec = (nav.lanes[i] & 0x80U) != 0;
                uint8_t lt = nav.lanes[i] & 0x0FU;
                const char* sym = "↑";
                if (lt == 1) sym = "←";
                else if (lt == 2) sym = "→";
                else if (lt == 3) sym = "↖";
                else if (lt == 4) sym = "↗";
                else if (lt == 5) sym = "↺";
                pos += snprintf(laneStr + pos, sizeof(laneStr) - pos, rec ? "[%s]" : " %s ", sym);
            }
            lv_label_set_text(s_hudStatusBanner, "");
            lv_label_set_text(s_hudLaneLbl, laneStr);
        } else if (nav.status == NavStatus::Simulating) {
            lv_label_set_text(s_hudLaneLbl, "");
            lv_label_set_text(s_hudStatusBanner, "模拟导航");
            lv_obj_set_style_text_color(s_hudStatusBanner, pal.accent, 0);
        } else {
            lv_label_set_text(s_hudLaneLbl, "");
            lv_label_set_text(s_hudStatusBanner, "");
        }

        // Speed limit badge
        if (navActive && nav.speedLimitKmh > 0) {
            char limBuf[8];
            snprintf(limBuf, sizeof(limBuf), "%u", nav.speedLimitKmh);
            lv_label_set_text(s_hudLimitLbl, limBuf);
            lv_obj_clear_flag(s_hudLimitBadge, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_hudLimitBadge, LV_OBJ_FLAG_HIDDEN);
        }

        // Speed & ETA
        const uint16_t kmhInt = (nav.speedKmh10 + 5) / 10;
        const bool overspeed = ((nav.flags & FLAG_OVER_SPEED) != 0) ||
                               (nav.speedLimitKmh > 0 && kmhInt > nav.speedLimitKmh + 3);
        char spdBuf[24];
        snprintf(spdBuf, sizeof(spdBuf), "%u km/h", kmhInt);
        lv_label_set_text(s_hudSpeedLbl, spdBuf);
        lv_obj_set_style_text_color(s_hudSpeedLbl, overspeed ? pal.danger : pal.textPrimary, 0);

        char remDist[20], remEta[20], etaLine[64];
        if (navActive) {
            formatDistance(nav.routeRemainDistM, remDist, sizeof(remDist));
            formatEta(nav.routeRemainTimeS, remEta, sizeof(remEta));
            snprintf(etaLine, sizeof(etaLine), "%s · %s", remDist, remEta);
        } else {
            snprintf(etaLine, sizeof(etaLine), "MotoPod-185");
        }
        lv_label_set_text(s_hudEtaLbl, etaLine);

    } else if (s_activePage == 2) {
        // Radar Page (cap redraw to ~5 Hz)
        if (now - s_lastRadarDrawMs >= 200) {
            s_lastRadarDrawMs = now;
            drawRadarCanvas(s_radarCanvas, RADAR_CANVAS_SZ, poly, nav.headingDeg, s_currentDark);
        }
        char topLine[80];
        if (navActive) {
            char dBuf[20];
            formatDistance(nav.stepRemainDistM, dBuf, sizeof(dBuf));
            snprintf(topLine, sizeof(topLine), "%s %s", maneuverShortZh(nav.maneuver), dBuf);
        } else {
            snprintf(topLine, sizeof(topLine), "等待路线轨迹");
        }
        lv_label_set_text(s_radarTopLbl, topLine);

        char scBuf[16];
        snprintf(scBuf, sizeof(scBuf), "%um", poly.scaleMeters);
        lv_label_set_text(s_radarScaleLbl, scBuf);

        char botLine[48];
        char etaBuf[20];
        formatEta(nav.routeRemainTimeS, etaBuf, sizeof(etaBuf));
        if (navActive) {
            snprintf(botLine, sizeof(botLine), "%u km/h · %s", (nav.speedKmh10 + 5) / 10, etaBuf);
        } else {
            snprintf(botLine, sizeof(botLine), "%u km/h", (nav.speedKmh10 + 5) / 10);
        }
        lv_label_set_text(s_radarBottomLbl, botLine);

    } else if (s_activePage == 3) {
        // Telemetry / Lean Angle Page
        char spd[12];
        snprintf(spd, sizeof(spd), "%u", (nav.speedKmh10 + 5) / 10);
        lv_label_set_text(s_telSpeedLbl, spd);

        const float lean = imu.leanAngleDeg;
        const int absLean = static_cast<int>(fabsf(lean) + 0.5f);
        const int clamped = absLean > 55 ? 55 : absLean;

        lv_color_t leanCol = (absLean >= 38) ? pal.danger : (absLean >= 25 ? pal.warn : pal.accent);
        lv_obj_set_style_arc_color(s_leanArcLeft, leanCol, LV_PART_INDICATOR);
        lv_obj_set_style_arc_color(s_leanArcRight, leanCol, LV_PART_INDICATOR);

        lv_arc_set_value(s_leanArcLeft, lean < -1.0f ? clamped : 0);
        lv_arc_set_value(s_leanArcRight, lean > 1.0f ? clamped : 0);

        char leanBuf[24];
        if (!imu.ready) {
            snprintf(leanBuf, sizeof(leanBuf), "IMU --");
        } else if (absLean < 2) {
            snprintf(leanBuf, sizeof(leanBuf), "0°");
        } else {
            snprintf(leanBuf, sizeof(leanBuf), "%c %d°", lean < 0 ? 'L' : 'R', absLean);
        }
        lv_label_set_text(s_telLeanLbl, leanBuf);
        lv_obj_set_style_text_color(s_telLeanLbl, leanCol, 0);

        char maxBuf[40];
        snprintf(maxBuf, sizeof(maxBuf), "MAX L %d°  |  R %d°",
                 static_cast<int>(imu.maxLeftLeanDeg + 0.5f),
                 static_cast<int>(imu.maxRightLeanDeg + 0.5f));
        lv_label_set_text(s_telMaxLbl, maxBuf);

        char bLine[36];
        snprintf(bLine, sizeof(bLine), "BAT %.2fV (%u%%)", bat.millivolts / 1000.0f, bat.percent);
        lv_label_set_text(s_telBatLbl, bLine);

    } else {
        // Standby Clock Page
        lv_arc_set_value(s_clockRing, bat.percent);
        lv_label_set_text(s_clockTimeLbl, timeBuf);

        char dateBuf[32];
        if (dt.valid) {
            snprintf(dateBuf, sizeof(dateBuf), "%04u-%02u-%02u", dt.year, dt.month, dt.day);
        } else {
            snprintf(dateBuf, sizeof(dateBuf), "MotoPod-185 v%u.%u", FW_VERSION_MAJOR, FW_VERSION_MINOR);
        }
        lv_label_set_text(s_clockDateLbl, dateBuf);

        lv_label_set_text(s_clockBleLbl, bleConnected ? "蓝牙已连接" : "蓝牙等待配对");
        lv_obj_set_style_text_color(s_clockBleLbl, bleConnected ? pal.success : pal.warn, 0);
        lv_label_set_text(s_clockHintLbl, bleConnected ? "短按按键切换仪表" : "打开 MotoPod App");
    }
}

}  // namespace motopod
