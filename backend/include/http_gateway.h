#pragma once

#include "command_handler.h"
#include "store.h"
#include "tcp_server.h"

#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

namespace httplib { class Server; }

// HTTP adapter for the existing command handler and store.
class HttpGateway {
public:
    HttpGateway(CommandHandler& commands, Store& store, TcpServer& tcpServer,
                std::uint16_t port, std::string dataFile);
    ~HttpGateway();
    HttpGateway(const HttpGateway&) = delete;
    HttpGateway& operator=(const HttpGateway&) = delete;

    bool start(std::string& error);
    void stop();
    std::uint16_t port() const { return port_; }

private:
    void configureRoutes();
    CommandHandler& commands_;
    Store& store_;
    TcpServer& tcpServer_;
    const std::uint16_t port_;
    const std::string dataFile_;
    const std::chrono::steady_clock::time_point startedAt_;
    httplib::Server* server_;
    std::thread worker_;
    bool started_ = false;
};
