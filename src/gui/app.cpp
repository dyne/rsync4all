// Copyright (C) 2026 by Dyne.org
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app.h"
#include "browse.h"
#include "identity.h"
#include "operation-internal.h"
#ifndef _WIN32
#include "share-server.h"
#endif

#include "clay.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include <imkit/components.h>
#include <imkit/theme.h>
#include <imkit/widgets.h>

#ifdef _WIN32
#include <windows.h>
#else
#include "embedded-fonts.h"
#include <SDL3/SDL.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <ctime>
#include <memory>
#include <unordered_map>
#include <utility>

namespace desktop {
namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

ImVec4 color(unsigned rgb)
{
    return {((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, 1};
}

struct Palette {
    ImVec4 canvas, surface, header, row, raised, border, divider;
    ImVec4 text, muted, accent, accent_hover, accent_pressed, on_accent;
    ImVec4 transfer, progress, match, difference, error;
};

const Palette dark_palette{
    .canvas = color(0x0f0f0f), .surface = color(0x211e24), .header = color(0x322f37),
    .row = color(0x26232a), .raised = color(0x2d2a32), .border = color(0x857e91), .divider = color(0x3e3946),
    .text = color(0xf5f4f6), .muted = color(0xc8c5ce), .accent = color(0xb6b3e5),
    .accent_hover = color(0xdad9f2), .accent_pressed = color(0x918dd8), .on_accent = color(0x211e24),
    .transfer = color(0xe6aa7f), .progress = color(0xe6aa7f), .match = color(0x8fd6cf),
    .difference = color(0xebc8f4), .error = color(0xffa0aa),
};
const Palette light_palette{
    .canvas = color(0xffeedd), .surface = color(0xfffcf8), .header = color(0xf6e6d5),
    .row = color(0xfff7ef), .raised = color(0xfbf1ea), .border = color(0x857e91), .divider = color(0xdfcfc4),
    .text = color(0x211e24), .muted = color(0x645e6e), .accent = color(0x393498),
    .accent_hover = color(0x2b2772), .accent_pressed = color(0x1d1a4c), .on_accent = color(0xffffff),
    .transfer = color(0x6a3915), .progress = color(0xaa5b22), .match = color(0x23615b),
    .difference = color(0x71427c), .error = color(0xa52643),
};
Palette palette = dark_palette;
float dpi_scale = 1.f;
float font_scale = 1.f;
ImFont* heading_font = nullptr;

float font_pixels(float size)
{
    return size * dpi_scale * font_scale;
}

bool button(const char* label, ImVec2 size = {})
{
    ImGui::PushFont(heading_font, font_pixels(15));
    const bool pressed = imkit::Button(label, size);
    ImGui::PopFont();
    return pressed;
}

void line_text(std::string_view text, float width, ImVec4 tint)
{
    const char* end = text.data() + text.size();
    ImGui::PushStyleColor(ImGuiCol_Text, tint);
    if (ImGui::CalcTextSize(text.data(), end).x <= width) {
        ImGui::TextUnformatted(text.data(), end);
    } else {
        const char* clipped = text.data();
        ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(),
            (std::max)(1.f, width - ImGui::CalcTextSize("…").x), 0.f, text.data(), end, &clipped);
        const auto label = std::string(text.data(), clipped) + "…";
        ImGui::TextUnformatted(label.c_str());
        ImGui::SetItemTooltip("%.*s", static_cast<int>(text.size()), text.data());
    }
    ImGui::PopStyleColor();
}

std::string display_text(std::string_view value)
{
    std::string text(value);
    for (auto& c : text) {
        if (static_cast<unsigned char>(c) < 32 || c == 127)
            c = ' ';
    }
    return text;
}

std::string size_text(double bytes, bool compact = false)
{
    constexpr const char* units[] = {"B", "KiB", "MiB", "GiB", "TiB", "PiB"};
    std::size_t unit = 0;
    while (bytes >= 1024 && unit + 1 < std::size(units)) {
        bytes /= 1024;
        ++unit;
    }
    char text[40];
    std::snprintf(text, sizeof text, unit == 0 || (compact && bytes >= 10) ? "%.0f %s" : "%.1f %s",
        bytes, units[unit]);
    return text;
}

std::string exact_size(std::uint64_t bytes)
{
    auto size = std::to_string(bytes);
    for (auto position = size.size(); position > 3;) {
        position -= 3;
        size.insert(position, 1, ',');
    }
    return size + (bytes == 1 ? " byte" : " bytes");
}

std::string date_text(std::chrono::sys_seconds time)
{
    const auto seconds = static_cast<std::time_t>(time.time_since_epoch().count());
    std::tm local{};
#ifdef _WIN32
    if (localtime_s(&local, &seconds))
#else
    if (!localtime_r(&seconds, &local))
#endif
        return "Unavailable";
    char text[24];
    std::strftime(text, sizeof text, "%Y-%m-%d %H:%M:%S", &local);
    return text;
}

std::string age_text(std::chrono::sys_seconds time, std::chrono::sys_seconds now)
{
    const auto timestamp = time.time_since_epoch().count();
    if (timestamp < -62'135'596'800 || timestamp > 253'402'300'799)
        return "—"; // Outside the calendar years 1 through 9999.
    auto elapsed = (now - time).count();
    const bool future = elapsed < 0;
    if (future)
        elapsed = -elapsed;
    if (elapsed == 0)
        return "now";
    constexpr std::pair<std::int64_t, char> units[] = {
        {365 * 86400, 'y'}, {86400, 'd'}, {3600, 'h'}, {60, 'm'}, {1, 's'}};
    for (const auto& [seconds, unit] : units) {
        if (elapsed >= seconds) {
            const auto age = std::to_string(elapsed / seconds) + unit;
            return future ? "in " + age : age + " ago";
        }
    }
    return "now";
}

/// Quote literal filenames and make control bytes visible in the comparison.
std::string comparison_name(std::string_view filename)
{
#ifdef _WIN32
    const bool unicode = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, filename.data(),
        static_cast<int>(filename.size()), nullptr, 0) != 0;
#else
    bool unicode = true;
    for (auto cursor = filename.data(); cursor != filename.data() + filename.size();) {
        const auto start = cursor;
        auto remaining = static_cast<std::size_t>(filename.data() + filename.size() - cursor);
        if (SDL_StepUTF8(&cursor, &remaining) == SDL_INVALID_UNICODE_CODEPOINT
                && std::string_view(start, cursor - start) != "\xef\xbf\xbd") {
            unicode = false;
            break;
        }
    }
#endif
    const char digits[] = "0123456789abcdef";
    std::string name = "\"";
    for (const unsigned char byte : filename) {
        if (byte < 32 || byte == 127 || (!unicode && byte >= 128)) {
            name += "\\x";
            name += digits[byte >> 4];
            name += digits[byte & 15];
        } else {
            if (byte == '"' || byte == '\\')
                name += '\\';
            name += static_cast<char>(byte);
        }
    }
    return name + '"';
}

enum class Comparison { none, same, differs, here, conflict };
struct Pane {
    std::vector<Entry> entries;
    std::unordered_map<std::string, std::size_t> by_name;
    std::string selected;
    bool reset_scroll = false;

    const Entry* find(const std::string& name) const
    {
        const auto it = by_name.find(name);
        return it == by_name.end() ? nullptr : &entries[it->second];
    }

    void replace(std::vector<Entry> fresh, bool new_path)
    {
        entries = std::move(fresh);
        by_name.clear();
        for (std::size_t i = 0; i < entries.size(); ++i)
            by_name.try_emplace(entries[i].name, i);
        if (new_path || !find(selected))
            selected.clear();
        reset_scroll = new_path;
    }
};

Comparison compare(const Entry& entry, const Pane& other, bool comparable)
{
    if (!comparable || entry.kind == Kind::other || entry.kind == Kind::module)
        return Comparison::none;
    const auto* match = other.find(entry.name);
    if (!match)
        return Comparison::here;
    if (match->kind != entry.kind)
        return Comparison::conflict;
    if (entry.kind == Kind::directory)
        return Comparison::none;
    return entry.size == match->size && entry.modified == match->modified
        ? Comparison::same : Comparison::differs;
}

void comparison_label(Comparison value)
{
    switch (value) {
    case Comparison::same:    ImGui::TextColored(palette.match, "Matches"); break;
    case Comparison::differs: ImGui::TextColored(palette.difference, "Different"); break;
    case Comparison::here:    ImGui::TextColored(palette.muted, "Only here"); break;
    case Comparison::conflict:ImGui::TextColored(palette.error, "Conflict"); break;
    case Comparison::none:    break;
    }
    if (value == Comparison::same || value == Comparison::differs) {
        ImGui::SetItemTooltip("Compared by name, byte size and modification time.");
    }
}

void entry_icon(Kind kind, ImVec2 origin)
{
    const float scale = dpi_scale;
    const auto p = [&](float x, float y) { return ImVec2(origin.x + x * scale, origin.y + y * scale); };
    auto* draw = ImGui::GetWindowDrawList();
    const auto stroke = ImGui::GetColorU32(kind == Kind::file ? palette.muted : palette.accent);
    if (kind == Kind::directory || kind == Kind::module) {
        draw->AddRect(p(0, 4), p(15, 14), stroke, 2 * scale);
        draw->AddLine(p(1, 4), p(1, 1), stroke);
        draw->AddLine(p(1, 1), p(6, 1), stroke);
        draw->AddLine(p(6, 1), p(9, 4), stroke);
    } else {
        const ImVec2 points[] = {p(2, 1), p(9, 1), p(13, 5), p(13, 15), p(2, 15)};
        draw->AddPolyline(points, 5, stroke, ImDrawFlags_Closed, scale);
        draw->AddLine(p(9, 1), p(9, 5), stroke);
        draw->AddLine(p(9, 5), p(13, 5), stroke);
    }
}

class App {
public:
    App(const fs::path& directory, Preferences& preferences) : preferences_(preferences)
    {
        arena_.resize(Clay_MinMemorySize());
        auto arena = Clay_CreateArenaWithCapacityAndMemory(arena_.size(), arena_.data());
        Clay_Initialize(arena, {1200, 800}, {});
        open_local(directory);
    }

    void draw()
    {
        poll();
#ifndef _WIN32
        share_.poll();
#endif
        const auto state = operation_.state();
        now_ = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
        const auto* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::Begin("Workspace", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove
            | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);

        connection_bar(state.running);
        draw_workspace(state);
        draw_prompt(state.prompt);
        draw_settings();
        draw_comparison();
        draw_confirmation();
        draw_details();
        draw_direct_upload();
#ifndef _WIN32
        draw_share();
#endif
        ImGui::End();
    }

private:
    void message(std::string text, bool error = false)
    {
        status_ = std::move(text);
        error_ = error;
        details_.clear();
    }

    void start(Request request, std::string status, bool keep_message = false)
    {
        keep_message_ = keep_message;
        if (!keep_message)
            message(std::move(status));
        pending_ = request;
        if (request.action != Action::browse) {
            history_.fill(0);
            rate_position_ = 0;
            rate_ = 0;
            received_ = 0;
            last_bytes_ = 0;
            last_sample_ = Clock::now();
            last_percent_ = 0;
            visible_progress_ = 0;
#ifdef _WIN32
            BOOL animate = FALSE;
            SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
            animate_progress_ = animate != FALSE;
#endif
            last_action_ = request.action;
            transfer_title_ = request.file;
        }
        operation_.start(std::move(request));
    }

    void open_local(const fs::path& directory, bool report_error = true)
    {
        try {
            if (!directory.is_absolute())
                throw std::runtime_error("Enter a full local folder path.");
            auto normalized = directory.lexically_normal();
            auto entries = list_local(normalized);
            local_.replace(std::move(entries), local_dir_ != normalized);
            local_dir_ = std::move(normalized);
        } catch (const std::exception& error) {
            if (report_error)
                message(error.what(), true);
        }
        local_address_ = path_text(local_dir_);
    }

    void begin_browse(Remote remote, std::string directory, bool keep_message = false)
    {
        start({Action::browse, std::move(remote), std::move(directory), {}, {}},
            "Reading remote contents…", keep_message);
    }

    void connect()
    {
        try {
            const auto first = address_.find_first_not_of(" \t");
            if (first == address_.npos)
                throw std::runtime_error("Enter an SSH host or an rsync:// address.");
            const auto trimmed = address_.substr(first, address_.find_last_not_of(" \t") - first + 1);
            auto remote = parse_remote(trimmed);
            begin_browse(remote, remote.path);
        } catch (const std::exception& error) {
            message(error.what(), true);
        }
    }

    bool modules() const
    {
        return remote_ && remote_->transport == Transport::daemon && remote_dir_.empty();
    }

    void poll()
    {
        if (!pending_)
            return;
        const auto state = operation_.state();
        const bool is_transfer = pending_->action != Action::browse;
        if (is_transfer) {
            last_percent_ = state.percent;
            received_ = state.bytes_received;
            const auto now = Clock::now();
            if (pending_->action == Action::download
                && (now - last_sample_ >= 1s || (!state.running && received_ != last_bytes_))) {
                const auto seconds = std::chrono::duration<double>(now - last_sample_).count();
                rate_ = static_cast<float>(static_cast<double>(received_ - last_bytes_)
                    / (std::max)(seconds, 0.001));
                history_[rate_position_] = rate_;
                rate_position_ = (rate_position_ + 1) % history_.size();
                last_sample_ = now;
                last_bytes_ = received_;
            }
        }

        auto result = operation_.take_result();
        if (!result)
            return;
        auto request = std::exchange(pending_, std::nullopt);
        if (result->cancelled) {
            message(request->action == Action::browse ? "Connection or listing cancelled."
                : "Transfer interrupted. Select the same file to retry.");
        } else if (result->exit_code != 0) {
            const auto problem = result->error.find("read only") != result->error.npos
                ? "The remote destination is read-only."
                : request->action == Action::browse ? "Could not read the remote location."
                : "Transfer failed. Select the same file to retry.";
            message(problem, true);
            details_ = result->error;
        } else if (request->action == Action::browse) {
            const bool list_modules = request->remote.transport == Transport::daemon
                && request->directory.empty();
            auto entries = list_remote(result->output, list_modules);
            const bool changed = !remote_ || remote_->authority != request->remote.authority
                || remote_->port != request->remote.port || remote_->transport != request->remote.transport
                || remote_dir_ != request->directory;
            remote_pane_.replace(std::move(entries), changed);
            remote_ = std::move(request->remote);
            remote_dir_ = std::move(request->directory);
            if (!keep_message_)
                message(list_modules ? "Choose a module to browse its files." : "Remote folder loaded.");
        } else {
            last_percent_ = 100;
            message(request->action == Action::download ? "Download complete." : "Upload complete.");
            open_local(local_dir_, false);
            if (request->action == Action::upload && request->refresh_after_upload)
                begin_browse(*remote_, remote_dir_, true);
        }
    }

    void connection_bar(bool busy)
    {
        ImGui::PushFont(heading_font, font_pixels(23));
        ImGui::TextUnformatted(project_name);
        ImGui::PopFont();
        ImGui::SameLine(0, 23 * dpi_scale);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(palette.muted, "Host");
        ImGui::SameLine();
        const auto& style = ImGui::GetStyle();
        ImGui::PushFont(heading_font, font_pixels(15));
        const auto button_width = [&](const char* label) {
            return ImGui::CalcTextSize(label).x + 2 * style.FramePadding.x;
        };
        const float connect_width = (std::max)(92 * dpi_scale, button_width("Connect"));
        const float action_width = connect_width + button_width("Settings") + 2 * style.ItemSpacing.x
            + (remote_ ? button_width("Disconnect") + style.ItemSpacing.x : 0);
        ImGui::PopFont();
        ImGui::SetNextItemWidth((std::max)(150.f, ImGui::GetContentRegionAvail().x - action_width));
        ImGui::BeginDisabled(busy);
        const bool enter = ImGui::InputTextWithHint("##host",
            "ssh://user@host  or  rsync://user@host/", &address_, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (button("Connect", {connect_width, 0}) || enter)
            connect();
        if (remote_) {
            ImGui::SameLine();
            if (button("Disconnect")) {
                remote_.reset();
                remote_dir_.clear();
                remote_pane_.replace({}, true);
                message("Disconnected.");
            }
        }
        ImGui::SameLine();
        if (button("Settings"))
            show_settings_ = true;
        ImGui::EndDisabled();
        ImGui::Dummy({0, 3 * dpi_scale});
    }

    void draw_workspace(const OperationState& state)
    {
        const auto origin = ImGui::GetCursorScreenPos();
        const auto area = ImGui::GetContentRegionAvail();
        if (area.x < 10 || area.y < 10)
            return;
        const auto grow = CLAY_SIZING_GROW(0);
        const float rail = (area.x < 1000 * dpi_scale ? 94.f : 102.f) * dpi_scale;
        const auto& style = ImGui::GetStyle();
        const float strip = ImGui::GetFrameHeight()
            + 2 * (style.WindowPadding.y + style.CellPadding.y + dpi_scale);
        Clay_SetLayoutDimensions({area.x, area.y});
        Clay_BeginLayout();
        CLAY({.id = CLAY_ID("Workspace"), .layout = {.sizing = {grow, grow},
             .childGap = static_cast<uint16_t>(8 * dpi_scale), .layoutDirection = CLAY_TOP_TO_BOTTOM}}) {
            CLAY({.id = CLAY_ID("Files"), .layout = {.sizing = {grow, grow},
                 .childGap = static_cast<uint16_t>(5 * dpi_scale)}}) {
                CLAY({.id = CLAY_ID("Local"), .layout = {.sizing = {grow, grow}}}) {}
                CLAY({.id = CLAY_ID("Direction"), .layout = {.sizing = {CLAY_SIZING_FIXED(rail), grow}}}) {}
                CLAY({.id = CLAY_ID("Remote"), .layout = {.sizing = {grow, grow}}}) {}
            }
            CLAY({.id = CLAY_ID("Transfer"), .layout = {.sizing = {grow, CLAY_SIZING_FIXED(strip)}}}) {}
        }
        (void)Clay_EndLayout();
        region("Local files", Clay_GetElementData(CLAY_ID("Local")), origin, true,
            [&] { file_pane(false, state.running); });
        region("Transfer direction", Clay_GetElementData(CLAY_ID("Direction")), origin, false,
            [&] { direction(state.running); });
        region("Remote files", Clay_GetElementData(CLAY_ID("Remote")), origin, true,
            [&] { file_pane(true, state.running); });
        region("Transfer status", Clay_GetElementData(CLAY_ID("Transfer")), origin, true,
            [&] { transfer_status(state.running); });
    }

    template<class Draw>
    void region(const char* name, Clay_ElementData data, ImVec2 origin, bool panel_frame, Draw draw)
    {
        const auto box = data.boundingBox;
        if (!data.found || box.width < 4 || box.height < 4)
            return;
        ImGui::SetCursorScreenPos({std::floor(origin.x + box.x), std::floor(origin.y + box.y)});
        const auto flags = panel_frame ? ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding : 0;
        if (ImGui::BeginChild(name, {std::floor(box.width), std::floor(box.height)}, flags,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
            draw();
        ImGui::EndChild();
    }

    void file_pane(bool remote, bool busy)
    {
        ImGui::PushFont(heading_font, font_pixels(19));
        ImGui::TextUnformatted(remote ? "Remote files" : "Local files");
        ImGui::PopFont();
        if (remote) {
            const auto* file = local_.find(local_.selected);
            ImGui::SameLine();
            ImGui::BeginDisabled(busy || !file || file->kind != Kind::file);
            if (button("Upload to URL")) {
                direct_upload_file_ = file->name;
                direct_upload_open_ = true;
            }
            ImGui::EndDisabled();
            if (!file || file->kind != Kind::file) {
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    ImGui::SetTooltip("Select a local file first.");
            }
        }
#ifndef _WIN32
        else {
            ImGui::SameLine();
            const auto* label = share_.state() == ShareState::running
                ? "Sharing###share-folder" : "Share folder###share-folder";
            if (button(label)) {
                share_open_ = true;
                share_copied_ = false;
                if (share_folder_.empty())
                    share_folder_ = path_text(local_dir_);
                share_addresses_ = share_addresses();
                if (std::find(share_addresses_.begin(), share_addresses_.end(), share_options_.address)
                        == share_addresses_.end())
                    share_options_.address = share_addresses_.front();
            }
        }
#endif

        auto& pane = remote ? remote_pane_ : local_;
        ImGui::BeginDisabled(busy || (remote ? !remote_ || remote_dir_ == "/" || remote_dir_ == "." || modules()
                                              : local_dir_.parent_path() == local_dir_));
        if (button("Up")) {
            if (remote)
                begin_browse(*remote_, parent_remote(remote_dir_));
            else
                open_local(local_dir_.parent_path());
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(busy || (remote && !remote_));
        if (button("Refresh")) {
            if (remote)
                begin_browse(*remote_, remote_dir_);
            else
                open_local(local_dir_);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1);
        if (remote) {
            auto path = remote_ ? display_text(remote_->authority
                + (modules() ? "" : "   " + remote_dir_)) : std::string{};
            ImGui::InputTextWithHint("##remote-path", "No remote folder open", &path,
                ImGuiInputTextFlags_ReadOnly | ImGuiInputTextFlags_ElideLeft);
            if (!path.empty())
                ImGui::SetItemTooltip("%s", path.c_str());
        } else {
            ImGui::BeginDisabled(busy);
            if (ImGui::InputText("##local-path", &local_address_,
                    ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_ElideLeft)) {
                try {
                    open_local(path_from_text(local_address_));
                } catch (const std::exception& error) {
                    message(error.what(), true);
                }
            }
            ImGui::SetItemTooltip("%s", local_address_.c_str());
            ImGui::EndDisabled();
        }

        const bool comparable = remote_ && !modules();
        const auto& other = remote ? local_ : remote_pane_;
        const bool is_module_list = remote && modules();
        const bool compact = ImGui::GetContentRegionAvail().x < 470 * dpi_scale;
        const float size_width = ImGui::CalcTextSize(compact ? "1024 MiB" : "1023.9 MiB").x + 4 * dpi_scale;
        const float age_width = ImGui::CalcTextSize("9999y ago").x + 4 * dpi_scale;
        const float sync_width = (std::max)((compact ? 66 : 84) * dpi_scale,
            ImGui::CalcTextSize("Only here").x + 4 * dpi_scale);
        const float minimum_table_width = ImGui::CalcTextSize("Filename").x + 23 * dpi_scale
            + size_width + age_width + sync_width + 8 * ImGui::GetStyle().CellPadding.x;
        const bool scroll_columns = !is_module_list && font_scale > 1.f
            && ImGui::GetContentRegionAvail().x < minimum_table_width;
        auto table_flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg
            | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_Resizable
            | ImGuiTableFlags_SizingStretchProp;
        if (scroll_columns)
            table_flags |= ImGuiTableFlags_ScrollX;
        if (!ImGui::BeginTable("Entries", is_module_list ? 1 : 4, table_flags, {0, -1},
                scroll_columns ? minimum_table_width : 0.f))
            return;
        ImGui::TableSetupScrollFreeze(scroll_columns ? 1 : 0, 1);
        ImGui::TableSetupColumn(is_module_list ? "Module" : "Name", ImGuiTableColumnFlags_WidthStretch, 1);
        if (!is_module_list) {
            ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, size_width);
            ImGui::TableSetupColumn("Modified", ImGuiTableColumnFlags_WidthFixed, age_width);
            ImGui::TableSetupColumn(compact ? "Sync" : "Sync status",
                ImGuiTableColumnFlags_WidthFixed, sync_width);
        }
        ImGui::TableHeadersRow();
        if (pane.reset_scroll) {
            ImGui::SetScrollY(0);
            pane.reset_scroll = false;
        }
        if (pane.entries.empty()) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            const char* empty = remote && !remote_ ? (busy ? "Connecting…" : "Connect to see remote files.")
                : is_module_list ? "No modules advertised." : "This folder is empty.";
            ImGui::TextColored(palette.muted, "%s", empty);
        }

        std::optional<std::string> open;
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(pane.entries.size()));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const auto& entry = pane.entries[row];
                ImGui::PushID(entry.name.data(), entry.name.data() + entry.name.size());
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                const auto pos = ImGui::GetCursorScreenPos();
                const auto width = ImGui::GetContentRegionAvail().x;
                const bool folder = entry.kind == Kind::directory || entry.kind == Kind::module;
                const auto flags = ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick
                    | ImGuiSelectableFlags_SelectOnNav;
                if (ImGui::Selectable("##entry", pane.selected == entry.name, flags,
                        {0, ImGui::GetTextLineHeight() + 4 * dpi_scale})) {
                    pane.selected = entry.name;
                    if (!busy && folder && (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)
                            || (ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_Enter))))
                        open = entry.name;
                }
                const auto label = display_text(entry.name);
                entry_icon(entry.kind, {pos.x + 2 * dpi_scale, pos.y + 2 * dpi_scale});
                auto* draw = ImGui::GetWindowDrawList();
                const ImVec4 clip(pos.x, pos.y, pos.x + width, pos.y + ImGui::GetTextLineHeight() + 4 * dpi_scale);
                std::string short_label = label;
                const float label_space = width - 23 * dpi_scale;
                if (ImGui::CalcTextSize(label.c_str()).x > label_space) {
                    const char* end = nullptr;
                    ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(),
                        (std::max)(1.f, label_space - ImGui::CalcTextSize("…").x),
                        0.f, label.c_str(), nullptr, &end);
                    short_label.assign(label.c_str(), end);
                    short_label += "…";
                }
                draw->AddText(nullptr, 0, {pos.x + 23 * dpi_scale, pos.y + 2 * dpi_scale},
                    ImGui::GetColorU32(entry.kind == Kind::other ? palette.muted : palette.text),
                    short_label.c_str(), nullptr, 0, &clip);
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)
                    || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible)) {
                    if (entry.kind == Kind::file || entry.kind == Kind::directory)
                        ImGui::SetTooltip("%s\nModified %s", label.c_str(), date_text(entry.modified).c_str());
                    else
                        ImGui::SetTooltip("%s%s", label.c_str(),
                            entry.kind == Kind::other ? "\nThis file type cannot be transferred here." : "");
                }
                if (!is_module_list) {
                    ImGui::TableNextColumn();
                    if (entry.kind == Kind::file) {
                        const auto size = size_text(static_cast<double>(entry.size), compact);
                        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (std::max)(0.f,
                            ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(size.c_str()).x));
                        ImGui::TextUnformatted(size.c_str());
                        ImGui::SetItemTooltip("%s", exact_size(entry.size).c_str());
                    } else {
                        ImGui::TextColored(palette.muted, "%s", entry.kind == Kind::directory ? "Folder" : "—");
                    }
                    ImGui::TableNextColumn();
                    if (entry.kind == Kind::file || entry.kind == Kind::directory) {
                        ImGui::TextUnformatted(age_text(entry.modified, now_).c_str());
                        ImGui::SetItemTooltip("%s", date_text(entry.modified).c_str());
                    }
                    ImGui::TableNextColumn();
                    comparison_label(compare(entry, other, comparable));
                }
                ImGui::PopID();
            }
        }
        ImGui::EndTable();

        if (open) {
            if (remote)
                begin_browse(*remote_, join_remote(remote_dir_, *open));
            else
                open_local(local_dir_ / path_from_text(*open));
        }
    }

    bool arrow(const char* label, const char* description, ImGuiDir dir, bool available)
    {
        ImGui::PushID(label);
        ImGui::BeginDisabled(!available);
        if (available) {
            ImGui::PushStyleColor(ImGuiCol_Button, palette.accent);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, palette.accent_hover);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, palette.accent_pressed);
            ImGui::PushStyleColor(ImGuiCol_Text, palette.on_accent);
        }
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {10 * dpi_scale, 10 * dpi_scale});
        const float frame = ImGui::GetFrameHeight();
        ImGui::SetCursorPosX((ImGui::GetWindowWidth() - frame) / 2);
        const bool pressed = ImGui::ArrowButton("##direction", dir);
        ImGui::PopStyleVar();
        if (available)
            ImGui::PopStyleColor(4);
        if (available)
            ImGui::SetItemTooltip("%s", description);
        ImGui::PushFont(heading_font, font_pixels(15));
        ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(label).x) / 2);
        ImGui::TextUnformatted(label);
        ImGui::PopFont();
        ImGui::EndDisabled();
        ImGui::PopID();
        return pressed;
    }

    void direction(bool busy)
    {
        const auto* left = local_.find(local_.selected);
        const auto* right = remote_pane_.find(remote_pane_.selected);
        const bool enabled = remote_ && !modules() && !busy && !local_dir_.empty();
        const auto eligible = [](const Entry* file, const Pane& other) {
            if (!file || file->kind != Kind::file)
                return false;
            const auto match = compare(*file, other, true);
            return match != Comparison::conflict && match != Comparison::same;
        };
        const auto height = ImGui::GetContentRegionAvail().y;
        const float rail_height = 2 * (20 * dpi_scale + 2 * ImGui::GetTextLineHeight())
            + ImGui::GetFrameHeight() + 4 * ImGui::GetStyle().ItemSpacing.y;
        ImGui::SetCursorPosY((std::max)(0.f, (height - rail_height) / 2));
        if (arrow("Download", "Download the selected remote file to the local folder.",
                ImGuiDir_Left, enabled && eligible(right, local_)))
            transfer(Action::download, *right);
        const auto* local_file = left && left->kind == Kind::file ? left : nullptr;
        const auto* remote_file = right && right->kind == Kind::file ? right : nullptr;
        if (local_file && !remote_file)
            remote_file = remote_pane_.find(local_file->name);
        if (remote_file && !local_file)
            local_file = local_.find(remote_file->name);
        const bool can_compare = enabled && local_file && remote_file
            && local_file->kind == Kind::file && remote_file->kind == Kind::file;
        const auto compare_width = ImGui::GetWindowWidth() - 8 * dpi_scale;
        ImGui::SetCursorPosX(4 * dpi_scale);
        ImGui::BeginDisabled(!can_compare);
        if (button("Compare", {compare_width, 0}))
            comparison_ = std::pair(*local_file, *remote_file);
        if (enabled && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip("Select two files, or one with an exact-name counterpart.");
        ImGui::EndDisabled();
        if (arrow("Upload", "Upload the selected local file to the remote folder.",
                ImGuiDir_Right, enabled && eligible(left, remote_pane_)))
            transfer(Action::upload, *left);
        if (busy) {
            const bool active = pending_ && pending_->action != Action::browse;
            ImGui::SetCursorPosY((std::max)(ImGui::GetCursorPosY(),
                height - ImGui::GetFrameHeight() - 8 * dpi_scale));
            ImGui::SetCursorPosX(4 * dpi_scale);
            if (button(active ? "Stop" : "Cancel", {compare_width, 0})) {
                operation_.cancel();
                message(active ? "Stopping transfer…" : "Cancelling…");
            }
            ImGui::SetItemTooltip("%s", active ? "Stop transfer" : "Cancel remote listing");
        }
    }

    void draw_comparison()
    {
        constexpr auto title = "Compare files";
        if (comparison_ && !ImGui::IsPopupOpen(title))
            ImGui::OpenPopup(title);
        ImGui::SetNextWindowSize({(std::min)(680 * dpi_scale, ImGui::GetMainViewport()->WorkSize.x - 32 * dpi_scale),
            280 * dpi_scale}, ImGuiCond_Appearing);
        if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_NoResize))
            return;
        const auto& [local, remote] = *comparison_;
        const bool same_name = local.name == remote.name;
        const auto row = [](const char* label, const std::string& left, const std::string& right,
                             bool emphasize_left, bool emphasize_right) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextColored(palette.muted, "%s", label);
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, emphasize_left ? palette.difference : palette.text);
            ImGui::TextWrapped("%s", left.c_str());
            ImGui::PopStyleColor();
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, emphasize_right ? palette.difference : palette.text);
            ImGui::TextWrapped("%s", right.c_str());
            ImGui::PopStyleColor();
        };
        const auto size = [](const Entry& entry) {
            const auto bytes = exact_size(entry.size);
            return entry.size < 1024 ? bytes
                : size_text(static_cast<double>(entry.size)) + "\n" + bytes;
        };
        const float table_height = ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing();
        if (ImGui::BeginTable("File metadata", 3, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg
                | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchSame, {0, table_height})) {
            ImGui::TableSetupColumn("Field", ImGuiTableColumnFlags_WidthFixed, 78 * dpi_scale);
            ImGui::TableSetupColumn("Local");
            ImGui::TableSetupColumn("Remote");
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableHeadersRow();
            row(same_name ? "Name" : "Name\nDiffers", comparison_name(local.name),
                comparison_name(remote.name), !same_name, !same_name);
            const int date_order = (local.modified > remote.modified) - (local.modified < remote.modified);
            row("Modified", date_text(local.modified) + "\n" + (date_order > 0 ? "Newer" : date_order < 0 ? "Older" : "Same time"),
                date_text(remote.modified) + "\n" + (date_order < 0 ? "Newer" : date_order > 0 ? "Older" : "Same time"),
                date_order > 0, date_order < 0);
            const int size_order = (local.size > remote.size) - (local.size < remote.size);
            row("Size", size(local) + "\n" + (size_order > 0 ? "Larger" : size_order < 0 ? "Smaller" : "Same size"),
                size(remote) + "\n" + (size_order < 0 ? "Larger" : size_order > 0 ? "Smaller" : "Same size"),
                size_order > 0, size_order < 0);
            ImGui::EndTable();
        }
        if (button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            ImGui::CloseCurrentPopup();
            comparison_.reset();
        }
        ImGui::EndPopup();
    }

    void transfer(Action action, const Entry& file)
    {
        const auto& destination = action == Action::download ? local_ : remote_pane_;
        const auto* existing = destination.find(file.name);
        if (action == Action::download) {
            if (!local_filename(file.name)) {
                message("This filesystem cannot represent the filename.", true);
                return;
            }
            const auto path = local_dir_ / path_from_text(file.name);
            std::error_code error;
            if (!existing && fs::exists(fs::symlink_status(path, error))) {
                message("A local file already uses this name with different capitalization. Refresh or rename it before downloading.", true);
                return;
            }
        }
        Request request{action, *remote_, remote_dir_, local_dir_, file.name};
        if (existing && existing->modified >= file.modified) {
            confirmation_ = std::move(request);
        } else {
            start(std::move(request), action == Action::download ? "Downloading…" : "Uploading…");
        }
    }

    void transfer_status(bool busy)
    {
        const bool active = busy && pending_ && pending_->action != Action::browse;
        const bool downloading = active && pending_->action == Action::download;
        if (!ImGui::BeginTable("Transfer layout", 3, ImGuiTableFlags_SizingStretchProp))
            return;
        ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthStretch, 4);
        ImGui::TableSetupColumn("Progress", ImGuiTableColumnFlags_WidthStretch, 2.5f);
        ImGui::TableSetupColumn("Rate", ImGuiTableColumnFlags_WidthStretch, 3.5f);
        ImGui::TableNextColumn();
        auto status = status_;
        if (active && !transfer_title_.empty())
            status += "  " + display_text(transfer_title_);
        float status_width = ImGui::GetContentRegionAvail().x;
        if (!details_.empty()) {
            if (button("Details"))
                show_details_ = true;
            ImGui::SameLine();
            status_width = ImGui::GetContentRegionAvail().x;
        }
        ImGui::AlignTextToFramePadding();
        line_text(display_text(status), status_width,
            error_ ? palette.error : downloading ? palette.transfer : palette.muted);

        ImGui::TableNextColumn();
        const auto progress = static_cast<float>(last_percent_) / 100.f;
        if (active || last_percent_ > 0) {
            if (active && animate_progress_ && progress > visible_progress_
                && progress - visible_progress_ > 0.002f) {
                const float step = 1.f - std::exp(-ImGui::GetIO().DeltaTime / 0.045f);
                visible_progress_ = std::lerp(visible_progress_, progress, step);
            } else {
                visible_progress_ = progress;
            }
            const auto label = std::to_string(last_percent_) + '%';
            const float text_space = ImGui::CalcTextSize("100%").x + ImGui::GetStyle().ItemSpacing.x;
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, active ? palette.progress : palette.accent);
            ImGui::ProgressBar(visible_progress_, {(std::max)(1.f, ImGui::GetContentRegionAvail().x - text_space), 0}, "");
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label.c_str());
        }

        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        const auto speed = "Download " + size_text(downloading ? rate_ : 0) + "/s";
        ImGui::TextColored(downloading ? palette.transfer : palette.muted, "%s", speed.c_str());
        ImGui::SameLine();
        const auto peak = (std::max)(1.f, *std::ranges::max_element(history_));
        ImGui::PushStyleColor(ImGuiCol_PlotLines, downloading ? palette.transfer : palette.muted);
        ImGui::PlotLines("##rate-history", history_.data(), static_cast<int>(history_.size()),
            static_cast<int>(rate_position_), nullptr, 0.f, peak,
            {ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight()});
        ImGui::PopStyleColor();
        if (received_ && last_action_ == Action::download)
            ImGui::SetItemTooltip("Download speed · Last 60 seconds\n%s received",
                size_text(static_cast<double>(received_)).c_str());
        else
            ImGui::SetItemTooltip("Download speed · Last 60 seconds");
        ImGui::EndTable();
    }

    void draw_prompt(const std::optional<Prompt>& prompt)
    {
        constexpr auto name = "Remote authentication";
        if (prompt && !ImGui::IsPopupOpen(name)) {
            erase_secret_bytes(secret_.data(), secret_.size());
            ImGui::OpenPopup(name);
        }
        const bool password = prompt && prompt->kind == PromptKind::password;
        float message_height = 0;
        if (prompt) {
            const auto& style = ImGui::GetStyle();
            const auto viewport = ImGui::GetMainViewport();
            const float width = (std::min)(480 * dpi_scale, viewport->WorkSize.x - 32 * dpi_scale);
            const float wrap = width - 2 * style.WindowPadding.x - style.ScrollbarSize;
            message_height = (std::min)(168 * dpi_scale,
                ImGui::CalcTextSize(prompt->text.c_str(), nullptr, false, wrap).y + 4 * dpi_scale);
            const float controls = ImGui::GetFrameHeightWithSpacing() * (password ? 3 : 2)
                + (password ? ImGui::GetTextLineHeightWithSpacing() : 0);
            ImGui::SetNextWindowSize({width, message_height + controls + 2 * style.WindowPadding.y});
        }
        if (!ImGui::BeginPopupModal(name, nullptr, ImGuiWindowFlags_NoResize))
            return;
        if (!prompt) {
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            return;
        }
        if (ImGui::BeginChild("Authentication message", {0, message_height}))
            ImGui::TextWrapped("%s", prompt->text.c_str());
        ImGui::EndChild();
        bool enter = false;
        if (password) {
            ImGui::TextUnformatted("Password");
            if (ImGui::IsWindowAppearing())
                ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(-1);
            enter = ImGui::InputText("##secret", secret_.data(), secret_.size(),
                ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
        }
        const auto label = password ? "Continue" : prompt->kind == PromptKind::trust ? "Trust host" : "OK";
        const bool submit = button(label) || enter;
        ImGui::SameLine();
        const bool cancel = button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);
        if (submit || cancel) {
            operation_.answer(submit && !cancel, password && submit ? secret_.data() : "");
            erase_secret_bytes(secret_.data(), secret_.size());
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void draw_settings()
    {
        constexpr auto title = "Settings";
        if (std::exchange(show_settings_, false))
            ImGui::OpenPopup(title);
        ImGui::SetNextWindowSize({456 * dpi_scale, 316 * dpi_scale}, ImGuiCond_Appearing);
        if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_NoResize))
            return;

        ImGui::PushFont(heading_font, font_pixels(19));
        ImGui::TextUnformatted(project_name);
        ImGui::PopFont();
        ImGui::TextUnformatted(copyright_notice);
        ImGui::TextUnformatted(version_line);
        ImGui::SeparatorText("Appearance");
        if (ImGui::BeginTable("Appearance controls", 2, ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Setting", ImGuiTableColumnFlags_WidthFixed,
                ImGui::CalcTextSize("Font size").x + 20 * dpi_scale);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Theme");
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            constexpr const char* modes[] = {"System", "Light", "Dark"};
            auto theme = static_cast<int>(preferences_.theme);
            if (imkit::Combo("##theme", &theme, modes, static_cast<int>(std::size(modes))))
                preferences_.theme = static_cast<ThemeMode>(theme);

            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Font size");
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            imkit::SliderInt("##font-size", &preferences_.font_size, Preferences::min_font,
                Preferences::max_font, "%d px", ImGuiSliderFlags_AlwaysClamp);
            ImGui::EndTable();
        }
        ImGui::SetCursorPosY(ImGui::GetCursorPosY()
            + (std::max)(0.f, ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeight()));
        if (button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    void draw_confirmation()
    {
        constexpr auto name = "Replace destination file?";
        if (confirmation_ && !ImGui::IsPopupOpen(name))
            ImGui::OpenPopup(name);
        ImGui::SetNextWindowSize({440 * dpi_scale, 0}, ImGuiCond_Appearing);
        if (!ImGui::BeginPopupModal(name, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            return;
        ImGui::TextWrapped("%s", display_text(confirmation_->file).c_str());
        ImGui::TextWrapped("The destination copy is as new as the selected file or newer.");
        if (button("Replace file")) {
            auto request = std::move(*confirmation_);
            confirmation_.reset();
            const auto action = request.action;
            start(std::move(request), action == Action::download ? "Downloading…" : "Uploading…");
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            confirmation_.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void draw_direct_upload()
    {
        constexpr auto title = "Upload to URL";
        const bool opening = std::exchange(direct_upload_open_, false);
        if (opening) {
            direct_upload_error_.clear();
            ImGui::OpenPopup(title);
        }
        const auto width = ImGui::GetMainViewport()->WorkSize.x - 24 * dpi_scale;
        ImGui::SetNextWindowSize({(std::min)(540 * dpi_scale, width), 0}, ImGuiCond_Appearing);
        if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            return;

        ImGui::TextUnformatted("File");
        line_text(display_text(direct_upload_file_), ImGui::GetContentRegionAvail().x, palette.muted);
        ImGui::Spacing();
        ImGui::TextUnformatted("Destination URL");
        ImGui::SetNextItemWidth(-1);
        if (opening)
            ImGui::SetKeyboardFocusHere();
        ImGui::InputTextWithHint("##upload-url", "rsync://user@host:8873/share/", &direct_upload_url_);
        ImGui::TextWrapped("A file with the same name can be replaced.");
        if (!direct_upload_error_.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, palette.error);
            ImGui::TextWrapped("%s", direct_upload_error_.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::Spacing();
        if (imkit::ActionButton("Upload")) {
            try {
                const auto first = direct_upload_url_.find_first_not_of(" \t");
                const auto last = direct_upload_url_.find_last_not_of(" \t");
                const auto url = first == std::string::npos ? std::string_view{}
                    : std::string_view(direct_upload_url_).substr(first, last - first + 1);
                if (!url.starts_with("rsync://"))
                    throw std::runtime_error("Enter an rsync:// URL with a module name.");
                auto remote = parse_remote(url);
                if (remote.path.empty() || remote.path.starts_with('/'))
                    throw std::runtime_error("Enter an rsync:// URL with a module name.");
                start({Action::upload, remote, remote.path, local_dir_, direct_upload_file_, false}, "Uploading…");
                ImGui::CloseCurrentPopup();
            } catch (const std::exception& error) {
                direct_upload_error_ = error.what();
            }
        }
        ImGui::SameLine();
        if (button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

#ifndef _WIN32
    void draw_share_settings()
    {
        ImGui::TextUnformatted("Folder");
        const auto& style = ImGui::GetStyle();
        ImGui::PushFont(heading_font, font_pixels(15));
        const float local_button = ImGui::CalcTextSize("Use local folder").x + 2 * style.FramePadding.x;
        ImGui::PopFont();
        ImGui::SetNextItemWidth(-local_button - style.ItemSpacing.x);
        ImGui::InputText("##share-folder", &share_folder_, ImGuiInputTextFlags_ElideLeft);
        ImGui::SameLine();
        if (button("Use local folder"))
            share_folder_ = path_text(local_dir_);

        ImGui::Spacing();
        ImGui::TextUnformatted("Access");
        constexpr const char* modes[] = {"Read only", "Read/write", "Blind upload"};
        auto mode = static_cast<int>(share_options_.access);
        ImGui::SetNextItemWidth(-1);
        if (imkit::Combo("##share-access", &mode, modes, static_cast<int>(std::size(modes))))
            share_options_.access = static_cast<ShareAccess>(mode);
        if (share_options_.access == ShareAccess::blind_upload)
            ImGui::TextWrapped("Guests can upload and replace files. Listing, downloads, and --delete are blocked.");

        ImGui::Spacing();
        const auto preview = share_options_.address == "127.0.0.1"
            ? "This computer only" : share_options_.address.c_str();
        if (ImGui::BeginTable("Share endpoint", 2, ImGuiTableFlags_SizingStretchProp
                | ImGuiTableFlags_NoPadOuterX)) {
            ImGui::TableSetupColumn("Listen on", ImGuiTableColumnFlags_WidthStretch, 3.f);
            ImGui::TableSetupColumn("Port", ImGuiTableColumnFlags_WidthStretch, 1.f);
            ImGui::TableNextColumn();
            ImGui::TextUnformatted("Listen on");
            ImGui::TableNextColumn();
            ImGui::TextUnformatted("Port");
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            if (imkit::BeginCombo("##share-address", preview)) {
                for (const auto& address : share_addresses_) {
                    if (imkit::Selectable(address == "127.0.0.1" ? "This computer only" : address.c_str(),
                            address == share_options_.address))
                        share_options_.address = address;
                }
                imkit::EndCombo();
            }
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            ImGui::InputInt("##share-port", &share_options_.port, 0, 0);
            ImGui::EndTable();
        }
        if (share_options_.address != "127.0.0.1")
            ImGui::TextWrapped("Rsync transfers are unencrypted. Use a trusted network.");

        ImGui::Spacing();
        if (imkit::Checkbox("Protect with a password", &share_protected_) && !share_protected_)
            erase_secret_bytes(share_password_.data(), share_password_.size());
        if (share_protected_) {
            ImGui::TextUnformatted("Password");
            ImGui::SetNextItemWidth(-1);
            ImGui::InputText("##share-password", share_password_.data(), share_password_.size(),
                ImGuiInputTextFlags_Password | ImGuiInputTextFlags_NoUndoRedo);
        }

        ImGui::Spacing();
        ImGui::BeginDisabled(share_folder_.empty() || (share_protected_ && !share_password_[0]));
        if (imkit::ActionButton("Start sharing")) {
            share_error_.clear();
            try {
                share_options_.folder = path_from_text(share_folder_);
                const std::string_view password = share_protected_ ? share_password_.data() : "";
                share_.start(share_options_, password);
                erase_secret_bytes(share_password_.data(), share_password_.size());
                share_copied_ = false;
            } catch (const std::exception& error) {
                share_error_ = error.what();
            }
        }
        ImGui::EndDisabled();
    }

    void draw_share()
    {
        if (!share_open_)
            return;
        const auto* viewport = ImGui::GetMainViewport();
        const auto center = viewport->GetWorkCenter();
        const auto width = (std::min)(520 * dpi_scale, viewport->WorkSize.x - 24 * dpi_scale);
        ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, {.5f, .5f});
        ImGui::SetNextWindowSizeConstraints({width, 0}, {width, viewport->WorkSize.y - 24 * dpi_scale});
        if (ImGui::Begin("Share folder", &share_open_,
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) {
            const auto state = share_.state();
            if (state == ShareState::stopped) {
                draw_share_settings();
            } else {
                if (state == ShareState::running) {
                    ImGui::TextColored(palette.match, "Sharing");
                    ImGui::TextWrapped("%s", display_text(share_folder_).c_str());
                    ImGui::Spacing();
                    ImGui::TextUnformatted("Share URL");
                    auto url = share_.url();
                    ImGui::SetNextItemWidth(-1);
                    ImGui::InputText("##share-url", &url, ImGuiInputTextFlags_ReadOnly
                        | ImGuiInputTextFlags_AutoSelectAll);
                    if (button(share_copied_ ? "Copied###copy-url" : "Copy URL###copy-url")) {
                        ImGui::SetClipboardText(url.c_str());
                        share_copied_ = true;
                    }
                    ImGui::TextWrapped("Sharing stays active until you stop it or quit Rsync4All.");
                } else {
                    ImGui::TextUnformatted(state == ShareState::starting ? "Starting share…" : "Stopping share…");
                }
                ImGui::Spacing();
                ImGui::BeginDisabled(state == ShareState::stopping);
                if (button("Stop sharing"))
                    share_.stop();
                ImGui::EndDisabled();
            }
            const auto& error = share_error_.empty() ? share_.error() : share_error_;
            if (!error.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, palette.error);
                ImGui::TextWrapped("%s", error.c_str());
                ImGui::PopStyleColor();
            }
        }
        ImGui::End();
        if (!share_open_)
            erase_secret_bytes(share_password_.data(), share_password_.size());
    }
#endif

    void draw_details()
    {
        // The button lives in a Clay child window, but the dialog is owned by the workspace.
        if (show_details_) {
            ImGui::OpenPopup("Rsync details");
            show_details_ = false;
        }
        ImGui::SetNextWindowSize({580 * dpi_scale, 300 * dpi_scale}, ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal("Rsync details")) {
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextMultiline("##error-output", &details_, {-1, -ImGui::GetFrameHeightWithSpacing()},
                ImGuiInputTextFlags_ReadOnly);
            if (button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }

    Preferences& preferences_;
    std::vector<std::byte> arena_;
    Pane local_, remote_pane_;
    fs::path local_dir_;
    std::optional<Remote> remote_;
    std::string address_, local_address_, remote_dir_;
    std::string status_ = "Enter a host to connect.";
    std::string transfer_title_, details_;
    std::string direct_upload_url_, direct_upload_file_, direct_upload_error_;
    bool direct_upload_open_ = false;
#ifndef _WIN32
    ShareServer share_;
    ShareOptions share_options_;
    std::vector<std::string> share_addresses_;
    std::string share_folder_, share_error_;
    std::array<char, share_password_capacity> share_password_{};
    bool share_open_ = false;
    bool share_protected_ = false;
    bool share_copied_ = false;
#endif
    bool error_ = false;
    bool show_details_ = false;
    bool show_settings_ = false;
    bool keep_message_ = false;
    std::optional<Request> pending_, confirmation_;
    std::optional<std::pair<Entry, Entry>> comparison_;
    std::array<char, 255> secret_{};
    std::array<float, 60> history_{};
    std::size_t rate_position_ = 0;
    float rate_ = 0;
    int last_percent_ = 0;
    float visible_progress_ = 0;
    bool animate_progress_ = false;
    std::uint64_t received_ = 0, last_bytes_ = 0;
    std::chrono::sys_seconds now_{};
    Clock::time_point last_sample_{};
    Action last_action_ = Action::browse;
    Operation operation_;
};

std::unique_ptr<App> app;

} // namespace

void load_fonts()
{
#ifdef _WIN32
    const auto module = GetModuleHandleW(nullptr);
    const auto load = [&](int id) -> ImFont* {
        const auto resource = FindResourceW(module, MAKEINTRESOURCEW(id), RT_RCDATA);
        const auto data = resource ? LockResource(LoadResource(module, resource)) : nullptr;
        if (!data)
            return nullptr;
        ImFontConfig config;
        config.FontDataOwnedByAtlas = false;
        return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(
            data, static_cast<int>(SizeofResource(module, resource)), 15, &config);
    };
    ImGui::GetIO().FontDefault = load(101);
    heading_font = load(102);
#else
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;
    auto& io = ImGui::GetIO();
    io.FontDefault = io.Fonts->AddFontFromMemoryTTF(
        const_cast<unsigned char*>(inter_regular), sizeof inter_regular, 15, &config);
    heading_font = io.Fonts->AddFontFromMemoryTTF(
        const_cast<unsigned char*>(inter_semibold), sizeof inter_semibold, 15, &config);
#endif
}

void apply_theme(float scale, int font_size, bool dark)
{
    dpi_scale = scale;
    font_scale = static_cast<float>(font_size) / Preferences::default_font;
    palette = dark ? dark_palette : light_palette;
    auto theme = imkit::MakeBrandTheme({.canvas = palette.canvas, .surface = palette.surface,
        .text = palette.text, .accent = palette.accent, .raised = palette.raised,
        .border = palette.border, .textSecondary = palette.muted, .success = palette.match,
        .warning = palette.transfer, .error = palette.error});
    imkit::SetCornerStyle(theme, imkit::CornerStyle::Soft);
    imkit::ApplyTheme(theme, scale);

    auto& style = ImGui::GetStyle();
    style.FontScaleDpi = 1;
    style.FontSizeBase = font_pixels(15);
    style.WindowPadding = {14 * scale, 10 * scale};
    style.ItemSpacing = {8 * scale, 7 * scale};
    style.CellPadding = {6 * scale, 5 * scale};
    style.FramePadding = {10 * scale, 7 * scale};
    style.ChildBorderSize = 1;
    style.Colors[ImGuiCol_WindowBg] = palette.canvas;
    style.Colors[ImGuiCol_ChildBg] = palette.surface;
    style.Colors[ImGuiCol_PopupBg] = palette.surface;
    style.Colors[ImGuiCol_Border] = palette.border;
    style.Colors[ImGuiCol_TableHeaderBg] = palette.header;
    style.Colors[ImGuiCol_TableBorderLight] = palette.divider;
    style.Colors[ImGuiCol_TableRowBg] = palette.surface;
    style.Colors[ImGuiCol_TableRowBgAlt] = palette.row;
    style.Colors[ImGuiCol_FrameBg] = palette.raised;
    style.Colors[ImGuiCol_PlotLines] = palette.muted;
    style.Colors[ImGuiCol_PlotLinesHovered] = palette.text;
    style.Colors[ImGuiCol_PlotHistogram] = palette.accent;
}

void start_app(const fs::path& local_directory, Preferences& preferences)
{
    app = std::make_unique<App>(local_directory, preferences);
}

void draw_app()
{
    app->draw();
}

void stop_app()
{
    app.reset();
}

} // namespace desktop
