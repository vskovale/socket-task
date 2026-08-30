#include "string_processor.h"

#include <arpa/inet.h>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <iostream>
#include <mutex>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace {

    constexpr const char* SERVER_IP = "127.0.0.1";
    constexpr int SERVER_PORT = 54000;

    constexpr std::size_t MAX_INPUT_LENGTH = 64;
    constexpr std::size_t BUFFER_SIZE = 256;

    std::mutex cout_mutex;


    // ============================================================
    // TCP CLIENT
    // ============================================================

    class TcpClient {
    public:
        TcpClient() = default;

        ~TcpClient()
        {
            disconnect();
        }

        bool connect_to_server()
        {
            disconnect();

            int fd = ::socket(AF_INET, SOCK_STREAM, 0);

            if (fd < 0) {
                return false;
            }

            sockaddr_in address{};

            address.sin_family = AF_INET;
            address.sin_port = htons(SERVER_PORT);

            if (::inet_pton(
                AF_INET,
                SERVER_IP,
                &address.sin_addr) <= 0) {

                ::close(fd);
                return false;
            }

            if (::connect(
                fd,
                reinterpret_cast<sockaddr*>(&address),
                sizeof(address)) < 0) {

                ::close(fd);
                return false;
            }

            {
                std::lock_guard<std::mutex> lock(socket_mutex_);
                socket_ = fd;
            }

            return true;
        }

        bool send_sum(int sum)
        {
            std::lock_guard<std::mutex> lock(socket_mutex_);

            if (socket_ < 0) {
                return false;
            }

            std::string message =
                std::to_string(sum) + "\n";

            const char* data = message.data();

            std::size_t remaining = message.size();

            while (remaining > 0) {

                const ssize_t sent =
                    ::send(
                        socket_,
                        data,
                        remaining,
                        MSG_NOSIGNAL
                    );

                if (sent <= 0) {
                    disconnect_unlocked();
                    return false;
                }

                data += sent;

                remaining -=
                    static_cast<std::size_t>(sent);
            }

            return true;
        }

        void disconnect()
        {
            std::lock_guard<std::mutex> lock(socket_mutex_);

            disconnect_unlocked();
        }

        bool is_connected()
        {
            std::lock_guard<std::mutex> lock(socket_mutex_);

            return socket_ >= 0;
        }

    private:

        void disconnect_unlocked()
        {
            if (socket_ >= 0) {
                ::close(socket_);
                socket_ = -1;
            }
        }

        int socket_ = -1;

        std::mutex socket_mutex_;
    };


    // ============================================================
    // ОБЩИЙ БУФЕР
    // ============================================================

    struct SharedBuffer {

        std::string data;

        // true — в буфере есть данные
        bool ready = false;

        // true — программа должна завершиться
        bool stop = false;

        // true — поток №2 закончил обработку
        // текущих данных и поток №1 может
        // показать следующий prompt
        bool processing_finished = true;

        std::mutex mutex;

        std::condition_variable condition;
    };


    // ============================================================
    // ПРОВЕРКА ВВОДА
    // ============================================================

    bool is_valid_input(const std::string& input)
    {
        if (input.empty()) {
            return false;
        }

        if (input.size() > MAX_INPUT_LENGTH) {
            return false;
        }

        for (char ch : input) {

            if (ch < '0' || ch > '9') {
                return false;
            }
        }

        return true;
    }


    // ============================================================
    // ВЫВОД В КОНСОЛЬ
    // ============================================================

    void print_prompt()
    {
        std::lock_guard<std::mutex> lock(cout_mutex);

        std::cout
            << "Введите строку из цифр "
            << "(до 64 символов) или exit: "
            << std::flush;
    }


    void print_message(const std::string& message)
    {
        std::lock_guard<std::mutex> lock(cout_mutex);

        std::cout << message << std::flush;
    }


    // ============================================================
    // ПОТОК №1
    //
    // Отвечает за:
    // 1. Ввод пользователя
    // 2. Проверку строки
    // 3. Функцию №1
    // 4. Запись в общий буфер
    // ============================================================

    void input_thread(SharedBuffer& shared)
    {
        while (true) {

            print_prompt();

            std::string input;

            if (!std::getline(std::cin, input)) {

                {
                    std::lock_guard<std::mutex> lock(
                        shared.mutex
                    );

                    shared.stop = true;
                }

                shared.condition.notify_all();

                return;
            }


            // ----------------------------------------------------
            // Выход из программы
            // ----------------------------------------------------

            if (input == "exit") {

                {
                    std::lock_guard<std::mutex> lock(
                        shared.mutex
                    );

                    shared.stop = true;
                }

                shared.condition.notify_all();

                return;
            }


            // ----------------------------------------------------
            // Проверка ввода
            // ----------------------------------------------------

            if (!is_valid_input(input)) {

                print_message(
                    "\nОшибка: строка должна содержать "
                    "только цифры и быть длиной "
                    "не более 64 символов.\n\n"
                );

                continue;
            }


            // ----------------------------------------------------
            // Подготовка буфера
            // ----------------------------------------------------

            char buffer[BUFFER_SIZE]{};

            std::strncpy(
                buffer,
                input.c_str(),
                sizeof(buffer) - 1
            );


            // ----------------------------------------------------
            // ФУНКЦИЯ №1
            // ----------------------------------------------------

            process_string(
                buffer,
                sizeof(buffer)
            );


            // ----------------------------------------------------
            // Записываем данные в общий буфер
            // ----------------------------------------------------

            {
                std::unique_lock<std::mutex> lock(
                    shared.mutex
                );

                /*
                    В программе используется один общий буфер.

                    Если поток №2 ещё не забрал
                    предыдущие данные — ждём.
                */

                shared.condition.wait(
                    lock,
                    [&shared] {
                        return
                            !shared.ready ||
                            shared.stop;
                    }
                );


                if (shared.stop) {
                    return;
                }


                shared.data = buffer;

                shared.ready = true;

                /*
                    Поток №2 ещё не закончил
                    обработку новых данных.
                */

                shared.processing_finished = false;
            }


            // Будим поток №2.
            shared.condition.notify_one();


            // ----------------------------------------------------
            // Ждём окончания обработки
            // ----------------------------------------------------

            {
                std::unique_lock<std::mutex> lock(
                    shared.mutex
                );

                /*
                    Ждём только окончания обработки
                    данных.

                    ВАЖНО:

                    Мы НЕ ждём завершения сетевого
                    подключения.

                    Поэтому отключение Program2
                    не блокирует ввод пользователя.
                */

                shared.condition.wait(
                    lock,
                    [&shared] {
                        return
                            shared.processing_finished ||
                            shared.stop;
                    }
                );


                if (shared.stop) {
                    return;
                }
            }
        }
    }


    // ============================================================
    // ПОТОК №2
    //
    // Отвечает за:
    // 1. Получение данных из общего буфера
    // 2. Функцию №2
    // 3. Вывод результата
    // 4. TCP-соединение с Program2
    // ============================================================

    void worker_thread(
        SharedBuffer& shared,
        TcpClient& client)
    {
        while (true) {

            std::string data;


            // ----------------------------------------------------
            // Получение данных из общего буфера
            // ----------------------------------------------------

            {
                std::unique_lock<std::mutex> lock(
                    shared.mutex
                );

                /*
                    Поток №2 не опрашивает буфер
                    постоянно.

                    Он спит до тех пор,
                    пока поток №1 не вызовет
                    notify_one().
                */

                shared.condition.wait(
                    lock,
                    [&shared] {
                        return
                            shared.ready ||
                            shared.stop;
                    }
                );


                if (shared.stop && !shared.ready) {
                    return;
                }


                // Получаем данные.
                data = shared.data;


                // Общий буфер затирается.
                shared.data.clear();


                // Буфер снова свободен.
                shared.ready = false;
            }


            // Сообщаем потоку №1,
            // что буфер свободен.
            shared.condition.notify_one();


            // ----------------------------------------------------
            // ФУНКЦИЯ №2
            // ----------------------------------------------------

            const int sum =
                calculate_sum(data.c_str());


            // ----------------------------------------------------
            // Вывод результата
            // ----------------------------------------------------

            {
                std::lock_guard<std::mutex> lock(
                    cout_mutex
                );

                std::cout
                    << "\nОбработанные данные: "
                    << data
                    << '\n';

                std::cout
                    << "Сумма числовых элементов: "
                    << sum
                    << '\n';

                std::cout.flush();
            }


            // ----------------------------------------------------
            // Разрешаем следующий ввод
            // ----------------------------------------------------

            {
                std::lock_guard<std::mutex> lock(
                    shared.mutex
                );

                shared.processing_finished = true;
            }


            /*
                Теперь поток №1 может показать
                следующий prompt.

                При этом поток №2 продолжит
                работу с сетью независимо.
            */

            shared.condition.notify_one();


            // ----------------------------------------------------
            // ПОДКЛЮЧЕНИЕ К PROGRAM2
            // ----------------------------------------------------

            while (!client.is_connected()) {

                print_message(
                    "Программа №2 недоступна. "
                    "Попытка подключения...\n"
                );


                if (client.connect_to_server()) {

                    print_message(
                        "Соединение с Программой №2 "
                        "установлено.\n"
                    );

                    break;
                }


                std::this_thread::sleep_for(
                    std::chrono::seconds(2)
                );
            }


            // ----------------------------------------------------
            // ОТПРАВКА СУММЫ
            // ----------------------------------------------------

            while (!client.send_sum(sum)) {

                print_message(
                    "Соединение потеряно. "
                    "Ожидание переподключения...\n"
                );


                client.disconnect();


                std::this_thread::sleep_for(
                    std::chrono::seconds(2)
                );


                if (client.connect_to_server()) {

                    print_message(
                        "Соединение восстановлено.\n"
                    );
                }
            }
        }
    }

} // namespace


// ============================================================
// MAIN
// ============================================================

int main()
{
    std::cout
        << "=== Программа №1 ===\n"
        << "Сервер: "
        << SERVER_IP
        << ':'
        << SERVER_PORT
        << "\n\n";


    SharedBuffer shared;

    TcpClient client;


    /*
        В Программе №1 используются ровно два потока:

        Поток №1:
        ввод + проверка + функция №1

        Поток №2:
        общий буфер + функция №2 + сеть
    */

    std::thread input(
        input_thread,
        std::ref(shared)
    );


    std::thread worker(
        worker_thread,
        std::ref(shared),
        std::ref(client)
    );


    // Ждём завершения потока №1.
    input.join();


    // Сообщаем потоку №2,
    // что программа должна завершиться.

    {
        std::lock_guard<std::mutex> lock(
            shared.mutex
        );

        shared.stop = true;
    }


    shared.condition.notify_all();


    // Ждём завершения потока №2.
    worker.join();


    std::cout
        << "\nПрограмма №1 завершена.\n";


    return 0;
}