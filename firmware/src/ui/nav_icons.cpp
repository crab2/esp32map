#include "nav_icons.h"
#include <math.h>
#include <stdio.h>

namespace motopod {

static void drawThickLine(lv_obj_t* canvas, int x0, int y0, int x1, int y1, int width, lv_color_t color) {
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = color;
    dsc.width = width;
    dsc.round_start = 1;
    dsc.round_end = 1;
    lv_point_t pts[2] = {{static_cast<lv_coord_t>(x0), static_cast<lv_coord_t>(y0)},
                         {static_cast<lv_coord_t>(x1), static_cast<lv_coord_t>(y1)}};
    lv_canvas_draw_line(canvas, pts, 2, &dsc);
}

static void drawArrowHead(lv_obj_t* canvas, int tipX, int tipY, float angleRad, int len, lv_color_t color) {
    const float spread = 0.52f;  // ~30 deg half-angle
    lv_point_t tri[3];
    tri[0] = {static_cast<lv_coord_t>(tipX), static_cast<lv_coord_t>(tipY)};
    tri[1] = {static_cast<lv_coord_t>(tipX - cosf(angleRad - spread) * len),
              static_cast<lv_coord_t>(tipY - sinf(angleRad - spread) * len)};
    tri[2] = {static_cast<lv_coord_t>(tipX - cosf(angleRad + spread) * len),
              static_cast<lv_coord_t>(tipY - sinf(angleRad + spread) * len)};

    lv_draw_rect_dsc_t fillDsc;
    lv_draw_rect_dsc_init(&fillDsc);
    fillDsc.bg_color = color;
    fillDsc.bg_opa = LV_OPA_COVER;
    fillDsc.border_width = 0;
    lv_canvas_draw_polygon(canvas, tri, 3, &fillDsc);
}

static void drawFilledCircle(lv_obj_t* canvas, int cx, int cy, int r, lv_color_t color) {
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = color;
    dsc.bg_opa = LV_OPA_COVER;
    dsc.radius = LV_RADIUS_CIRCLE;
    lv_canvas_draw_rect(canvas, cx - r, cy - r, r * 2, r * 2, &dsc);
}

static void drawRing(lv_obj_t* canvas, int cx, int cy, int r, int width, lv_color_t color) {
    lv_draw_arc_dsc_t dsc;
    lv_draw_arc_dsc_init(&dsc);
    dsc.color = color;
    dsc.width = width;
    dsc.rounded = 1;
    lv_canvas_draw_arc(canvas, cx, cy, r, 0, 360, &dsc);
}

void drawManeuverCanvas(lv_obj_t* canvas, uint16_t size, ManeuverIcon icon, lv_color_t fg, lv_color_t bg, lv_color_t muted) {
    lv_canvas_fill_bg(canvas, bg, LV_OPA_COVER);
    const int cx = size / 2;
    const int cy = size / 2;
    const int w = size / 8;         // ~11px thick stem on 88px canvas
    const int head = size / 3;      // ~29px arrowhead
    const int bot = size - 10;
    const int top = 12;

    switch (icon) {
        case ManeuverIcon::Straight:
        case ManeuverIcon::None:
            drawThickLine(canvas, cx, bot, cx, top + 14, w, fg);
            drawArrowHead(canvas, cx, top, -1.5708f, head, fg);
            break;

        case ManeuverIcon::TurnLeft:
            drawThickLine(canvas, cx + 10, bot, cx + 10, cy - 2, w, fg);
            drawThickLine(canvas, cx + 10, cy - 2, top + 14, cy - 2, w, fg);
            drawArrowHead(canvas, top, cy - 2, 3.14159f, head, fg);
            break;

        case ManeuverIcon::TurnRight:
            drawThickLine(canvas, cx - 10, bot, cx - 10, cy - 2, w, fg);
            drawThickLine(canvas, cx - 10, cy - 2, size - top - 14, cy - 2, w, fg);
            drawArrowHead(canvas, size - top, cy - 2, 0.0f, head, fg);
            break;

        case ManeuverIcon::SlightLeft:
            drawThickLine(canvas, cx + 8, bot, cx + 8, cy + 8, w, fg);
            drawThickLine(canvas, cx + 8, cy + 8, top + 14, top + 16, w, fg);
            drawArrowHead(canvas, top + 4, top + 6, -2.356f, head, fg);
            break;

        case ManeuverIcon::SlightRight:
            drawThickLine(canvas, cx - 8, bot, cx - 8, cy + 8, w, fg);
            drawThickLine(canvas, cx - 8, cy + 8, size - top - 14, top + 16, w, fg);
            drawArrowHead(canvas, size - top - 4, top + 6, -0.785f, head, fg);
            break;

        case ManeuverIcon::SharpLeft:
            drawThickLine(canvas, cx + 14, bot, cx + 14, top + 18, w, fg);
            drawThickLine(canvas, cx + 14, top + 18, top + 14, cy + 12, w, fg);
            drawArrowHead(canvas, top + 4, cy + 20, 2.356f, head, fg);
            break;

        case ManeuverIcon::SharpRight:
            drawThickLine(canvas, cx - 14, bot, cx - 14, top + 18, w, fg);
            drawThickLine(canvas, cx - 14, top + 18, size - top - 14, cy + 12, w, fg);
            drawArrowHead(canvas, size - top - 4, cy + 20, 0.785f, head, fg);
            break;

        case ManeuverIcon::UTurnLeft: {
            drawThickLine(canvas, cx + 16, bot, cx + 16, cy - 6, w, fg);
            lv_draw_arc_dsc_t arc;
            lv_draw_arc_dsc_init(&arc);
            arc.color = fg;
            arc.width = w;
            arc.rounded = 1;
            lv_canvas_draw_arc(canvas, cx, cy - 6, 16, 180, 360, &arc);
            drawThickLine(canvas, cx - 16, cy - 6, cx - 16, bot - 18, w, fg);
            drawArrowHead(canvas, cx - 16, bot - 4, 1.5708f, head - 3, fg);
            break;
        }

        case ManeuverIcon::UTurnRight: {
            drawThickLine(canvas, cx - 16, bot, cx - 16, cy - 6, w, fg);
            lv_draw_arc_dsc_t arc;
            lv_draw_arc_dsc_init(&arc);
            arc.color = fg;
            arc.width = w;
            arc.rounded = 1;
            lv_canvas_draw_arc(canvas, cx, cy - 6, 16, 180, 360, &arc);
            drawThickLine(canvas, cx + 16, cy - 6, cx + 16, bot - 18, w, fg);
            drawArrowHead(canvas, cx + 16, bot - 4, 1.5708f, head - 3, fg);
            break;
        }

        case ManeuverIcon::RoundaboutEnter:
        case ManeuverIcon::RoundaboutExit: {
            drawRing(canvas, cx, cy, 18, 7, muted);
            lv_draw_arc_dsc_t arc;
            lv_draw_arc_dsc_init(&arc);
            arc.color = fg;
            arc.width = 9;
            arc.rounded = 1;
            lv_canvas_draw_arc(canvas, cx, cy, 18, 250, 90, &arc);
            drawThickLine(canvas, cx, bot, cx, cy + 18, 9, fg);
            if (icon == ManeuverIcon::RoundaboutExit) {
                drawThickLine(canvas, cx + 14, cy - 12, size - 14, 16, 9, fg);
                drawArrowHead(canvas, size - 8, 10, -0.785f, head - 4, fg);
            } else {
                drawArrowHead(canvas, cx + 18, cy - 18, -0.45f, head - 6, fg);
            }
            break;
        }

        case ManeuverIcon::MergeLeft:
            drawThickLine(canvas, cx - 14, bot, cx - 14, top + 14, 7, muted);
            drawThickLine(canvas, cx + 16, bot, cx + 16, cy + 8, w, fg);
            drawThickLine(canvas, cx + 16, cy + 8, cx - 8, top + 20, w, fg);
            drawArrowHead(canvas, cx - 12, top + 4, -1.9f, head - 2, fg);
            break;

        case ManeuverIcon::MergeRight:
            drawThickLine(canvas, cx + 14, bot, cx + 14, top + 14, 7, muted);
            drawThickLine(canvas, cx - 16, bot, cx - 16, cy + 8, w, fg);
            drawThickLine(canvas, cx - 16, cy + 8, cx + 8, top + 20, w, fg);
            drawArrowHead(canvas, cx + 12, top + 4, -1.24f, head - 2, fg);
            break;

        case ManeuverIcon::Tunnel: {
            lv_draw_arc_dsc_t arch;
            lv_draw_arc_dsc_init(&arch);
            arch.color = muted;
            arch.width = 7;
            lv_canvas_draw_arc(canvas, cx, cy + 6, 28, 180, 360, &arch);
            drawThickLine(canvas, cx - 28, cy + 6, cx - 28, bot - 4, 7, muted);
            drawThickLine(canvas, cx + 28, cy + 6, cx + 28, bot - 4, 7, muted);
            drawThickLine(canvas, cx, bot - 4, cx, cy - 2, 9, fg);
            drawArrowHead(canvas, cx, cy - 14, -1.5708f, head - 6, fg);
            break;
        }

        case ManeuverIcon::TollGate:
        case ManeuverIcon::ServiceArea:
            drawRing(canvas, cx, cy, 24, 7, fg);
            drawThickLine(canvas, cx - 14, cy, cx + 14, cy, 7, fg);
            if (icon == ManeuverIcon::ServiceArea) {
                drawThickLine(canvas, cx, cy - 14, cx, cy + 14, 7, fg);
            }
            break;

        case ManeuverIcon::Waypoint:
            drawRing(canvas, cx, cy, 22, 8, fg);
            drawFilledCircle(canvas, cx, cy, 9, fg);
            break;

        case ManeuverIcon::Destination: {
            // Bold location pin
            drawFilledCircle(canvas, cx, cy - 10, 20, fg);
            lv_point_t pin[3] = {
                {static_cast<lv_coord_t>(cx - 17), static_cast<lv_coord_t>(cy - 2)},
                {static_cast<lv_coord_t>(cx + 17), static_cast<lv_coord_t>(cy - 2)},
                {static_cast<lv_coord_t>(cx),      static_cast<lv_coord_t>(bot - 4)},
            };
            lv_draw_rect_dsc_t pd;
            lv_draw_rect_dsc_init(&pd);
            pd.bg_color = fg;
            pd.bg_opa = LV_OPA_COVER;
            lv_canvas_draw_polygon(canvas, pin, 3, &pd);
            drawFilledCircle(canvas, cx, cy - 10, 8, bg);
            break;
        }
    }
}

void drawRadarCanvas(
    lv_obj_t* canvas,
    uint16_t size,
    const RoutePolyline& poly,
    uint16_t headingDeg,
    bool darkTheme)
{
    const lv_color_t bg       = darkTheme ? lv_color_hex(0x060B14) : lv_color_hex(0xEFF4FA);
    const lv_color_t ringCol  = darkTheme ? lv_color_hex(0x16263D) : lv_color_hex(0xCBD7E6);
    const lv_color_t gridCol  = darkTheme ? lv_color_hex(0x101C2E) : lv_color_hex(0xD8E2EE);
    const lv_color_t routeOut = darkTheme ? lv_color_hex(0x004D66) : lv_color_hex(0x003D82);
    const lv_color_t routeIn  = darkTheme ? lv_color_hex(0x00E5FF) : lv_color_hex(0x007AFF);
    const lv_color_t turnCol  = lv_color_hex(0xFFB300);
    const lv_color_t bikeCol  = darkTheme ? lv_color_hex(0xFFFFFF) : lv_color_hex(0x0A1220);
    const lv_color_t northCol = lv_color_hex(0xFF4757);

    lv_canvas_fill_bg(canvas, bg, LV_OPA_COVER);

    const int cx = size / 2;
    const int cy = (size * 58) / 100;  // Rider slightly below center for greater look-ahead
    const int outerR = (size / 2) - 4;
    const int innerR = outerR / 2;

    // Range rings & axis lines
    drawRing(canvas, cx, size / 2, outerR, 2, ringCol);
    drawRing(canvas, cx, cy, innerR, 1, gridCol);
    drawThickLine(canvas, cx, 10, cx, size - 10, 1, gridCol);
    drawThickLine(canvas, 10, cy, size - 10, cy, 1, gridCol);

    // North compass beacon on outer radar ring (heading-up => North at -headingDeg)
    const float northRad = (-static_cast<float>(headingDeg) - 90.0f) * 0.01745329f;
    const int nx = cx + static_cast<int>(cosf(northRad) * (outerR - 6));
    const int ny = (size / 2) + static_cast<int>(sinf(northRad) * (outerR - 6));
    drawFilledCircle(canvas, nx, ny, 5, northCol);

    // Route polyline projection: dx, dy in [-120, +120] -> canvas pixel space
    const float pxScale = static_cast<float>(outerR - 14) / 120.0f;

    if (poly.pointCount >= 2) {
        // First pass: dark outer casing for outdoor legibility
        for (uint8_t i = 0; i + 1 < poly.pointCount; ++i) {
            int x0 = cx + static_cast<int>(poly.points[i].dx * pxScale);
            int y0 = cy - static_cast<int>(poly.points[i].dy * pxScale);
            int x1 = cx + static_cast<int>(poly.points[i + 1].dx * pxScale);
            int y1 = cy - static_cast<int>(poly.points[i + 1].dy * pxScale);
            drawThickLine(canvas, x0, y0, x1, y1, 10, routeOut);
        }
        // Second pass: bright core ribbon
        for (uint8_t i = 0; i + 1 < poly.pointCount; ++i) {
            int x0 = cx + static_cast<int>(poly.points[i].dx * pxScale);
            int y0 = cy - static_cast<int>(poly.points[i].dy * pxScale);
            int x1 = cx + static_cast<int>(poly.points[i + 1].dx * pxScale);
            int y1 = cy - static_cast<int>(poly.points[i + 1].dy * pxScale);
            drawThickLine(canvas, x0, y0, x1, y1, 6, routeIn);
        }

        // Next turn vertex pulsing amber beacon
        if (poly.turnPointIdx < poly.pointCount) {
            int tx = cx + static_cast<int>(poly.points[poly.turnPointIdx].dx * pxScale);
            int ty = cy - static_cast<int>(poly.points[poly.turnPointIdx].dy * pxScale);
            drawFilledCircle(canvas, tx, ty, 8, turnCol);
            drawFilledCircle(canvas, tx, ty, 3, bg);
        }
    }

    // Rider heading chevron at (cx, cy)
    lv_point_t bike[3] = {
        {static_cast<lv_coord_t>(cx),      static_cast<lv_coord_t>(cy - 13)},
        {static_cast<lv_coord_t>(cx - 10), static_cast<lv_coord_t>(cy + 10)},
        {static_cast<lv_coord_t>(cx + 10), static_cast<lv_coord_t>(cy + 10)},
    };
    lv_draw_rect_dsc_t bikeDsc;
    lv_draw_rect_dsc_init(&bikeDsc);
    bikeDsc.bg_color = bikeCol;
    bikeDsc.bg_opa = LV_OPA_COVER;
    lv_canvas_draw_polygon(canvas, bike, 3, &bikeDsc);
    drawFilledCircle(canvas, cx, cy + 3, 3, routeIn);
}

}  // namespace motopod
