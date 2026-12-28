#pragma once
#include "gui/Assets.hpp"

namespace Ink {
constexpr uint32_t black = 0x000000, white = 0xFFFFFF, mint = 0x55FFAA,
                   sun = 0xFFAA00, coral = 0xFF5555, gray = 0xAAAAAA,
                   line = 0x555555, forest = 0x005555;
}

// The whole watch face is one LVGL object. Each drawing command copies its
// arguments, so the service can replace its snapshot between frames.
class Face {
    lv_layer_t* layer;
public:
    explicit Face(lv_layer_t* l) : layer(l) {}
    void text(int x, int y, const lv_font_t& font, const char* str,
              uint32_t rgb = Ink::white, int tracking = 0) const;
    void bar(int x, int y, int w, int h, int radius, uint32_t rgb) const;
    void dot(int x, int y, int r, uint32_t color) const {
        bar(x,y,r*2,r*2,r,color);
    }
    void line(int x1, int y1, int x2, int y2, int w, uint32_t rgb) const;
    void arc(int first, int last, uint32_t rgb) const;
    void edges(bool left, uint32_t top, uint32_t bottom) const;
    void logo(int x, int y) const;
    void person(int x, int y, bool running) const;
    void pill(int y, int w, const char* title, uint32_t rgb) const;
};
