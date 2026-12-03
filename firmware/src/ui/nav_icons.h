#pragma once

#include <lvgl.h>
#include "../ble/nav_types.h"

namespace motopod {

// Draw crisp vector navigation maneuver graphic onto an RGB565 LVGL canvas (size x size)
void drawManeuverCanvas(lv_obj_t* canvas, uint16_t size, ManeuverIcon icon, lv_color_t fg, lv_color_t bg, lv_color_t muted);

// Draw circular heading-up vector route radar onto an RGB565 LVGL canvas (size x size)
void drawRadarCanvas(
    lv_obj_t* canvas,
    uint16_t size,
    const RoutePolyline& poly,
    uint16_t headingDeg,
    bool darkTheme);

}  // namespace motopod
