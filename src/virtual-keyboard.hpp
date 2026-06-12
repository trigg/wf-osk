#pragma once

#include "input-method-unstable-v2-client-protocol.h"
#include "sigc++/signal.h"
#include "util/wf-ipc.hpp"
#include <cstdint>
#include <string>
#include <virtual-keyboard-unstable-v1-client-protocol.h>
#include <wayland-client-protocol.h>
#include <xkbcommon/xkbcommon.h>


namespace wf
{
struct Layout
{
    std::string Name;
    std::string ID;
};

class VirtualKeyboardDevice : public IIPCSubscriber
{
    sigc::signal<void(void)> keymap_changed, layer_changed, modifiers_changed;
    int shift_pressed_counter = 0;

    void send_keymap();
    zwp_virtual_keyboard_v1 *vk = nullptr;
    zwp_input_method_v2 *im     = nullptr;
    std::shared_ptr<IPCClient> ipc_client;
    std::shared_ptr<WayfireIPC> ipc_server;

    uint32_t mods_depressed = 0;

    struct xkb_context *m_xkb_context = nullptr;
    struct xkb_keymap *m_xkb_keymap   = nullptr;

    std::string keymap;
    uint32_t current_layout = 0;
    std::vector<Layout> available_layouts;

    void set_current(uint32_t index);
    void set_available(wf::json_t layouts);

    int create_shm_file(size_t size);

  public:
    VirtualKeyboardDevice();
    ~VirtualKeyboardDevice();

    void on_event(wf::json_t data) override;

    void send_key(uint32_t key, uint32_t state) const;
    struct xkb_keymap *get_keymap();
    void set_keymap(std::string map);
    void toggle_modifier(std::string mod_name);
    bool is_modifier_pressed(std::string mod_name);
    bool valid();

    void handle_keymap(void *data, uint32_t format,
        int32_t fd, uint32_t size);

    void handle_modifiers(uint32_t mods_depressed, uint32_t mods_latched,
        uint32_t mods_locked, uint32_t group);

    void handle_activate();
    void handle_deactivate();

    uint32_t get_depressed_modifiers();
    uint32_t get_current_layout();

    sigc::signal<void(void)> signal_keymap_changed()
    {
        return keymap_changed;
    }

    sigc::signal<void(void)> signal_modifiers_changed()
    {
        return modifiers_changed;
    }

    sigc::signal<void(void)> signal_layer_changed()
    {
        return layer_changed;
    }
};
}
