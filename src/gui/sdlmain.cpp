// Copyright (C) 2026 by Dyne.org
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app.h"
#include "browse.h"
#include "identity.h"
#include "operation.h"
#include "share-server.h"

#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"
#include "imgui.h"

#include <SDL3/SDL.h>

#ifdef __linux__
#include "framebuffer.h"
#endif

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace {

void require(bool success)
{
    if (!success)
        throw std::runtime_error(SDL_GetError());
}

void run_gui(bool smoke)
{
#ifdef __linux__
    if (const char* base = SDL_GetBasePath()) {
        const auto locale = std::filesystem::path(base) / "../share/X11/locale";
        if (std::filesystem::is_directory(locale))
            setenv("XLOCALEDIR", locale.c_str(), 0);
    }
#endif
    require(SDL_Init(SDL_INIT_VIDEO));
    const auto flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow(desktop::window_title, 1290, 820, flags), SDL_DestroyWindow);
    require(window != nullptr);
#ifdef __linux__
    const FramebufferInput framebuffer(window.get());
#endif
    SDL_SetWindowMinimumSize(window.get(), 860, 540);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateRenderer(window.get(), "software"), SDL_DestroyRenderer);
    require(renderer != nullptr);
    SDL_SetRenderVSync(renderer.get(), 1);

    IMGUI_CHECKVERSION();
    const std::unique_ptr<ImGuiContext, decltype(&ImGui::DestroyContext)> context(
        ImGui::CreateContext(), ImGui::DestroyContext);
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
#ifdef __linux__
    io.MouseDrawCursor = framebuffer.active();
#endif
    desktop::load_fonts();
    if (!ImGui_ImplSDL3_InitForSDLRenderer(window.get(), renderer.get()))
        throw std::runtime_error("Could not initialize the SDL3 input backend.");
    if (!ImGui_ImplSDLRenderer3_Init(renderer.get())) {
        ImGui_ImplSDL3_Shutdown();
        throw std::runtime_error("Could not initialize the SDL3 rendering backend.");
    }
    struct Shutdown {
        ~Shutdown()
        {
            desktop::stop_app();
            ImGui_ImplSDLRenderer3_Shutdown();
            ImGui_ImplSDL3_Shutdown();
        }
    } shutdown;

    const auto settings = smoke ? std::filesystem::path{} : desktop::preferences_path();
    const auto saved = desktop::load_preferences(settings);
    auto preferences = saved;
    desktop::start_app(smoke ? std::filesystem::current_path() : desktop::initial_directory(),
        preferences);
    float scale = 0;
    int font = 0;
    bool dark = false;
    bool done = false;
    int frames = 0;
    while (!done) {
        SDL_Event event;
#ifdef __linux__
        framebuffer.poll();
        while (framebuffer.next_event(event)) {
#else
        while (SDL_PollEvent(&event)) {
#endif
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                done = true;
#ifdef __linux__
            if (framebuffer.active() && event.type == SDL_EVENT_KEY_DOWN
                    && event.key.key == SDLK_Q && (event.key.mod & SDL_KMOD_CTRL))
                done = true;
#endif
        }
        if (done)
            break;
        const float next_scale = SDL_GetWindowDisplayScale(window.get())
            / SDL_GetWindowPixelDensity(window.get());
        const bool next_dark = desktop::dark_theme(preferences.theme,
            SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK);
        if (scale != next_scale || font != preferences.font_size || dark != next_dark) {
            scale = next_scale;
            font = preferences.font_size;
            dark = next_dark;
            desktop::apply_theme(scale, font, dark);
        }
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        desktop::draw_app();
        ImGui::Render();
        require(SDL_SetRenderScale(renderer.get(), io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y));
        const auto canvas = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
        require(SDL_SetRenderDrawColorFloat(renderer.get(), canvas.x, canvas.y, canvas.z, canvas.w));
        require(SDL_RenderClear(renderer.get()));
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer.get());
        require(SDL_RenderPresent(renderer.get()));
        if (smoke && ++frames == 3)
            break;
        SDL_Delay(16);
    }
    if (!smoke && preferences != saved && !desktop::save_preferences(settings, preferences))
        std::fputs("Could not save your appearance settings.\n", stderr);
    if (smoke) {
        if (frames != 3)
            throw std::runtime_error("The window closed before the smoke test completed.");
        std::printf("Rendered %d frames using SDL3 %s\n", frames, SDL_GetCurrentVideoDriver());
    }
}

}

int main(int argc, char** argv)
{
    std::signal(SIGPIPE, SIG_IGN);
    if (const auto askpass = desktop::serve_ssh_prompt(argc, argv))
        return *askpass;
    if (argc > 1 && std::string_view(argv[1]) == "--share-supervisor")
        return desktop::run_share_supervisor(argc, argv);
    const std::string_view option = argc == 2 ? argv[1] : "";
    if (option == "--video-drivers") {
        for (int i = 0; i < SDL_GetNumVideoDrivers(); ++i)
            std::puts(SDL_GetVideoDriver(i));
        return 0;
    }
    if (argc != 1 && option != "--smoke-test") {
        std::fprintf(stderr, "Usage: %s [--video-drivers | --smoke-test]\n", argv[0]);
        return 2;
    }
    int status = 0;
    try {
        run_gui(option == "--smoke-test");
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Could not run rsync4all-gui: %s\n", error.what());
        status = 1;
    }
    SDL_Quit();
    return status;
}
