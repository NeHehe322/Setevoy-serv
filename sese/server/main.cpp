#pragma comment(lib, "ws2_32.lib") // сокет win

#include <winsock2.h> // стандартные функции
#include <string>
#include <thread>
#include <mutex>
#include <list>
#include <fmt/format.h>
#include <fmt/color.h>
#include "DataBase.h"

#define PORT 8080

namespace {
    const fmt::text_style errorStyle = fmt::fg(fmt::color::red) | fmt::emphasis::bold;
    const fmt::text_style successStyle = fmt::fg(fmt::color::green);
    const fmt::text_style chatStyle = fmt::fg(fmt::color::yellow);
    const fmt::text_style logStyle = fmt::fg(fmt::color::gray);
}

std::list<SOCKET> clients;
std::mutex Mutex;

// гарантирует удаление сокета из списка клиентов и его закрытие при любом выходе
struct ClientSocketGuard {
    explicit ClientSocketGuard(const SOCKET socket) : socket(socket) {}

    ~ClientSocketGuard() {
        {
            std::lock_guard<std::mutex> lock(Mutex);
            clients.remove(socket);
        }
        closesocket(socket);
    }

    SOCKET socket;
};

void Broadcast(const std::string& message, const SOCKET sender) {
    // копируем получателей под блокировкой, а отправляем уже без неё
    std::list<SOCKET> recipients;
    {
        std::lock_guard<std::mutex> lock(Mutex);
        for (const auto client : clients) {
            if (client != sender)
                recipients.push_back(client);
        }
    }

    for (const auto client : recipients)
        send(client, message.c_str(), (int)message.size(), 0);
}

void HandleClient(const SOCKET clientSocket) {
    ClientSocketGuard guard(clientSocket);

    // один байт оставляем под завершающий нуль
    char messageBuffer[1024 + 1];
    std::string userInfo;
    int bytesReceived = recv(clientSocket, messageBuffer, sizeof(messageBuffer) - 1, 0);
    if (bytesReceived <= 0) {
        fmt::println(errorStyle, "Failed to receive user info");
        return;
    }
    messageBuffer[bytesReceived] = '\0';
    userInfo = messageBuffer;

    int pos = userInfo.find(':');
    if (pos == std::string::npos) {
        std::string errorResponse = "Invalid credentials format";
        send(clientSocket, errorResponse.c_str(), (int)errorResponse.size(), 0);
        return;
    }
    std::string username = userInfo.substr(0, pos);
    std::string password = userInfo.substr(pos + 1);
    std::string response;
    AuthResult authResult = checkAuth(username, password, response);
    send(clientSocket, response.c_str(), (int)response.size(), 0);

    // в чат пускаем только успешно авторизованных и зарегистрированных
    if (authResult != AuthResult::SignedIn && authResult != AuthResult::Registered) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(Mutex);
        fmt::println(successStyle, "username: {} connected", username);
    }

    while (true) {
        //в messageBuffer передается последовательность байтов
        bytesReceived = recv(clientSocket, messageBuffer, sizeof(messageBuffer) - 1, 0);
        if (bytesReceived <= 0) {
            break;
        }
        messageBuffer[bytesReceived] = '\0';
        std::string message = "[" + username + "]: " + messageBuffer;

        {
            std::lock_guard<std::mutex> lock(Mutex);
            fmt::println(chatStyle, "{}", message);
        }

        Broadcast(message, clientSocket);
    }

    {
        std::lock_guard<std::mutex> lock(Mutex);
        fmt::println(logStyle, "{}: Disconnected", username);
    }
}

int main() {
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);

    WSADATA wsaData; // init lib
    int result = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (result != 0) {
        fmt::println(errorStyle, "WSAStartup failed with error: {}", result);
        return 1;
    }

    // Создаем слущающий сокет
    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET) {
        fmt::println(errorStyle, "socket() failed with error: {}", WSAGetLastError());
        closesocket(listener);
        return 1;
    }

    // Структура адреса
    sockaddr_in serverInfo;
    serverInfo.sin_family = AF_INET; // тип адреса
    serverInfo.sin_port = htons(PORT); // порт
    serverInfo.sin_addr.s_addr = INADDR_ANY; // слушает всех

    // привязали адрес к сокету
    result = bind(listener, (sockaddr*)&serverInfo, sizeof(serverInfo));
    if (result != 0) {
        fmt::println(errorStyle, "bind() failed with error: {}", result);
        closesocket(listener);
        return 1;
    }
    result = listen(listener, SOMAXCONN); // слушаем входящие соединения
    if (result != 0) {
        fmt::println(errorStyle, "listen() failed with error: {}", result);
        closesocket(listener);
        return 1;
    }

    result = open_db();
    if (result != SQLITE_OK) {
        fmt::print(stderr, errorStyle, "open_db() failed with error: {}\n", result);
    }

    result = create_table();
    if (result != SQLITE_OK) {
        fmt::print(stderr, errorStyle, "create_table() failed with error: {}\n", result);
    }

    while (true) {
        SOCKET clientSocket = accept(listener, NULL, NULL);
        if (clientSocket == INVALID_SOCKET) {
            fmt::println(errorStyle, "accept() failed with error: {}", WSAGetLastError());
            closesocket(listener);
            WSACleanup();
            return 1;
        }
        {
            std::lock_guard<std::mutex> lock(Mutex);
            clients.push_back(clientSocket);
        }

        std::thread clientThread(HandleClient, clientSocket);
        clientThread.detach();
    }
}