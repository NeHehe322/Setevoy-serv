#pragma comment(lib, "ws2_32.lib")

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iostream>
#include <string>
#include <windows.h>
#include <thread>
#include <cstdio>
#include <fmt/format.h>
#include <fmt/color.h>
#include <conio.h>

#define PORT 8080

namespace {
    const fmt::text_style errorStyle = fmt::fg(fmt::color::red) | fmt::emphasis::bold;
    const fmt::text_style successStyle = fmt::fg(fmt::color::green);
    const fmt::text_style promptStyle = fmt::fg(fmt::color::cyan);
    const fmt::text_style chatStyle = fmt::fg(fmt::color::yellow);

    bool IsSuccessResponse(const std::string& response) {
        return response == "Signed in" || response == "You have been registered";
    }
}

void receive(const SOCKET connectSocket) {
    // один байт оставляем под завершающий нуль
    char messageBuffer[1024 + 1];
    int bytesReceived;
    while (true) {
        bytesReceived = recv(connectSocket, messageBuffer, sizeof(messageBuffer) - 1, 0);
        if (bytesReceived > 0) {
            messageBuffer[bytesReceived] = '\0';
            fmt::println(chatStyle, "\n{}", messageBuffer);
        }
        else {
            fmt::println(errorStyle, "Server close the connection");
            _getch();
            exit(0);
        }
    }
}

int main() {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    WSADATA wsaData;
    auto result = WSAStartup(MAKEWORD(2,2), &wsaData);
    if (result != 0) {
        fmt::println(errorStyle, "WSAStartup failed with error: {}", result);
        return 1;
    }

    SOCKET client = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (client == INVALID_SOCKET) {
        fmt::println(errorStyle, "socket() failed with error: {}", WSAGetLastError());
        return 1;
    }

    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET; // тип адреса
    serverAddr.sin_port = htons(PORT); // порт
    inet_pton(AF_INET, "127.0.0.1", &serverAddr.sin_addr);

    result = connect(client, (sockaddr*)&serverAddr, sizeof(serverAddr));

    if (result != 0) {
        fmt::println(errorStyle, "connect() failed with error: {}", WSAGetLastError());
        closesocket(client);
        return 1;
    }

    fmt::println(successStyle, "Connected");
    std::string username;
    std::string password;
    std::string message;
    fmt::print(promptStyle, "Name: ");
    fflush(stdout);
    std::getline(std::cin, username);
    fmt::print(promptStyle, "Password: ");
    fflush(stdout);
    std::getline(std::cin, password);
    std::string userInfo = username + ':' + password;
    int sendResult = send(client, userInfo.c_str(), userInfo.length(), 0);
    if (sendResult == SOCKET_ERROR) {
        fmt::println(errorStyle, "send() failed with error: {}", WSAGetLastError());
    }
    char messageBuffer[1024 + 1];
    int bytesReceived = recv(client, messageBuffer, sizeof(messageBuffer) - 1, 0);
    if (bytesReceived > 0) {
        messageBuffer[bytesReceived] = '\0';
        const std::string response = messageBuffer;
        if (IsSuccessResponse(response)) {
            fmt::println(successStyle, "\n{}", response);
        }
        else {
            fmt::println(errorStyle, "\n{}", response);
        }
    }
    else {
        fmt::println(errorStyle, "Server close the connection");
        exit(0);
    }

    std::thread receiveThread(receive, client);
    receiveThread.detach();
    fmt::print(promptStyle, "Enter message: ");
    while (true) {
        std::getline(std::cin, message);

        sendResult = send(client, message.c_str(), message.size(), 0);
        if (sendResult == SOCKET_ERROR) {
            fmt::println(errorStyle, "send() failed with error: {}", WSAGetLastError());
        }
    }
}
