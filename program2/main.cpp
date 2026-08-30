#include "../library/string_processor.h"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <iostream>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace {

constexpr int SERVER_PORT = 54000;
constexpr int BACKLOG = 1;

class TcpServer {
public:
    TcpServer() = default;

    ~TcpServer()
    {
        stop();
    }

    bool start()
    {
        server_socket_ = ::socket(AF_INET, SOCK_STREAM, 0);
        if (server_socket_ < 0) {
            std::cerr << "Ошибка socket(): " << std::strerror(errno) << '\n';
            return false;
        }

        int option = 1;
        if (::setsockopt(server_socket_, SOL_SOCKET, SO_REUSEADDR,
                         &option, sizeof(option)) < 0) {
            std::cerr << "Ошибка setsockopt().\n";
            stop();
            return false;
        }

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = htons(SERVER_PORT);

        if (::bind(server_socket_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
            std::cerr << "Ошибка bind(): " << std::strerror(errno) << '\n';
            stop();
            return false;
        }

        if (::listen(server_socket_, BACKLOG) < 0) {
            std::cerr << "Ошибка listen(): " << std::strerror(errno) << '\n';
            stop();
            return false;
        }

        std::cout << "Программа №2 ожидает подключения на 127.0.0.1:" << SERVER_PORT << "...\n";
        return true;
    }

    int accept_client()
    {
        sockaddr_in client_address{};
        socklen_t client_size = sizeof(client_address);

        return ::accept(server_socket_, reinterpret_cast<sockaddr*>(&client_address), &client_size);
    }

    void stop()
    {
        if (server_socket_ >= 0) {
            ::close(server_socket_);
            server_socket_ = -1;
        }
    }

private:
    int server_socket_ = -1;
};

void process_client(int client_socket)
{
    std::string input_buffer;
    char buffer[1024];

    while (true) {
        const ssize_t received = ::recv(client_socket, buffer, sizeof(buffer), 0);

        if (received == 0) {
            std::cout << "Программа №1 отключилась. Ожидание нового подключения...\n";
            break;
        }

        if (received < 0) {
            std::cout << "Соединение с Программой №1 потеряно.\n";
            break;
        }

        input_buffer.append(buffer, static_cast<std::size_t>(received));

        std::size_t newline_position;
        while ((newline_position = input_buffer.find('\n')) != std::string::npos) {
            std::string message = input_buffer.substr(0, newline_position);
            input_buffer.erase(0, newline_position + 1);

            if (message.empty()) {
                continue;
            }

            try {
                const int sum = std::stoi(message);

                if (analyze_sum(sum)) {
                    std::cout << "Получены корректные данные: сумма = " << sum << '\n';
                } else {
                    std::cout << "Ошибка: полученная сумма " << sum
                              << " не соответствует условию.\n";
                }
            } catch (const std::exception&) {
                std::cout << "Ошибка: получены некорректные данные.\n";
            }
        }
    }

    ::close(client_socket);
}

} // namespace

int main()
{
    std::cout << "=== Программа №2 ===\n";

    TcpServer server;
    if (!server.start()) {
        return 1;
    }

    while (true) {
        const int client_socket = server.accept_client();

        if (client_socket < 0) {
            std::cerr << "Ошибка accept(): " << std::strerror(errno) << '\n';
            std::this_thread::sleep_for(std::chrono::seconds(1));
            continue;
        }

        std::cout << "Программа №1 подключилась.\n";
        process_client(client_socket);
    }

    return 0;
}
