#pragma once

#include <filesystem>

namespace desktop {

void load_fonts();
void apply_theme(float scale);
void start_app(const std::filesystem::path& local_directory);
void draw_app();
void stop_app();

} // namespace desktop
