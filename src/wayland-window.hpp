#pragma once

#include <gtkmm/box.h>
#include <gtkmm/button.h>
#include <gtkmm/window.h>
#include <gtkmm/gesturedrag.h>
#include <gtkmm/headerbar.h>
#include <vector>
#include <wayfire-shell-unstable-v2-client-protocol.h>
#include <virtual-keyboard-unstable-v1-client-protocol.h>
#include <input-method-unstable-v2-client-protocol.h>

#define OSK_SPACING 8
static constexpr int32_t ANCHOR_PINNED_BOTTOM = -2;

namespace wf
{
class WaylandDisplay
{
    WaylandDisplay();

  public:
    static WaylandDisplay& get();

    zwf_shell_manager_v2 *zwf_manager = nullptr;
    zwp_virtual_keyboard_manager_v1 *vk_manager = nullptr;
    zwp_input_method_manager_v2 *im_manager     = nullptr;
};

class WaylandWindow : public Gtk::Window
{
    std::vector<sigc::connection> signals;
    zwf_surface_v2 *wf_surface = nullptr;

    Gtk::Widget *current_widget = nullptr;
    Gtk::Button close_button;
    Gtk::Button top_button;
    Gtk::Button bottom_button;


    Gtk::Box headerbar_box;
    Gtk::Box layout_box;

    int32_t check_anchor(std::string anchor);
    void init(int width, int height, std::string anchor);
    void init_headerbar(int headerbar_size);

  public:
    WaylandWindow(int width, int height, std::string anchor, int headerbar_size);
    ~WaylandWindow();
    void set_widget(Gtk::Widget& w);
};
}
