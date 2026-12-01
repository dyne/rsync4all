#pragma once

#include "preferences.h"

namespace desktop {

void load_fonts();
void apply_theme(float scale, int font_size, bool dark);
void start_app(const std::filesystem::path& local_directory, Preferences& preferences);
void draw_app();
void stop_app();

} // namespace desktop
