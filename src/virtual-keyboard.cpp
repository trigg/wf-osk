#include "virtual-keyboard.hpp"
#include "gdk/wayland/gdkwayland.h"
#include "input-method-unstable-v2-client-protocol.h"
#include "osk.hpp"
#include "util/wf-ipc.hpp"
#include "wayland-window.hpp"

#include <sys/mman.h>
#include <cstring>
#include <time.h>
#include <iostream>

#include <gdkmm/display.h>
#include <gdkmm/seat.h>
#include <wayland-client-core.h>
#include <wayland-client-protocol.h>
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbregistry.h>

namespace wf
{
/* Keyboard callbacks */
static void kbd_keymap(void *data,
    struct wl_keyboard *wl_keyboard,
    uint32_t format,
    int32_t fd,
    uint32_t size)
{
    auto instance = static_cast<VirtualKeyboardDevice*>(data);
    instance->handle_keymap(data, format, fd, size);
}

static void kbd_enter(void *data,
    struct wl_keyboard *wl_keyboard,
    uint32_t serial,
    struct wl_surface *surface,
    struct wl_array *keys)
{
    /* never called */
}

static void kbd_leave(void *data,
    struct wl_keyboard *wl_keyboard,
    uint32_t serial,
    struct wl_surface *surface)
{
    /* never called */
}

static void kbd_key(void *data,
    struct wl_keyboard *wl_keyboard,
    uint32_t serial,
    uint32_t time,
    uint32_t key,
    uint32_t state)
{
    /* never called */
}

static void kbd_modifiers(void *data,
    struct wl_keyboard *wl_keyboard,
    uint32_t serial,
    uint32_t mods_depressed,
    uint32_t mods_latched,
    uint32_t mods_locked,
    uint32_t group)
{
    /* never called */
}

static void kbd_repeat_info(void *data,
    struct wl_keyboard *wl_keyboard,
    int32_t rate,
    int32_t delay)
{
    /* Don't care */
}

static const wl_keyboard_listener kbd_listener = {
    kbd_keymap,
    kbd_enter,
    kbd_leave,
    kbd_key,
    kbd_modifiers,
    kbd_repeat_info,
};

/* Input method callbacks */

static void im_activate(void *data,
    struct zwp_input_method_v2 *zwp_input_method_v2)
{
    std::cout << "Activate " << std::endl;
    auto instance = static_cast<VirtualKeyboardDevice*>(data);
    instance->handle_activate();
}

static void im_deactivate(void *data,
    struct zwp_input_method_v2 *zwp_input_method_v2)
{
    std::cout << "Deactivate " << std::endl;
    auto instance = static_cast<VirtualKeyboardDevice*>(data);
    instance->handle_deactivate();
}

static void im_surrounding_text(void *data,
    struct zwp_input_method_v2 *zwp_input_method_v2,
    const char *text,
    uint32_t cursor,
    uint32_t anchor)
{}

static void im_text_change_cause(void *data,
    struct zwp_input_method_v2 *zwp_input_method_v2,
    uint32_t cause)
{}

static void im_content_type(void *data,
    struct zwp_input_method_v2 *zwp_input_method_v2,
    uint32_t hint,
    uint32_t purpose)
{}

static void im_done(void *data,
    struct zwp_input_method_v2 *zwp_input_method_v2)
{}

static void im_unavailable(void *data,
    struct zwp_input_method_v2 *zwp_input_method_v2)
{
    std::cout << "IM Unavailable" << std::endl;
}

static const zwp_input_method_v2_listener im_listener = {
    im_activate,
    im_deactivate,
    im_surrounding_text,
    im_text_change_cause,
    im_content_type,
    im_done,
    im_unavailable,
};



VirtualKeyboardDevice::VirtualKeyboardDevice()
{
    auto& display = WaylandDisplay::get();
    auto seat     = Gdk::Display::get_default()->get_default_seat();
    auto wl_seat  = gdk_wayland_seat_get_wl_seat(seat->gobj());

    auto wl_keyboard = wl_seat_get_keyboard(wl_seat);
    wl_keyboard_add_listener(wl_keyboard, &kbd_listener, this);
    vk = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(
        display.vk_manager, wl_seat);
    m_xkb_context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);

    im = zwp_input_method_manager_v2_get_input_method(display.im_manager, wl_seat);

    zwp_input_method_v2_add_listener(im, &im_listener, this);

    ipc_server = WayfireIPC::get_instance();
    if (!ipc_server)
    {
        std::cerr << "Failed to connect to Wayfire IPC. exiting" << std::endl;
        std::exit(-1);
    }

    ipc_client = ipc_server->create_client();

    if (!ipc_client)
    {
        std::cerr << "Failed to connect to Wayfire IPC client. exiting" << std::endl;
        std::exit(-1);
    }

    ipc_client->subscribe(this, {"keyboard-modifier-state-changed"});
}

VirtualKeyboardDevice::~VirtualKeyboardDevice()
{
    if (m_xkb_keymap)
    {
        xkb_keymap_unref(m_xkb_keymap);
    }

    if (m_xkb_context)
    {
        xkb_context_unref(m_xkb_context);
    }
}

void VirtualKeyboardDevice::on_event(wf::json_t data)
{
    std::cout << data.serialize() << std::endl;
    if (data["event"].as_string() == "keyboard-modifier-state-changed")
    {
        if (available_layouts.size() == 0)
        {
            set_available(data["state"]["possible-layouts"]);
        }

        auto state_layout = data["state"]["layout-index"].as_uint();
        if (state_layout != current_layout)
        {
            current_layout = state_layout;
            set_current(state_layout);
        }
    }
}

void VirtualKeyboardDevice::set_available(wf::json_t layouts)
{
    std::vector<Layout> layouts_available;
    std::map<std::string, uint32_t> names;

    for (size_t i = 0; i < layouts.size(); i++)
    {
        auto elem = layouts[i];
        names[elem] = i;
        layouts_available.push_back(Layout{
                .Name = (std::string)elem,
                .ID   = "",
            });
    }

    auto context = rxkb_context_new(RXKB_CONTEXT_NO_FLAGS);
    rxkb_context_parse_default_ruleset(context);
    auto rlayout = rxkb_layout_first(context);
    for (; rlayout != NULL; rlayout = rxkb_layout_next(rlayout))
    {
        auto descr = rxkb_layout_get_description(rlayout);
        auto name  = names.find(descr);
        if (name != names.end())
        {
            layouts_available[name->second].ID = rxkb_layout_get_brief(rlayout);
        }
    }

    available_layouts = layouts_available;
}

void VirtualKeyboardDevice::set_current(uint32_t index)
{
    current_layout = index;

    layer_changed.emit();
}

void VirtualKeyboardDevice::handle_keymap(void *data, uint32_t format,
    int32_t fd, uint32_t size)
{
    std::cout << "HANDLE KEYMAP" << std::endl;
    if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1)
    {
        close(fd);
        return;
    }

    bool req_send_keymap = false;

    char *map_str = static_cast<char*>(mmap(nullptr, size, PROT_READ, MAP_SHARED, fd, 0));
    if (map_str != MAP_FAILED)
    {
        auto next_keymap = std::string(map_str, size);
        if (keymap != next_keymap)
        {
            req_send_keymap = true;
        }

        keymap = next_keymap;
        if (m_xkb_keymap)
        {
            xkb_keymap_unref(m_xkb_keymap);
        }

        m_xkb_keymap = xkb_keymap_new_from_string(m_xkb_context, map_str,
            XKB_KEYMAP_FORMAT_TEXT_V1,
            XKB_KEYMAP_COMPILE_NO_FLAGS);
        munmap(map_str, size);
    }

    close(fd);
    if (req_send_keymap)
    {
        send_keymap();
    }

    keymap_changed.emit();
}

int VirtualKeyboardDevice::create_shm_file(size_t size)
{
    int fd = memfd_create("vk_keymap", MFD_CLOEXEC);
    if (fd < 0)
    {
        return -1;
    }

    if (ftruncate(fd, size) < 0)
    {
        close(fd);
        return -1;
    }

    return fd;
}

void VirtualKeyboardDevice::send_keymap()
{
    if (!vk || keymap.empty())
    {
        return;
    }

    auto chars  = keymap.c_str();
    size_t size = strlen(chars) + 1;
    int fd = create_shm_file(size);
    if (fd < 0)
    {
        return;
    }

    void *data = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (data == MAP_FAILED)
    {
        close(fd);
        return;
    }

    std::memcpy(data, chars, size);
    munmap(data, size);

    zwp_virtual_keyboard_v1_keymap(vk,
        WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1,
        fd, size);
    close(fd);

    keymap_changed.emit();
}

uint32_t get_current_time()
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000ll + ts.tv_nsec / 1000000ll;
}

void VirtualKeyboardDevice::send_key(uint32_t key, uint32_t state) const
{
    /* TODO When we can globally track state, don't modify it here */
    if ((state == 1) && (mods_depressed != 0))
    {
        zwp_virtual_keyboard_v1_modifiers(vk,
            mods_depressed,
            0,
            0,
            current_layout);
    }

    zwp_virtual_keyboard_v1_key(vk, get_current_time(), key, state);
    if ((state == 0) && (mods_depressed != 0))
    {
        zwp_virtual_keyboard_v1_modifiers(vk, 0, 0, 0, current_layout);
    }
}

void VirtualKeyboardDevice::toggle_modifier(std::string mod_name)
{
    /* TODO When we can globally track state, modify it directly */
    xkb_mod_index_t mod_index = xkb_keymap_mod_get_index(m_xkb_keymap, mod_name.c_str());
    if (mod_index == XKB_MOD_INVALID)
    {
        return;
    }

    mods_depressed = mods_depressed ^ (1 << mod_index);
    modifiers_changed.emit();
}

bool VirtualKeyboardDevice::is_modifier_pressed(const std::string mod_name)
{
    /* TODO When we can globally track state, read it in here */
    if (!m_xkb_keymap)
    {
        return false;
    }

    xkb_mod_index_t mod_index = xkb_keymap_mod_get_index(m_xkb_keymap, mod_name.c_str());

    if (mod_index == XKB_MOD_INVALID)
    {
        return false;
    }

    return (mods_depressed & (1U << mod_index)) != 0;
}

xkb_keymap*VirtualKeyboardDevice::get_keymap()
{
    return m_xkb_keymap;
}

void VirtualKeyboardDevice::handle_activate()
{
    wf::osk::Keyboard::get().activate();
}

void VirtualKeyboardDevice::handle_deactivate()
{
    wf::osk::Keyboard::get().deactivate();
}

void VirtualKeyboardDevice::handle_modifiers(uint32_t mods_depressed, uint32_t mods_latched,
    uint32_t mods_locked, uint32_t group)
{
    modifiers_changed.emit();
}

bool VirtualKeyboardDevice::valid()
{
    return m_xkb_keymap && m_xkb_context;
}

uint32_t VirtualKeyboardDevice::get_depressed_modifiers()
{
    return mods_depressed;
}

uint32_t VirtualKeyboardDevice::get_current_layout()
{
    return current_layout;
}
}
