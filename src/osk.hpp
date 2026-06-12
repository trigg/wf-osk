#pragma once

#include <string>
#include <memory>

#include <gtkmm.h>
#include "sigc++/connection.h"
#include "virtual-keyboard.hpp"
#include "wayland-window.hpp"
#include <xkbcommon/xkbcommon.h>


namespace wf
{
namespace osk
{
extern int spacing;

class Keyboard
{
    void init_layouts();

    std::vector<sigc::connection> signals;

    std::unique_ptr<WaylandWindow> window;
    std::unique_ptr<VirtualKeyboardDevice> vk = nullptr;
    Keyboard();

    Gtk::Box *m_current_layout = nullptr;
    Gtk::Box box;
    std::map<uint32_t, Gtk::Button*> m_instantiated_keys;
    std::string m_active_layout_path;
    static std::unique_ptr<Keyboard> instance;
    void refresh_labels_from_xkb();

    std::string layout_name = "iso";

    std::string get_keycap_symbol(const xkb_keysym_t *sym);

  public:
    static void bind_key(struct xkb_keymap *keymap, xkb_keycode_t kc, void *user_data);
    bool bind_toggle_modifier(Gtk::Button *button, std::string name);
    static void create();
    static Keyboard& get();
    Glib::RefPtr<Gtk::Builder> builder;

    void handle_action(uint32_t action);
    VirtualKeyboardDevice& get_device();
    Gtk::Window& get_window();
    ~Keyboard();

    void activate();
    void deactivate();
};
}
}
