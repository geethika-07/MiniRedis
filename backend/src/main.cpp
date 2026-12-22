#include "command_handler.h"
#include "http_gateway.h"
#include "tcp_server.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <thread>

namespace {
std::atomic<bool> shutdownRequested{false};

void handleSignal(int) {
    shutdownRequested.store(true);
}

bool parsePort(const std::string& text, std::uint16_t& port) {
    try {
        std::size_t used = 0;
        const auto value = std::stoul(text, &used);
        if (used != text.size() || value == 0 || value > std::numeric_limits<std::uint16_t>::max()) return false;
        port = static_cast<std::uint16_t>(value);
        return true;
    } catch (...) {
        return false;
    }
}
}

int main(int argc, char* argv[]) {
    std::uint16_t port = 6380;
    std::uint16_t httpPort = 8080;
    std::string dataFile = "data/mini-redis.aof";
    bool bindAll = false;

    for (int i = 1; i < argc; ++i) {
        const std::string flag = argv[i];
        if (flag == "--bind-all") {
            bindAll = true;
        } else if (flag == "--tcp-port" || flag == "--http-port" || flag == "--data-file") {
            if (i + 1 >= argc) {
                std::cerr << "Missing value for " << flag << '\n';
                return 2;
            }
            const std::string value = argv[++i];
            if (flag == "--tcp-port" || flag == "--http-port") {
                std::uint16_t parsedPort = 0;
                if (!parsePort(value, parsedPort)) {
                    std::cerr << "Invalid port for " << flag << ": " << value << '\n';
                    return 2;
                }
                if (flag == "--http-port") httpPort = parsedPort;
                else port = parsedPort;
            } else {
                dataFile = value;
            }
        } else {
            std::cerr << "Unknown argument: " << flag << '\n';
            return 2;
        }
    }

    try {
        Store store(dataFile);
        CommandHandler commands(store);
        TcpServer server(commands, port, bindAll);
        std::string error;
        if (!server.start(error)) {
            if (socket_compat::isAddressInUse(error)) {
                std::cerr << "TCP port " << port << " is already in use.\n";
            } else {
                std::cerr << "Unable to start TCP server: " << error << '\n';
            }
            return 1;
        }

        HttpGateway gateway(commands, store, server, httpPort, dataFile);
        if (!gateway.start(error)) {
            std::cerr << "Unable to start HTTP gateway: " << error << '\n';
            server.stop();
            return 1;
        }

        std::cout << "MiniRedis TCP server listening on "
                  << (bindAll ? "0.0.0.0" : "127.0.0.1") << ':' << server.port()
                  << "; HTTP gateway on 127.0.0.1:" << gateway.port()
                  << "; data file: " << dataFile
                  << "; keys restored: " << store.keyCount()
                  << "; skipped log lines: " << store.skippedReplayLines() << std::endl;

        std::signal(SIGINT, handleSignal);
        std::signal(SIGTERM, handleSignal);
        while (!shutdownRequested.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        gateway.stop();
        server.stop();
        std::cout << "MiniRedis server stopped.\n";
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "MiniRedis startup failed: " << exception.what() << '\n';
        return 1;
    }
}
