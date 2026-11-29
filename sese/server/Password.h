//
// Created by Student on 06.10.2026.
//

#pragma once

#include <string>

// соль и хэш пароля в виде сырых байтов
struct PasswordHash {
    std::string salt;
    std::string hash;
};

// генерирует случайную соль и считает PBKDF2-HMAC-SHA256
[[nodiscard]] bool hashPassword(const std::string& password, PasswordHash& result);

// сравнивает пароль с сохранёнными солью и хэшем за постоянное время
[[nodiscard]] bool verifyPassword(const std::string& password, const std::string& salt, const std::string& hash);
