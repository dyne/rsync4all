// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

#include "framebuffer.h"

#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>

// Dyne's static SDL3 SDK includes evdev, which its fbdev video driver does not
// start. These entry points match the SDL revision included in that SDK.
extern "C" {
bool SDL_EVDEV_Init();
void SDL_EVDEV_Poll();
void SDL_EVDEV_Quit();
int SDL_EVDEV_GuessDeviceClass(const unsigned long*, const unsigned long*,
    const unsigned long*, const unsigned long*, const unsigned long*);
bool SDL_SetKeyboardFocus(SDL_Window*);
void SDL_SetMouseFocus(SDL_Window*);
void SDL_ReleaseAutoReleaseKeys();
void SDL_SendPendingSignalEvents();
}

namespace {

constexpr auto bits_per_word = sizeof(unsigned long) * 8;

int device_class(const std::filesystem::path& path)
{
    const int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return 0;
    unsigned long properties[INPUT_PROP_MAX / bits_per_word + 1]{};
    unsigned long events[EV_MAX / bits_per_word + 1]{};
    unsigned long absolute[ABS_MAX / bits_per_word + 1]{};
    unsigned long keys[KEY_MAX / bits_per_word + 1]{};
    unsigned long relative[REL_MAX / bits_per_word + 1]{};
    ioctl(fd, EVIOCGPROP(sizeof properties), properties);
    ioctl(fd, EVIOCGBIT(0, sizeof events), events);
    ioctl(fd, EVIOCGBIT(EV_ABS, sizeof absolute), absolute);
    ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
    ioctl(fd, EVIOCGBIT(EV_REL, sizeof relative), relative);
    close(fd);
    return SDL_EVDEV_GuessDeviceClass(properties, events, absolute, keys, relative);
}

std::string input_devices()
{
    // SDL's static evdev build reads the device list from a hint. The class
    // flags are SDL mouse, keyboard, touchscreen, touchpad, and key devices.
    constexpr int interactive = 0x0001 | 0x0002 | 0x0010 | 0x0040 | 0x0080;
    std::string devices;
    std::error_code error;
    for (std::filesystem::directory_iterator item("/dev/input", error), end;
            !error && item != end; item.increment(error)) {
        const auto& path = item->path();
        if (!path.filename().string().starts_with("event"))
            continue;
        const int type = device_class(path) & interactive;
        if (type) {
            if (!devices.empty())
                devices += ',';
            devices += std::to_string(type) + ':' + path.string();
        }
    }
    return devices;
}

} // namespace

FramebufferInput::FramebufferInput(SDL_Window* window)
{
    if (std::string_view(SDL_GetCurrentVideoDriver()) != "fbdev")
        return;
    if (!SDL_GetHint(SDL_HINT_EVDEV_DEVICES)) {
        const auto devices = input_devices();
        if (devices.empty())
            SDL_LogWarn(SDL_LOG_CATEGORY_INPUT, "No readable evdev keyboard or pointing device.");
        else
            SDL_SetHint(SDL_HINT_EVDEV_DEVICES, devices.c_str());
    }
    if (!SDL_EVDEV_Init())
        throw std::runtime_error("Could not initialize framebuffer input.");
    active_ = true;
    SDL_SetKeyboardFocus(window);
    SDL_SetMouseFocus(window);
}

FramebufferInput::~FramebufferInput()
{
    if (active_)
        SDL_EVDEV_Quit();
}

void FramebufferInput::poll() const
{
    if (active_) {
        SDL_ReleaseAutoReleaseKeys();
        SDL_EVDEV_Poll();
        SDL_SendPendingSignalEvents();
    }
}

bool FramebufferInput::next_event(SDL_Event& event) const
{
    // SDL_PollEvent calls the video driver's PumpEvents hook unconditionally.
    // Dyne's fbdev driver leaves that hook unset, so read the queue directly.
    if (active_)
        return SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) > 0;
    return SDL_PollEvent(&event);
}
