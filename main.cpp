#pragma comment(lib, "ws2_32.lib")

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <fmt/format.h>

#include <iostream>
#include <string>
#include <thread>
#include <atomic>
#include <functional>

#define PORT 8080
#define SERVER_IP "1"

bool sendAll(SOCKET socket, const std::string& data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        const int result = send(
            socket,
            data.data() + sent,
            static_cast<int>(data.size() - sent),
            0
        );
        if (result == SOCKET_ERROR || result == 0) {
            return false;
        }
        sent += static_cast<std::size_t>(result);
    }
    return true;
}

bool receiveLine(SOCKET socket, std::string& line) {
    line.clear();
    char symbol = '\0';

    while (line.size() <= 4096) {
        const int received = recv(socket, &symbol, 1, 0);
        if (received <= 0) {
            return false;
        }
        if (symbol == '\n') {
            return true;
        }
        if (symbol != '\r') {
            line.push_back(symbol);
        }
    }
    return false;
}

void receiveMessages(SOCKET socket, std::atomic<bool>& running) {
    char messageBuffer[1024];
    while (running) {
        const int bytesReceived = recv(socket, messageBuffer, sizeof(messageBuffer) - 1, 0);
        if (bytesReceived <= 0) {
            if (running) {
                fmt::print("\nСоединение с сервером закрыто\n");
            }
            running = false;
            return;
        }

        messageBuffer[bytesReceived] = '\0';
        fmt::print("\n{}\n", messageBuffer);
    }
}

int main() {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    WSADATA wsaData;
    const int startupResult = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (startupResult != 0) {
        fmt::print(stderr, "WSAStartup завершился с ошибкой: {}\n", startupResult);
        return 1;
    }

    SOCKET client = INVALID_SOCKET;
    std::string username;
    bool authenticated = false;

    while (!authenticated) {
        client = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (client == INVALID_SOCKET) {
            fmt::print(stderr, "socket() завершился с ошибкой: {}\n", WSAGetLastError());
            WSACleanup();
            return 1;
        }

        sockaddr_in serverAddr{};
        serverAddr.sin_family = AF_INET;
        serverAddr.sin_port = htons(PORT);

        if (inet_pton(AF_INET, SERVER_IP, &serverAddr.sin_addr) != 1) {
            fmt::print(stderr, "Некорректный IP-адрес сервера\n");
            closesocket(client);
            WSACleanup();
            return 1;
        }

        const int connectResult = connect(
            client,
            reinterpret_cast<sockaddr*>(&serverAddr),
            sizeof(serverAddr)
        );
        if (connectResult == SOCKET_ERROR) {
            fmt::print(stderr, "Не удалось подключиться к серверу: {}\n", WSAGetLastError());
            closesocket(client);
            WSACleanup();
            return 1;
        }

        fmt::print("Подключено к серверу {}:{}\n", SERVER_IP, PORT);
        std::string password;
        fmt::print("Логин: ");
        std::getline(std::cin, username);
        fmt::print("Пароль: ");
        std::getline(std::cin, password);

        const std::string userInfo = username + ":" + password + "\n";
        if (!sendAll(client, userInfo)) {
            fmt::print(stderr, "Не удалось отправить данные для входа\n");
            closesocket(client);
            WSACleanup();
            return 1;
        }

        std::string response;
        if (!receiveLine(client, response)) {
            fmt::print(stderr, "Сервер не отправил ответ на авторизацию\n");
            closesocket(client);
            WSACleanup();
            return 1;
        }

        if (response.rfind("AUTH_OK|", 0) == 0) {
            fmt::print("{}\n", response.substr(8));
            authenticated = true;
        }
        else if (response.rfind("AUTH_FAIL|", 0) == 0) {
            fmt::print("{}\n", response.substr(10));
            fmt::print("Возврат к авторизации. Попробуйте ещё раз.\n\n");
            closesocket(client);
        }
        else {
            const std::size_t separator = response.find('|');
            fmt::print(stderr, "{}\n", separator == std::string::npos
                ? response
                : response.substr(separator + 1));
            closesocket(client);
            WSACleanup();
            return 1;
        }
    }

    std::atomic<bool> running = true;
    std::thread receiveThread(receiveMessages, client, std::ref(running));

    fmt::print("Введите сообщение (для выхода введите /quit)\n");
    std::string message;
    while (running && std::getline(std::cin, message)) {
        if (message == "/quit") {
            break;
        }
        if (!sendAll(client, message)) {
            fmt::print(stderr, "Не удалось отправить сообщение\n");
            break;
        }
    }

    running = false;
    shutdown(client, SD_BOTH);
    if (receiveThread.joinable()) {
        receiveThread.join();
    }
    closesocket(client);
    WSACleanup();
    return 0;
}
