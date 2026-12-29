#pragma once
#include "row.h"
#include <lvgl/lvgl.h>
#include <cstring>

// LVGL 7 display adapter for PineTime. Bind the frame to a 240x240 object
// at (0,0) and keep it alive until the object is deleted. All frame updates
// happen on the display task. No driver calls or frame allocation here.
namespace BloodTime {
  static_assert(LV_COLOR_DEPTH == 16 && LV_COLOR_16_SWAP && sizeof(lv_color_t) == 2);
  extern "C" const uint8_t bloodtime_atlas_data[36500];

  struct Frame {
    uint32_t seconds = 0, date = 0, now = 0, start = 0, status = 0, ms = 0;
    int32_t temperature = 0;
    uint8_t title[32] {};
    size_t length = 0;
  };

  inline lv_design_res_t Draw(lv_obj_t* obj, const lv_area_t* clip, lv_design_mode_t mode) {
    if (mode == LV_DESIGN_COVER_CHK) return LV_DESIGN_RES_COVER;
    if (mode != LV_DESIGN_DRAW_MAIN) return LV_DESIGN_RES_OK;
    auto* buf = lv_disp_get_buf(lv_obj_get_disp(obj));
    auto& f = *static_cast<const Frame*>(lv_obj_get_user_data(obj));
    lv_area_t area;
    if (!_lv_area_intersect(&area, &buf->area, clip)) return LV_DESIGN_RES_OK;
    const auto stride = lv_area_get_width(&buf->area);
    const auto width = lv_area_get_width(&area);
    uint8_t scratch[19];
    for (int y = area.y1; y <= area.y2; ++y) {
      const int offset = (y - buf->area.y1) * stride + area.x1 - buf->area.x1;
      auto* out = static_cast<uint16_t*>(buf->buf_act) + offset;
      if (!bloodtime_row(out, width, bloodtime_atlas_data, sizeof bloodtime_atlas_data,
                         f.title, f.length, scratch, sizeof scratch, y * 256 + area.x1,
                         f.seconds, f.date, f.now, f.start, f.status, f.ms, f.temperature))
        std::memset(out, 0, width * sizeof(*out));
    }
    return LV_DESIGN_RES_OK;
  }

  inline void Update(lv_obj_t* obj, Frame& prev, const Frame& next) {
    // Redraw static content on input changes. Between them, send only the
    // liquid band and, when charging, the four-row battery indicator.
    const bool full = prev.seconds / 60 != next.seconds / 60 || prev.date != next.date ||
                      prev.status != next.status || prev.start != next.start ||
                      prev.temperature != next.temperature || prev.length != next.length ||
                      std::memcmp(prev.title, next.title, sizeof prev.title) != 0;
    const bool agenda = next.start && prev.now != next.now;
    prev = next;
    if (full) {
      lv_obj_invalidate(obj);
      return;
    }
    const lv_area_t drops {0, 54, 239, 149};
    const lv_area_t battery {0, 0, 239, 3};
    const lv_area_t event {0, 197, 239, 210};
    lv_obj_invalidate_area(obj, &drops);
    if (next.status & 256) lv_obj_invalidate_area(obj, &battery);
    if (agenda) lv_obj_invalidate_area(obj, &event);
  }
}
