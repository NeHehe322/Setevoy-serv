//
// Created by Student on 06.10.2026.
//

#include "Password.h"

#include <windows.h>
#include <bcrypt.h>

#pragma comment(lib, "bcrypt.lib")

namespace {
    constexpr ULONG SALT_SIZE = 322;   // байт случайной соли
    constexpr ULONG HASH_SIZE = 32;   // байт хэша (SHA-256)
    constexpr ULONG ITERATIONS = 100000; // замедляет перебор паролей

    // PBKDF2-HMAC-SHA256, реализация из Windows CNG
    bool deriveKey(const std::string& password, const std::string& salt, std::string& key) {
        BCRYPT_ALG_HANDLE algorithm = nullptr;
        NTSTATUS status = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr,
                                                      BCRYPT_ALG_HANDLE_HMAC_FLAG);
        if (status < 0) {
            return false;
        }

        key.assign(HASH_SIZE, '\0');
        status = BCryptDeriveKeyPBKDF2(algorithm,
                                       (PUCHAR)password.data(), (ULONG)password.size(),
                                       (PUCHAR)salt.data(), (ULONG)salt.size(),
                                       ITERATIONS,
                                       (PUCHAR)key.data(), HASH_SIZE,
                                       0);

        BCryptCloseAlgorithmProvider(algorithm, 0);

        if (status < 0) {
            key.clear();
            return false;
        }

        return true;
    }
}

bool hashPassword(const std::string& password, PasswordHash& result) {
    result = {};

    std::string salt(SALT_SIZE, '\0');
    if (BCryptGenRandom(nullptr, (PUCHAR)salt.data(), SALT_SIZE, BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) {
        return false;
    }

    std::string key;
    if (!deriveKey(password, salt, key)) {
        return false;
    }

    result.salt = salt;
    result.hash = key;
    return true;
}

bool verifyPassword(const std::string& password, const std::string& salt, const std::string& hash) {
    std::string key;
    if (!deriveKey(password, salt, key) || key.size() != hash.size()) {
        return false;
    }

    // сравнение за постоянное время, чтобы по времени ответа нельзя было подбирать хэш побайтово
    unsigned char difference = 0;
    for (size_t i = 0; i < key.size(); ++i) {
        difference |= (unsigned char)(key[i] ^ hash[i]);
    }

    return difference == 0;
}
