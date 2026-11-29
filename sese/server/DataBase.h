//
// Created by Student on 06.10.2026.
//

#pragma once

#include "sqlite3.h"
#include <string>

// результат проверки логина и пароля
enum class AuthResult {
    Error,
    SignedIn,
    Registered,
    InvalidPassword
};

[[nodiscard]] int open_db();
[[nodiscard]] int create_table();
[[nodiscard]] AuthResult checkAuth(const std::string& login, const std::string& password, std::string& response);