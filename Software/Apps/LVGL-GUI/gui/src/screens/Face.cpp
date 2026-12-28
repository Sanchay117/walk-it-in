#include "gui/screens/Face.hpp"
using namespace Ink;

void Face::text(int x, int y, const lv_font_t& font, const char* str,
                uint32_t rgb, int tracking) const
{
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.font = &font;
    d.color = lv_color_hex(rgb);
    d.text = str;
    d.text_local = 1;
    d.align = LV_TEXT_ALIGN_CENTER;
    d.letter_space = tracking;
    const int top = y - font.line_height/2;
    lv_area_t a{x-120, top, x+119, top+font.line_height-1};
    lv_draw_label(layer, &d, &a);
}

void Face::bar(int x, int y, int w, int h, int r, uint32_t rgb) const
{
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_color_hex(rgb);
    d.radius = r;
    const int left = x - w/2, top = y - h/2;
    lv_area_t a{left, top, left+w-1, top+h-1};
    lv_draw_rect(layer, &d, &a);
}

void Face::line(int x1, int y1, int x2, int y2, int w, uint32_t rgb) const
{
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.p1.x = x1;
    d.p1.y = y1;
    d.p2.x = x2;
    d.p2.y = y2;
    d.width = w;
    d.round_start = d.round_end = 1;
    d.color = lv_color_hex(rgb);
    lv_draw_line(layer, &d);
}

void Face::arc(int first, int last, uint32_t rgb) const
{
    lv_draw_arc_dsc_t d;
    lv_draw_arc_dsc_init(&d);
    d.center.x = d.center.y = 120;
    d.radius = 118;
    d.width = 4;
    d.rounded = 1;
    d.start_angle = first;
    d.end_angle = last;
    d.color = lv_color_hex(rgb);
    lv_draw_arc(layer, &d);
}

void Face::edges(bool left, uint32_t top, uint32_t bottom) const
{
    if (left) {
        arc(201,216,Ink::line);
        arc(144,159,Ink::line);
    }
    if (top) arc(324,339,top);
    if (bottom) arc(21,36,bottom);
}

void Face::logo(int x, int y) const
{
    dot(x+10,y-4,8,sun);
    line(x-27,y+9,x-8,y-9,8,black);
    line(x-8,y-9,x+9,y+9,8,black);
    line(x-27,y+9,x-8,y-9,4,mint);
    line(x-8,y-9,x+9,y+9,4,mint);
    line(x+9,y+9,x+25,y-4,4,mint);
    line(x-14,y+9,x-8,y+3,4,white);
}

void Face::person(int x, int y, bool run) const
{
    const auto color = run ? sun : mint;
    const int lean = run ? 6 : 3;
    dot(x+lean+1,y-11,3,color);
    auto stroke = [&](int a, int b, int c, int d) {
        line(x+a,y+b,x+c,y+d,3,color);
    };
    stroke(lean,-5,-2,3);
    stroke(lean,-5,lean-7,-6);
    stroke(lean-7,-6,lean-12,-1);
    stroke(lean,-5,lean+3,0);
    stroke(lean+3,0,lean+9,run ? -3 : 0);
    stroke(-2,3,5,run ? 4 : 7);
    stroke(5,run ? 4 : 7,run ? 3 : 6,13);
    stroke(-2,3,-6,10);
    stroke(-6,10,run ? -14 : -9,run ? 8 : 13);
}

void Face::pill(int y, int w, const char* title, uint32_t rgb) const
{
    bar(120,y,w,34,17,rgb);
    text(120,y,poppins_semibold_20,title,black);
}
