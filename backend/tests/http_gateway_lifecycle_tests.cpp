#include "command_handler.h"
#include "http_gateway.h"
#include "socket_compat.h"
#include "tcp_server.h"

#include "httplib.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <thread>

int main() {
    std::string error;
    const auto tcpPort = socket_compat::findAvailableLoopbackPort(error);
    const auto httpPort = socket_compat::findAvailableLoopbackPort(error);
    assert(tcpPort != 0 && httpPort != 0);
    const auto dataFile = std::filesystem::temp_directory_path() / "mini-redis-http-lifecycle.aof";
    std::error_code ignored;
    std::filesystem::remove(dataFile, ignored);

    {
        Store store(dataFile.string());
        CommandHandler commands(store);
        TcpServer tcpServer(commands, tcpPort);
        assert(tcpServer.start(error));
        HttpGateway gateway(commands, store, tcpServer, httpPort, dataFile.string());
        assert(gateway.start(error));

        httplib::Client client("127.0.0.1", httpPort);
        client.set_keep_alive(false);
        httplib::Result result;
        for (int attempt = 0; attempt < 50 && !result; ++attempt) {
            result = client.Get("/api/stats");
            if (!result) std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        assert(result && result->status == 200);
        assert(result->body.find("\"status\":\"online\"") != std::string::npos);
        gateway.stop();
        tcpServer.stop();
    }

    std::filesystem::remove(dataFile, ignored);
    std::cout << "HTTP gateway lifecycle passed.\n";
    return 0;
}
