#include "gtk/gtk.h"
#include "gtkmm/cssprovider.h"
#include "gtkmm/gesture.h"
#include "gtkmm/gestureclick.h"
#include "gtkmm/stylecontext.h"
#include "osk.hpp"
#include <cstdint>
#include <getopt.h>
#include <iostream>
#include <linux/input-event-codes.h>

#include "util/clara.hpp"
#include <xkbcommon/xkbcommon-names.h>
#include <xkbcommon/xkbcommon.h>

#define ABC_TOGGLE 0x12345678
#define NUM_TOGGLE 0x87654321

#define IS_COMMAND(x) ((x) == ABC_TOGGLE || (x) == NUM_TOGGLE)

#define USE_SHIFT  0x10000000

namespace wf
{
namespace osk
{
int spacing = OSK_SPACING;
int default_width  = 800;
int default_height = 400;
int headerbar_size = 60;

std::string anchor = "bottom";

std::string Keyboard::get_keycap_symbol(const xkb_keysym_t *sym)
{
    switch (*sym)
    {
      case XKB_KEY_Left:
        return "←";

      case XKB_KEY_Right:
        return "→";

      case XKB_KEY_Up:
        return "↑";

      case XKB_KEY_Down:
        return "↓";

      case XKB_KEY_BackSpace:
        return "⌫";

      case XKB_KEY_Delete:
        return "⌦";

      case XKB_KEY_Return:
        return "↵";

      case XKB_KEY_Tab:
        return "⇥";

      case XKB_KEY_Shift_L:
      case XKB_KEY_Shift_R:
        return "⇧";

      case XKB_KEY_Control_L:
      case XKB_KEY_Control_R:
        return "⌃";

      case XKB_KEY_Alt_L:
      case XKB_KEY_Alt_R:
        return "⌥";

      case XKB_KEY_Caps_Lock:
        return "⇪";

      case XKB_KEY_Super_L:
      case XKB_KEY_Super_R:
        return "⌘";

      case XKB_KEY_Escape:
        return "ESC";

      case XKB_KEY_space:
        return "␣";

      default:
        return "";
    }
}

void Keyboard::bind_key(struct xkb_keymap *keymap, xkb_keycode_t kc, void *user_data)
{
    if (kc < 8)
    {
        return;
    }

    Keyboard *instance = static_cast<Keyboard*>(user_data);
    const char *name   = xkb_keymap_key_get_name(keymap, kc);
    if (!name)
    {
        return;
    }

    std::string target_id = "key_";
    target_id += name;
    if (instance->builder->get_object(target_id) != nullptr)
    {
        auto button = instance->builder->get_widget<Gtk::Button>(target_id);

        auto update_label = [=] ()
        {
            struct xkb_state *temp_state = xkb_state_new(keymap);
            if (!temp_state)
            {
                return;
            }

            auto depressed  = instance->vk->get_depressed_modifiers();
            auto layout_idx = instance->vk->get_current_layout();

            xkb_state_update_mask(
                temp_state,
                depressed,
                0,
                0,
                0,
                0,
                0);
            xkb_layout_index_t num_layouts = xkb_keymap_num_layouts(keymap);
            if (layout_idx >= num_layouts)
            {
                std::cerr << "Invalid layout idx " << layout_idx << " : Max " << num_layouts << std::endl;
                return;
            }

            xkb_level_index_t level = xkb_state_key_get_level(temp_state, kc, layout_idx);
            if (level == XKB_LEVEL_INVALID)
            {
                return;
            }

            const char *layout_name = xkb_keymap_layout_get_name(keymap, layout_idx);

            const xkb_keysym_t *syms;
            int num_syms = xkb_keymap_key_get_syms_by_level(keymap, kc,
                layout_idx, level, &syms);
            if (num_syms > 0)
            {
                auto symbol = instance->get_keycap_symbol(syms);

                if (!symbol.empty())
                {
                    if (symbol.compare("␣") == 0)
                    {
                        /* TODO Option*/
                        const char *layout_name = xkb_keymap_layout_get_name(keymap, layout_idx);
                        button->set_label(symbol + " (" + layout_name + ")");
                    } else
                    {
                        button->set_label(symbol);
                    }

                    return;
                }
            }

            char buffer[7];

            int bytes_written = xkb_keysym_to_utf8(*syms, buffer, sizeof(buffer));

            if (bytes_written > 0)
            {
                std::string label = std::string(buffer, bytes_written);
                button->set_label(label);
            }
        };
        /* Set a label and update every state change */
        update_label();
        instance->signals.push_back(instance->vk->signal_modifiers_changed().connect([=] ()
        {
            update_label();
        }));

        if (!instance->bind_toggle_modifier(button, std::string(name)))
        {
            /* A non-modifier key */
            auto click_gesture = Gtk::GestureClick::create();

            instance->signals.push_back(click_gesture->signal_pressed().connect(
                [=] (int button, double x, double y)
            {
                auto& keyboard = Keyboard::get();
                auto code = kc - 8;

                if (IS_COMMAND(code))
                {
                    return;
                }

                click_gesture->set_state(Gtk::EventSequenceState::CLAIMED);

                keyboard.get_device().send_key(code & ~(USE_SHIFT),
                    WL_KEYBOARD_KEY_STATE_PRESSED);
            }));
            instance->signals.push_back(click_gesture->signal_released().connect(
                [=] (int button, double x, double y)
            {
                auto& keyboard = Keyboard::get();
                auto code = kc - 8;

                if (IS_COMMAND(code))
                {
                    return keyboard.handle_action(code);
                }

                keyboard.get_device().send_key(code & ~(USE_SHIFT),
                    WL_KEYBOARD_KEY_STATE_RELEASED);
            }));

            button->add_controller(click_gesture);
        }
    }
}

bool Keyboard::bind_toggle_modifier(Gtk::Button *button, std::string name)
{
    /* Code path for modifier keys. For now we latch them Only. Awaiting bug reports from people who
     * expect to send a CTRl alone etc */
    std::string modifier_name = "";
    if ((name == "RCTL") || (name == "LCTL"))
    {
        modifier_name = XKB_MOD_NAME_CTRL;
    } else if ((name == "LFSH") || (name == "RFSH"))
    {
        modifier_name = XKB_MOD_NAME_SHIFT;
    } else if ((name == "LALT") || (name == "RALT"))
    {
        modifier_name = XKB_MOD_NAME_ALT;
    } else if ((name == "LWIN") || (name == "RWIN"))
    {
        modifier_name = XKB_MOD_NAME_LOGO;
    } else if (name == "CAPS")
    {
        modifier_name = XKB_MOD_NAME_CAPS;
    } else if (name == "NMLK")
    {
        modifier_name = XKB_MOD_NAME_NUM;
    } else
    {
        std::cout << name << " Not modifier " << std::endl;
        return false;
    }

    if (modifier_name.empty())
    {
        return false;
    }

    auto click_gesture = Gtk::GestureClick::create();

    instance->signals.push_back(click_gesture->signal_pressed().connect(
        [=] (int button, double x, double y)
    {
        click_gesture->set_state(Gtk::EventSequenceState::CLAIMED);
    }));
    instance->signals.push_back(click_gesture->signal_released().connect(
        [=] (int button, double x, double y)
    {
        vk->toggle_modifier(modifier_name);
    }));

    instance->signals.push_back(vk->signal_modifiers_changed().connect([=] ()
    {
        if (vk->is_modifier_pressed(modifier_name))
        {
            button->add_css_class("locked");
        } else
        {
            button->remove_css_class("locked");
        }
    }));
    button->add_controller(click_gesture);
    return true;
}

void Keyboard::init_layouts()
{
    std::cout << "init Layout" << std::endl;
    /* TODO FIX PATH PREFIX */
    std::string xml_filepath = "/usr/share/wf-osk/layouts/" + layout_name + ".xml";
    if (m_current_layout)
    {
        box.remove(*m_current_layout);
        m_current_layout = nullptr;
        m_instantiated_keys.clear();
        for (auto signal : signals)
        {
            signal.disconnect();
        }

        signals.clear();
    }

    if (!vk->valid())
    {
        std::cout << "Invalid virtual keyboard state. No layout" << std::endl;
        return;
    }

    try {
        builder = Gtk::Builder::create_from_file(xml_filepath);
        m_current_layout = builder->get_widget<Gtk::Box>("keyboard_main");
        if (!m_current_layout)
        {
            std::cerr << "CRITICAL: 'keyboard_grid' target is missing or not a Gtk::Fixed layout!" <<
                std::endl;
            return;
        }

        box.append(*m_current_layout);

        xkb_keymap_key_for_each(vk->get_keymap(), &Keyboard::bind_key, this);
        m_active_layout_path = xml_filepath;
    } catch (const Glib::Error& ex)
    {
        std::cerr << "XML Parse Exception Encountered: " << ex.what() << std::endl;
    }

    window->set_widget(box);
}

Keyboard::Keyboard()
{
    window = std::make_unique<WaylandWindow>(default_width, default_height, anchor, headerbar_size);
    vk     = std::make_unique<VirtualKeyboardDevice>();

    vk->signal_layer_changed().connect([=] ()
    {
        init_layouts();
    });
}

Keyboard::~Keyboard()
{}

std::unique_ptr<Keyboard> Keyboard::instance;
void Keyboard::create()
{
    if (instance)
    {
        throw std::logic_error("Creating keyboard twice!");
    }

    instance = std::unique_ptr<Keyboard>(new Keyboard());
}

Keyboard& Keyboard::get()
{
    if (!instance)
    {
        throw std::logic_error("Getting keyboard before creating it!");
    }

    return *instance;
}

VirtualKeyboardDevice& Keyboard::get_device()
{
    return *vk;
}

Gtk::Window& Keyboard::get_window()
{
    return *window;
}

void Keyboard::handle_action(uint32_t action)
{
    /* TODO Actions*/
}

void Keyboard::activate()
{
    window->show();
}

void Keyboard::deactivate()
{
    window->hide();
}
}
}

int main(int argc, char **argv)
{
    bool show_help = false;

    auto cli = clara::detail::Help(show_help) |
        clara::detail::Opt(wf::osk::default_width, "int")["-w"]["--width"]
        ("keyboard width") |
        clara::detail::Opt(wf::osk::default_height, "int")["-h"]["--height"]
        ("keyboard height") |
        clara::detail::Opt(wf::osk::headerbar_size, "int")["-b"]["--headerbar-height"]
        ("headerbar height") |
        clara::detail::Opt(wf::osk::anchor, "top|left|bottom|right|pinned")["-a"]
        ["--anchor"]("where the keyboard should anchor in the screen");

    auto res = cli.parse(clara::detail::Args(argc, argv));
    if (!res)
    {
        std::cerr << "Error: " << res.errorMessage() << std::endl;
        return 1;
    }

    if (show_help)
    {
        std::cout << cli << std::endl;
        return 0;
    }

    auto app = Gtk::Application::create();
    wf::osk::Keyboard::create();
    app->signal_activate().connect([app] ()
    {
        app->add_window(wf::osk::Keyboard::get().get_window());
        app->hold();
        wf::osk::Keyboard::get().get_window().hide();

        auto css_provider = Gtk::CssProvider::create();
        css_provider->load_from_data(
            "button.depressed, button.depressed:hover { \
                    background-color: alpha(currentColor, 0.12); \
                    box-shadow: inset 0 2px 5px rgba(0, 0, 0, 0.25); \
                    background-image: none; \
                  }");
        Gtk::StyleContext::add_provider_for_display(wf::osk::Keyboard::get().get_window().get_display(),
            css_provider, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    });
    return app->run();
}
