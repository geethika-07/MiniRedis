#include "command_handler.h"
#include "socket_compat.h"
#include "tcp_server.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {
class Client {
public:
    explicit Client(std::uint16_t port) {
        std::string error;
        socket_ = socket_compat::connectLoopback(port, error);
        assert(socket_ != socket_compat::InvalidHandle && "Could not connect to TCP server");
    }
    ~Client() {
        if (socket_ != socket_compat::InvalidHandle) {
            socket_compat::shutdownSocket(socket_);
            socket_compat::closeSocket(socket_);
        }
    }
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    std::string command(const std::string& line) {
        std::string error;
        const auto request = line + "\n";
        assert(socket_compat::sendAll(socket_, request.data(), request.size(), error));
        std::string response;
        char buffer[256];
        while (response.find('\n') == std::string::npos) {
            const auto count = socket_compat::receive(socket_, buffer, sizeof(buffer), error);
            assert(count > 0);
            response.append(buffer, static_cast<std::size_t>(count));
        }
        response.resize(response.find('\n'));
        if (!response.empty() && response.back() == '\r') response.pop_back();
        return response;
    }
private:
    socket_compat::Handle socket_ = socket_compat::InvalidHandle;
};

bool waitForClients(TcpServer& server, std::size_t expected) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < deadline) {
        if (server.activeClients() == expected) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return server.activeClients() == expected;
}
}

int main() {
    std::string error;
    const auto port = socket_compat::findAvailableLoopbackPort(error);
    assert(port != 0);
    const auto path = std::filesystem::temp_directory_path() / "mini-redis-tcp-integration.aof";
    std::error_code ignored;
    std::filesystem::remove(path, ignored);

    {
        Store store(path.string());
        CommandHandler commands(store);
        TcpServer server(commands, port);
        assert(server.start(error));
        {
            Client client(port);
            assert(client.command("SET e2e \"value with spaces\"") == "OK");
            assert(client.command("GET e2e") == "value with spaces");
            assert(client.command("SET quoted \"hello \\\"world\\\"\"") == "OK");
            assert(client.command("GET quoted") == "hello \"world\"");
            assert(client.command("EXISTS e2e") == "1");
            assert(client.command("EXPIRE e2e 60") == "1");
            assert(client.command("PING") == "PONG");
            assert(client.command("DEL e2e") == "1");
            assert(client.command("QUIT") == "OK");
        }
        assert(waitForClients(server, 0));

        std::vector<std::unique_ptr<Client>> simultaneous;
        for (int i = 0; i < 5; ++i) simultaneous.push_back(std::make_unique<Client>(port));
        assert(waitForClients(server, 5));
        simultaneous.clear();
        assert(waitForClients(server, 0));
        server.stop();
    }

    const auto restartedPort = socket_compat::findAvailableLoopbackPort(error);
    {
        Store store(path.string());
        CommandHandler commands(store);
        TcpServer server(commands, restartedPort);
        assert(server.start(error));
        Client client(restartedPort);
        assert(client.command("GET quoted") == "hello \"world\"");
        assert(client.command("QUIT") == "OK");
        server.stop();
    }
    std::filesystem::remove(path, ignored);
    std::cout << "TCP end-to-end checks passed.\n";
    return 0;
}
