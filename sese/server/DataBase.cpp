//
// Created by Student on 06.10.2026.
//

#include "DataBase.h"
#include "Password.h"

#include <mutex>
#include <utility>
#include <vector>
#include <fmt/format.h>
#include <fmt/color.h>

#define DEBUG

namespace {
    const fmt::text_style errorStyle = fmt::fg(fmt::color::red) | fmt::emphasis::bold;
    const fmt::text_style successStyle = fmt::fg(fmt::color::green);
}

const std::string USERS_TABLE =
        "CREATE TABLE IF NOT EXISTS USERS("
        "ID            INTEGER PRIMARY KEY AUTOINCREMENT, "
        "LOGIN         TEXT NOT NULL UNIQUE, "
        "SALT          BLOB NOT NULL, "
        "PASSWORD_HASH BLOB NOT NULL);";

void print() {
    fmt::println("{}", SQLITE_VERSION);
}

sqlite3 *db;

// одно соединение sqlite3 используется всеми потоками клиентов, поэтому доступ к нему сериализуем
std::mutex dbMutex;

int open_db() {
    int result = sqlite3_open("example.db", &db);
    return result;
}

// есть ли у таблицы колонка с таким именем
bool hasColumn(const std::string &table, const std::string &column) {
    std::string sql = "PRAGMA table_info(" + table + ");";
    sqlite3_stmt *stmt;

    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, NULL) != SQLITE_OK) {
        return false;
    }

    bool found = false;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *name = (const char*)sqlite3_column_text(stmt, 1);
        if (name != NULL && column == name) {
            found = true;
            break;
        }
    }

    sqlite3_finalize(stmt);
    return found;
}

// вставляет нового пользователя; возвращает SQLITE_DONE при успехе
int insertUser(const std::string &login, const PasswordHash &passwordHash) {
    std::lock_guard<std::mutex> lock(dbMutex);

    std::string sql = "INSERT INTO USERS (LOGIN, SALT, PASSWORD_HASH) VALUES (?, ?, ?);";
    sqlite3_stmt *stmt;

    int result = sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, NULL);
    if (result != SQLITE_OK) {
#ifdef DEBUG
        fmt::print(errorStyle, "error while formating insertStmt {}\n", sqlite3_errmsg(db));
#endif
        return result;
    }

    result = sqlite3_bind_text(stmt, 1, login.c_str(), -1, SQLITE_TRANSIENT);
    if (result == SQLITE_OK) {
        result = sqlite3_bind_blob(stmt, 2, passwordHash.salt.data(), (int)passwordHash.salt.size(), SQLITE_TRANSIENT);
    }
    if (result == SQLITE_OK) {
        result = sqlite3_bind_blob(stmt, 3, passwordHash.hash.data(), (int)passwordHash.hash.size(), SQLITE_TRANSIENT);
    }
    if (result == SQLITE_OK) {
        result = sqlite3_step(stmt);
    }

    sqlite3_finalize(stmt);
    return result;
}

// читает соль и хэш по логину; found == true, если пользователь существует
bool selectCredentials(const std::string &login, std::string &salt, std::string &hash, bool &found) {
    std::lock_guard<std::mutex> lock(dbMutex);
    found = false;

    std::string sql = "SELECT SALT, PASSWORD_HASH FROM USERS WHERE LOGIN = ?;";
    sqlite3_stmt *stmt;

    int result = sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, NULL);
    if (result != SQLITE_OK) {
#ifdef DEBUG
        fmt::print(errorStyle, "error while formating stmt {}\n", sqlite3_errmsg(db));
#endif
        return false;
    }

    // подстановка логина вместо плейсхолдера (?), SQLITE_TRANSIENT - копирование значения во избежание его изменения за время ожидания
    result = sqlite3_bind_text(stmt, 1, login.c_str(), -1, SQLITE_TRANSIENT);
    if (result != SQLITE_OK) {
#ifdef DEBUG
        fmt::print(errorStyle, "error while binding text {}\n", sqlite3_errmsg(db));
#endif
        sqlite3_finalize(stmt);
        return false;
    }

    result = sqlite3_step(stmt);
    if (result == SQLITE_ROW) {
        const void *saltData = sqlite3_column_blob(stmt, 0);
        const void *hashData = sqlite3_column_blob(stmt, 1);

        if (saltData == NULL || hashData == NULL) {
            sqlite3_finalize(stmt);
            return false;
        }

        salt.assign((const char*)saltData, sqlite3_column_bytes(stmt, 0));
        hash.assign((const char*)hashData, sqlite3_column_bytes(stmt, 1));
        found = true;
    }
    else if (result != SQLITE_DONE) {
#ifdef DEBUG
        fmt::print(errorStyle, "error while executing stmt {}\n", sqlite3_errmsg(db));
#endif
        sqlite3_finalize(stmt);
        return false;
    }

    sqlite3_finalize(stmt);
    return true;
}

// переводит старую таблицу с открытыми паролями на соль + хэш
int migrateLegacyUsers() {
    if (!hasColumn("USERS", "PASSWORD")) {
        return SQLITE_OK;
    }

    char *errorMessage = NULL;

    // удаляемые страницы затираются нулями, чтобы старые пароли не остались в файле
    int result = sqlite3_exec(db, "PRAGMA secure_delete = ON;", NULL, NULL, &errorMessage);
    if (result != SQLITE_OK) {
        fmt::print(stderr, errorStyle, "Error enabling secure_delete: {}\n", errorMessage != NULL ? errorMessage : "");
        sqlite3_free(errorMessage);
        return result;
    }

    // старые логины и пароли читаем до пересоздания таблицы
    std::vector<std::pair<std::string, std::string>> legacyUsers;

    sqlite3_stmt *stmt;
    result = sqlite3_prepare_v2(db, "SELECT LOGIN, PASSWORD FROM USERS;", -1, &stmt, NULL);
    if (result != SQLITE_OK) {
        fmt::print(stderr, errorStyle, "Error reading legacy users: {}\n", sqlite3_errmsg(db));
        return result;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *login = (const char*)sqlite3_column_text(stmt, 0);
        const char *password = (const char*)sqlite3_column_text(stmt, 1);
        legacyUsers.emplace_back(login != NULL ? login : "", password != NULL ? password : "");
    }

    sqlite3_finalize(stmt);

    result = sqlite3_exec(db, "BEGIN TRANSACTION;", NULL, NULL, &errorMessage);
    if (result != SQLITE_OK) {
        fmt::print(stderr, errorStyle, "Error starting migration: {}\n", errorMessage != NULL ? errorMessage : "");
        sqlite3_free(errorMessage);
        return result;
    }

    const std::vector<std::string> steps = {
            "ALTER TABLE USERS RENAME TO USERS_LEGACY;",
            USERS_TABLE,
            "DROP TABLE USERS_LEGACY;"
    };

    for (const auto &step : steps) {
        result = sqlite3_exec(db, step.c_str(), NULL, NULL, &errorMessage);
        if (result != SQLITE_OK) {
            fmt::print(stderr, errorStyle, "Error migrating users table: {}\n", errorMessage != NULL ? errorMessage : "");
            sqlite3_free(errorMessage);
            sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
            return result;
        }
    }

    for (const auto &[login, password] : legacyUsers) {
        PasswordHash passwordHash;
        if (!hashPassword(password, passwordHash) || insertUser(login, passwordHash) != SQLITE_DONE) {
            fmt::print(stderr, errorStyle, "Error migrating user {}\n", login);
            sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
            return SQLITE_ERROR;
        }
    }

    result = sqlite3_exec(db, "COMMIT;", NULL, NULL, &errorMessage);
    if (result != SQLITE_OK) {
        fmt::print(stderr, errorStyle, "Error committing migration: {}\n", errorMessage != NULL ? errorMessage : "");
        sqlite3_free(errorMessage);
        sqlite3_exec(db, "ROLLBACK;", NULL, NULL, NULL);
        return result;
    }

    // пересобираем файл, чтобы освободившиеся страницы не хранили старые пароли
    result = sqlite3_exec(db, "VACUUM;", NULL, NULL, &errorMessage);
    if (result != SQLITE_OK) {
        fmt::print(stderr, errorStyle, "Error vacuuming database: {}\n", errorMessage != NULL ? errorMessage : "");
        sqlite3_free(errorMessage);
        return result;
    }

    fmt::println(successStyle, "Migrated {} users to salted hashes", legacyUsers.size());
    return SQLITE_OK;
}

int create_table() {
    char* errorMessage = nullptr;

    int result = sqlite3_exec(db, USERS_TABLE.c_str(), NULL, NULL, &errorMessage);
    if (result != SQLITE_OK) {
        fmt::print(stderr, errorStyle, "Error creating table: {}\n", sqlite3_errmsg(db));
        sqlite3_free(errorMessage);
        return result;
    }

    return migrateLegacyUsers();
}

AuthResult checkAuth(const std::string &login, const std::string &password, std::string &response) {
    std::string salt;
    std::string hash;
    bool found = false;

    if (!selectCredentials(login, salt, hash, found)) {
        response = "Internal error";
        return AuthResult::Error;
    }

    // пользователь найден — проверяем пароль
    if (found) {
        if (verifyPassword(password, salt, hash)) {
            response = "Signed in";
            return AuthResult::SignedIn;
        }

        response = "Invalid password";
        return AuthResult::InvalidPassword;
    }

    // логина нет — регистрируем нового пользователя
    PasswordHash passwordHash;
    if (!hashPassword(password, passwordHash)) {
        response = "Internal error";
        return AuthResult::Error;
    }

    int result = insertUser(login, passwordHash);
    if (result == SQLITE_CONSTRAINT) {
        // логин успели зарегистрировать параллельно — проверяем пароль по сохранённым данным
        if (!selectCredentials(login, salt, hash, found)) {
            response = "Internal error";
            return AuthResult::Error;
        }

        if (found && verifyPassword(password, salt, hash)) {
            response = "Signed in";
            return AuthResult::SignedIn;
        }

        response = "Invalid password";
        return AuthResult::InvalidPassword;
    }

    if (result != SQLITE_DONE) {
        response = "Internal error";
        return AuthResult::Error;
    }

    response = "You have been registered";
    return AuthResult::Registered;
}
