// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <SDL3/SDL.h>

class FramebufferInput {
public:
    explicit FramebufferInput(SDL_Window* window);
    ~FramebufferInput();
    FramebufferInput(const FramebufferInput&) = delete;
    FramebufferInput& operator=(const FramebufferInput&) = delete;

    void poll() const;
    bool next_event(SDL_Event& event) const;
    bool active() const { return active_; }

private:
    bool active_ = false;
};
