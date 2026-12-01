#include "app.h"
#include "browse.h"
#include "operation.h"

#include "clay.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include <imkit/theme.h>
#include <imkit/widgets.h>

#include <windows.h>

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

const ImVec4 ink = color(0x030b20), navy = color(0x082952), panel = color(0x071833);
const ImVec4 warm = color(0xfffefa), sky = color(0x4f97e9), soft = color(0xb0d3f1);
const ImVec4 gold = color(0xffb604), green = color(0x8bdeb2), red = color(0xffa0aa);
const ImVec4 different = color(0xc1b8ff);
const ImVec4 line = color(0x2a476c), raised = color(0x11294a);
float dpi_scale = 1.f;
ImFont* heading_font = nullptr;

std::string display_text(std::string_view value)
{
    std::string text(value);
    for (auto& c : text) {
        if (static_cast<unsigned char>(c) < 32 || c == 127)
            c = ' ';
    }
    return text;
}

std::string size_text(double bytes)
{
    constexpr const char* units[] = {"B", "KiB", "MiB", "GiB", "TiB", "PiB"};
    std::size_t unit = 0;
    while (bytes >= 1024 && unit + 1 < std::size(units)) {
        bytes /= 1024;
        ++unit;
    }
    char text[40];
    std::snprintf(text, sizeof text, unit == 0 ? "%.0f %s" : "%.1f %s", bytes, units[unit]);
    return text;
}

std::string date_text(std::chrono::sys_seconds time)
{
    const auto seconds = static_cast<std::time_t>(time.time_since_epoch().count());
    std::tm local{};
    if (localtime_s(&local, &seconds))
        return "Unavailable";
    char text[24];
    std::strftime(text, sizeof text, "%Y-%m-%d %H:%M", &local);
    return text;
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
    case Comparison::same:    ImGui::TextColored(green, "Matches"); break;
    case Comparison::differs: ImGui::TextColored(different, "Different"); break;
    case Comparison::here:    ImGui::TextColored(soft, "Only here"); break;
    case Comparison::conflict:ImGui::TextColored(red, "Conflict"); break;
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
    const auto stroke = ImGui::GetColorU32(kind == Kind::file ? soft : sky);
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
    explicit App(const fs::path& directory)
    {
        arena_.resize(Clay_MinMemorySize());
        auto arena = Clay_CreateArenaWithCapacityAndMemory(arena_.size(), arena_.data());
        Clay_Initialize(arena, {1200, 800}, {});
        open_local(directory);
    }

    void draw()
    {
        poll();
        const auto state = operation_.state();
        const auto* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::Begin("Workspace", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove
            | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar);

        connection_bar(state.running);
        draw_workspace(state);
        draw_prompt(state.prompt);
        draw_confirmation();
        draw_details();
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
            last_action_ = request.action;
            transfer_title_ = request.file;
        }
        operation_.start(std::move(request));
    }

    void open_local(const fs::path& directory, bool report_error = true)
    {
        try {
            if (!directory.is_absolute())
                throw std::runtime_error("Enter a full Windows folder path.");
            auto normalized = directory.lexically_normal();
            auto entries = list_local(normalized);
            local_.replace(std::move(entries), local_dir_ != normalized);
            local_dir_ = std::move(normalized);
        } catch (const std::exception& error) {
            if (report_error)
                message(error.what(), true);
        }
        local_address_ = utf8(local_dir_.native());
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
            if (request->action == Action::upload)
                begin_browse(*remote_, remote_dir_, true);
        }
    }

    void connection_bar(bool busy)
    {
        ImGui::PushFont(heading_font, 23 * dpi_scale);
        ImGui::TextUnformatted("rsync4all");
        ImGui::PopFont();
        ImGui::SameLine(0, 23 * dpi_scale);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(soft, "Host");
        ImGui::SameLine();
        const auto& style = ImGui::GetStyle();
        const float action_width = 84 * dpi_scale + style.ItemSpacing.x
            + (remote_ ? ImGui::CalcTextSize("Disconnect").x + 2 * style.FramePadding.x
                + style.ItemSpacing.x : 0);
        ImGui::SetNextItemWidth((std::max)(150.f, ImGui::GetContentRegionAvail().x - action_width));
        ImGui::BeginDisabled(busy);
        const bool enter = ImGui::InputTextWithHint("##host",
            "ssh://user@host  or  rsync://user@host/", &address_, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (imkit::Button("Connect", {84 * dpi_scale, 0}) || enter)
            connect();
        if (remote_) {
            ImGui::SameLine();
            if (imkit::Button("Disconnect")) {
                remote_.reset();
                remote_dir_.clear();
                remote_pane_.replace({}, true);
                message("Disconnected.");
            }
        }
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
        const float rail = (area.x < 1000 * dpi_scale ? 83.f : 98.f) * dpi_scale;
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
            CLAY({.id = CLAY_ID("Transfer"), .layout = {.sizing = {grow, CLAY_SIZING_FIXED(128 * dpi_scale)}}}) {}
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
        ImGui::PushFont(heading_font, 19 * dpi_scale);
        ImGui::TextUnformatted(remote ? "Remote files" : "Local files");
        ImGui::PopFont();

        auto& pane = remote ? remote_pane_ : local_;
        ImGui::BeginDisabled(busy || (remote ? !remote_ || remote_dir_ == "/" || remote_dir_ == "." || modules()
                                              : local_dir_.parent_path() == local_dir_));
        if (imkit::Button("Up")) {
            if (remote)
                begin_browse(*remote_, parent_remote(remote_dir_));
            else
                open_local(local_dir_.parent_path());
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(busy || (remote && !remote_));
        if (imkit::Button("Refresh")) {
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
                    open_local(fs::path(wide(local_address_)));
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
        const auto table_flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg
            | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_Resizable
            | ImGuiTableFlags_SizingStretchProp;
        if (!ImGui::BeginTable("Entries", is_module_list ? 1 : 4, table_flags, {0, -1}))
            return;
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn(is_module_list ? "Module" : "Name", ImGuiTableColumnFlags_WidthStretch, 1);
        if (!is_module_list) {
            ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, (compact ? 44 : 77) * dpi_scale);
            ImGui::TableSetupColumn("Modified", ImGuiTableColumnFlags_WidthFixed, (compact ? 85 : 140) * dpi_scale);
            ImGui::TableSetupColumn(compact ? "Sync" : "Sync status",
                ImGuiTableColumnFlags_WidthFixed, (compact ? 66 : 84) * dpi_scale);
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
            ImGui::TextColored(soft, "%s", empty);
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
                    ImGui::GetColorU32(entry.kind == Kind::other ? soft : warm),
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
                    if (entry.kind == Kind::file)
                        ImGui::TextUnformatted(size_text(static_cast<double>(entry.size)).c_str());
                    ImGui::TableNextColumn();
                    if (entry.kind == Kind::file || entry.kind == Kind::directory) {
                        const auto date = date_text(entry.modified);
                        ImGui::TextUnformatted(compact ? date.substr(0, 10).c_str() : date.c_str());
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
                open_local(local_dir_ / wide(*open));
        }
    }

    bool arrow(const char* label, const char* description, ImGuiDir dir, bool available)
    {
        ImGui::PushID(label);
        ImGui::BeginDisabled(!available);
        if (available) {
            ImGui::PushStyleColor(ImGuiCol_Button, sky);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, color(0x78b8f4));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, color(0x3791db));
            ImGui::PushStyleColor(ImGuiCol_Text, ink);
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
        ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(label).x) / 2);
        ImGui::TextUnformatted(label);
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
        ImGui::SetCursorPosY((std::max)(0.f, height / 2 - 57 * dpi_scale));
        if (arrow("Download", "Download the selected remote file to the local folder.",
                ImGuiDir_Left, enabled && eligible(right, local_)))
            transfer(Action::download, *right);
        ImGui::Dummy({0, 9 * dpi_scale});
        if (arrow("Upload", "Upload the selected local file to the remote folder.",
                ImGuiDir_Right, enabled && eligible(left, remote_pane_)))
            transfer(Action::upload, *left);
    }

    void transfer(Action action, const Entry& file)
    {
        const auto& destination = action == Action::download ? local_ : remote_pane_;
        const auto* existing = destination.find(file.name);
        if (action == Action::download) {
            if (!windows_filename(file.name)) {
                message("Windows cannot represent this filename.", true);
                return;
            }
            const auto path = local_dir_ / wide(file.name);
            if (!existing && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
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
        if (!ImGui::BeginTable("Transfer layout", 2, ImGuiTableFlags_SizingStretchSame))
            return;
        ImGui::TableNextColumn();
        ImGui::TextUnformatted("Transfer");
        if (busy) {
            ImGui::SameLine();
            if (imkit::Button(active ? "Stop" : "Cancel")) {
                operation_.cancel();
                message(active ? "Stopping transfer…" : "Cancelling…");
            }
        }
        if (!details_.empty()) {
            ImGui::SameLine();
            if (imkit::Button("Details"))
                show_details_ = true;
        }
        const auto progress = static_cast<float>(last_percent_) / 100.f;
        const ImVec4 tint = error_ ? red : downloading ? gold : soft;
        if (!transfer_title_.empty() && (active || !busy)) {
            const auto filename = display_text(transfer_title_);
            ImGui::TextColored(tint, "%s", filename.c_str());
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", filename.c_str());
        }
        ImGui::PushTextWrapPos();
        ImGui::TextColored(error_ ? red : soft, "%s", status_.c_str());
        ImGui::PopTextWrapPos();
        if (active || last_percent_ > 0) {
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, active ? gold : sky);
            ImGui::ProgressBar(progress, {ImGui::GetContentRegionAvail().x, 0});
            ImGui::PopStyleColor();
        }

        ImGui::TableNextColumn();
        ImGui::TextUnformatted("Download speed");
        ImGui::SameLine();
        const auto speed = size_text(downloading ? rate_ : 0) + "/s";
        ImGui::TextColored(downloading ? gold : soft, "%s", speed.c_str());
        if (received_ && last_action_ == Action::download) {
            ImGui::SameLine();
            ImGui::TextColored(soft, "·  %s received", size_text(static_cast<double>(received_)).c_str());
        }
        const auto peak = (std::max)(1.f, *std::ranges::max_element(history_));
        ImGui::PushStyleColor(ImGuiCol_PlotLines, downloading ? gold : soft);
        ImGui::PlotLines("##rate-history", history_.data(), static_cast<int>(history_.size()),
            static_cast<int>(rate_position_), "Last 60 seconds", 0.f, peak,
            {ImGui::GetContentRegionAvail().x, 53 * dpi_scale});
        ImGui::PopStyleColor();
        ImGui::EndTable();
    }

    void draw_prompt(const std::optional<Prompt>& prompt)
    {
        constexpr auto name = "Remote authentication";
        if (prompt && !ImGui::IsPopupOpen(name)) {
            SecureZeroMemory(secret_.data(), secret_.size());
            ImGui::OpenPopup(name);
        }
        ImGui::SetNextWindowSize({485 * dpi_scale, 0}, ImGuiCond_Appearing);
        if (!ImGui::BeginPopupModal(name, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            return;
        if (!prompt) {
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            return;
        }
        ImGui::TextWrapped("%s", prompt->text.c_str());
        const bool password = prompt->kind == PromptKind::password;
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
        const bool submit = imkit::Button(label) || enter;
        ImGui::SameLine();
        const bool cancel = imkit::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape);
        if (submit || cancel) {
            operation_.answer(submit && !cancel, password && submit ? secret_.data() : "");
            SecureZeroMemory(secret_.data(), secret_.size());
            ImGui::CloseCurrentPopup();
        }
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
        if (imkit::Button("Replace file")) {
            auto request = std::move(*confirmation_);
            confirmation_.reset();
            const auto action = request.action;
            start(std::move(request), action == Action::download ? "Downloading…" : "Uploading…");
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (imkit::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            confirmation_.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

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
            if (imkit::Button("Close") || ImGui::IsKeyPressed(ImGuiKey_Escape))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }

    std::vector<std::byte> arena_;
    Pane local_, remote_pane_;
    fs::path local_dir_;
    std::optional<Remote> remote_;
    std::string address_, local_address_, remote_dir_;
    std::string status_ = "Enter a host to connect.";
    std::string transfer_title_, details_;
    bool error_ = false;
    bool show_details_ = false;
    bool keep_message_ = false;
    std::optional<Request> pending_, confirmation_;
    std::array<char, 255> secret_{};
    std::array<float, 60> history_{};
    std::size_t rate_position_ = 0;
    float rate_ = 0;
    int last_percent_ = 0;
    std::uint64_t received_ = 0, last_bytes_ = 0;
    Clock::time_point last_sample_{};
    Action last_action_ = Action::browse;
    Operation operation_;
};

std::unique_ptr<App> app;

} // namespace

void load_fonts()
{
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
}

void apply_theme(float scale)
{
    dpi_scale = scale;
    auto theme = imkit::MakeBrandTheme({.canvas = ink, .surface = panel, .text = warm,
        .accent = sky, .raised = raised, .border = line, .textSecondary = soft,
        .success = green, .warning = gold, .error = red});
    imkit::SetCornerStyle(theme, imkit::CornerStyle::Soft);
    imkit::ApplyTheme(theme, scale);

    auto& style = ImGui::GetStyle();
    style.FontScaleDpi = 1;
    style.FontSizeBase = 15 * scale;
    style.WindowPadding = {14 * scale, 10 * scale};
    style.ItemSpacing = {8 * scale, 7 * scale};
    style.CellPadding = {6 * scale, 5 * scale};
    style.FramePadding = {8 * scale, 5 * scale};
    style.ChildBorderSize = 1;
    style.Colors[ImGuiCol_WindowBg] = ink;
    style.Colors[ImGuiCol_ChildBg] = panel;
    style.Colors[ImGuiCol_PopupBg] = panel;
    style.Colors[ImGuiCol_Border] = line;
    style.Colors[ImGuiCol_TableHeaderBg] = navy;
    style.Colors[ImGuiCol_TableBorderLight] = color(0x162945);
    style.Colors[ImGuiCol_TableRowBg] = panel;
    style.Colors[ImGuiCol_TableRowBgAlt] = color(0x0b1d39);
    style.Colors[ImGuiCol_FrameBg] = raised;
    style.Colors[ImGuiCol_PlotLines] = soft;
    style.Colors[ImGuiCol_PlotLinesHovered] = warm;
    style.Colors[ImGuiCol_PlotHistogram] = sky;
}

void start_app(const fs::path& local_directory)
{
    app = std::make_unique<App>(local_directory);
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
