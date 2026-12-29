#pragma once
#include "gui/model/ModelListener.hpp"
#include "lvgl.h"

class Model;
class Face;

class MainScreen final : public ModelListener {
public:
    explicit MainScreen(Model&);
    lv_obj_t* root() const { return panel; }
    void update(const Walk::View&, Walk::Notice) override;
    void progress(const Walk::Progress&) override;

private:
    enum class Page { Main, Guide, Menu, Edit, End, Week, History, Connect };
    Walk::Progress log{};
    int cursor = 0;
    Model& model;
    lv_obj_t* panel;
    Page page = Page::Main;
    Walk::View v{};
    Walk::Preferences edit{};
    Walk::Notice notice = Walk::Notice::None;
    bool synced = false;
    int target = 0, item = 0, tab = 0;
    uint32_t shown = 0, pressed = 0;
    int held = 0;

    void key(uint8_t);
    void adjust(int dir);
    void draw(Face&) const;
    void ready(Face&) const;
    void guide(Face&) const;
    void options(Face&) const;
    void live(Face&) const;
    void finish(Face&) const;
    void week(Face&) const;
    void history(Face&) const;
    void route(Face&) const;
    void details(Face&) const;
    void plan(Face&) const;
    void warning(Face&) const;
};
