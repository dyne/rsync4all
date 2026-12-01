// Copyright (C) 2026 by Dyne.org
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app.h"
#include "identity.h"
#include "operation.h"

#include "imgui.h"
#include "backends/imgui_impl_dx11.h"
#include "backends/imgui_impl_win32.h"

#include <windows.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {

using Microsoft::WRL::ComPtr;
constexpr auto class_name = L"rsync4all-desktop";
bool system_theme_changed = true;

void apply_window_theme(HWND window, bool dark)
{
    const BOOL dark_frame = dark ? TRUE : FALSE;
    const auto rgb = [](const ImVec4& value) {
        return RGB(static_cast<BYTE>(value.x * 255.f + .5f),
            static_cast<BYTE>(value.y * 255.f + .5f),
            static_cast<BYTE>(value.z * 255.f + .5f));
    };
    const auto& colors = ImGui::GetStyle().Colors;
    const COLORREF caption = rgb(colors[ImGuiCol_WindowBg]);
    const COLORREF text = rgb(colors[ImGuiCol_Text]);
    DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark_frame, sizeof dark_frame);
    DwmSetWindowAttribute(window, DWMWA_CAPTION_COLOR, &caption, sizeof caption);
    DwmSetWindowAttribute(window, DWMWA_TEXT_COLOR, &text, sizeof text);
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (ImGui_ImplWin32_WndProcHandler(window, message, wparam, lparam))
        return 1;
    if (message == WM_SETTINGCHANGE || message == WM_THEMECHANGED
        || (message == WM_ACTIVATEAPP && wparam))
        system_theme_changed = true;
    if (message == WM_GETMINMAXINFO) {
        const auto info = reinterpret_cast<MINMAXINFO*>(lparam);
        const auto dpi = GetDpiForWindow(window);
        info->ptMinTrackSize = {MulDiv(860, dpi ? dpi : 96, 96), MulDiv(540, dpi ? dpi : 96, 96)};
        return 0;
    }
    if (message == WM_DPICHANGED) {
        const auto rect = reinterpret_cast<RECT*>(lparam);
        SetWindowPos(window, nullptr, rect->left, rect->top, rect->right - rect->left,
            rect->bottom - rect->top, SWP_NOACTIVATE | SWP_NOZORDER);
        return 0;
    }
    if (message == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

class Renderer {
public:
    bool init(HWND window)
    {
        DXGI_SWAP_CHAIN_DESC info{};
        info.BufferCount = 2;
        info.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        info.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        info.OutputWindow = window;
        info.SampleDesc.Count = 1;
        info.Windowed = TRUE;
        info.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        auto result = create(info, D3D_DRIVER_TYPE_HARDWARE);
        if (result == DXGI_ERROR_UNSUPPORTED)
            result = create(info, D3D_DRIVER_TYPE_WARP);
        return SUCCEEDED(result);
    }

    bool resize(HWND window)
    {
        RECT rect{};
        GetClientRect(window, &rect);
        if (!rect.right || !rect.bottom)
            return false;
        if (target_ && width_ == rect.right && height_ == rect.bottom)
            return true;
        context_->OMSetRenderTargets(0, nullptr, nullptr);
        target_.Reset();
        if (FAILED(swap_->ResizeBuffers(0, rect.right, rect.bottom, DXGI_FORMAT_UNKNOWN, 0)))
            return false;
        ComPtr<ID3D11Texture2D> buffer;
        if (FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(buffer.GetAddressOf())))
            || FAILED(device_->CreateRenderTargetView(buffer.Get(), nullptr, target_.GetAddressOf())))
            return false;
        width_ = rect.right;
        height_ = rect.bottom;
        return true;
    }

    void render()
    {
        const auto canvas = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
        const float clear[] = {canvas.x, canvas.y, canvas.z, 1.f};
        context_->OMSetRenderTargets(1, target_.GetAddressOf(), nullptr);
        context_->ClearRenderTargetView(target_.Get(), clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        occluded_ = swap_->Present(1, 0) == DXGI_STATUS_OCCLUDED;
    }

    bool visible()
    {
        if (occluded_)
            occluded_ = swap_->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED;
        return !occluded_;
    }

    ID3D11Device* device() const { return device_.Get(); }
    ID3D11DeviceContext* context() const { return context_.Get(); }

private:
    HRESULT create(const DXGI_SWAP_CHAIN_DESC& info, D3D_DRIVER_TYPE driver)
    {
        return D3D11CreateDeviceAndSwapChain(nullptr, driver, nullptr, 0, nullptr, 0,
            D3D11_SDK_VERSION, &info, swap_.ReleaseAndGetAddressOf(), device_.ReleaseAndGetAddressOf(),
            nullptr, context_.ReleaseAndGetAddressOf());
    }

    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGISwapChain> swap_;
    ComPtr<ID3D11RenderTargetView> target_;
    LONG width_ = 0;
    LONG height_ = 0;
    bool occluded_ = false;
};

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    if (const auto result = desktop::serve_ssh_prompt())
        return *result;

    ImGui_ImplWin32_EnableDpiAwareness();
    const Microsoft::WRL::Wrappers::RoInitializeWrapper apartment(RO_INIT_SINGLETHREADED);
    const auto settings_file = desktop::preferences_path();
    const auto saved_preferences = desktop::load_preferences(settings_file);
    auto preferences = saved_preferences;
    const auto dpi = GetDpiForSystem();
    const WNDCLASSEXW wc{sizeof wc, CS_CLASSDC, window_proc, 0, 0, instance,
        LoadIconW(nullptr, IDI_APPLICATION), LoadCursorW(nullptr, IDC_ARROW), nullptr, nullptr,
        class_name, nullptr};
    if (!RegisterClassExW(&wc))
        return 1;
    const HWND window = CreateWindowExW(0, class_name, desktop::window_title, WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(1290, dpi, 96), MulDiv(820, dpi, 96),
        nullptr, nullptr, instance, nullptr);
    Renderer renderer;
    if (!window || !renderer.init(window)) {
        MessageBoxW(window, L"Could not start the Direct3D 11 renderer.", desktop::window_title,
            MB_OK | MB_ICONERROR);
        if (window)
            DestroyWindow(window);
        UnregisterClassW(class_name, instance);
        return 1;
    }
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    desktop::load_fonts();
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    ImGui_ImplWin32_Init(window);
    ImGui_ImplDX11_Init(renderer.device(), renderer.context());
    desktop::start_app(desktop::initial_directory(), preferences);

    float scale = 0;
    int font_size = 0;
    bool dark = false;
    bool system_dark = false;
    const auto refresh_theme = [&] {
        if (preferences.theme == desktop::ThemeMode::system && system_theme_changed) {
            system_dark = desktop::system_dark_theme();
            system_theme_changed = false;
        }
        const auto next_scale = GetDpiForWindow(window) / 96.f;
        const bool next_dark = desktop::dark_theme(preferences.theme, system_dark);
        if (next_scale > 0 && (next_scale != scale || next_dark != dark
                || preferences.font_size != font_size)) {
            scale = next_scale;
            font_size = preferences.font_size;
            dark = next_dark;
            desktop::apply_theme(scale, font_size, dark);
            apply_window_theme(window, dark);
        }
    };
    refresh_theme();
    ShowWindow(window, show);

    bool done = false;
    while (!done) {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                done = true;
                break;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (done)
            break;
        if (IsIconic(window) || !renderer.visible() || !renderer.resize(window)) {
            Sleep(16);
            continue;
        }
        refresh_theme();
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        desktop::draw_app();
        ImGui::Render();
        renderer.render();
    }

    desktop::stop_app();
    if (preferences != saved_preferences && !desktop::save_preferences(settings_file, preferences))
        MessageBoxW(nullptr, L"Could not save your appearance settings.", desktop::window_title,
            MB_OK | MB_ICONWARNING);
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    if (IsWindow(window))
        DestroyWindow(window);
    UnregisterClassW(class_name, instance);
    return 0;
}
