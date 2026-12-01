// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "operation.h"

namespace desktop {

void erase_secret_bytes(char* data, std::size_t size);
void erase_secret(std::string& secret);
bool ssh_account_password(std::string_view prompt);
bool password_rejected(unsigned exit_code, std::string_view error, bool ssh);
std::vector<std::string> arguments(const Request& request, std::string ssh_command);

} // namespace desktop
