#pragma once

#include "command_handler.h"
#include "socket_compat.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Incremental, testable parser for newline-delimited network input.
class LineBuffer {
public:
    static constexpr std::size_t MaxLineBytes = 64 * 1024;
    bool append(const char* data, std::size_t size, std::vector<std::string>& lines);
    void clear() { pending_.clear(); }

private:
    std::string pending_;
};

// A single accept loop with one worker thread for each connected client.
class TcpServer {
public:
    explicit TcpServer(CommandHandler& commands, std::uint16_t port = 6380, bool bindAll = false);
    ~TcpServer();
    TcpServer(const TcpServer&) = delete;
    TcpServer& operator=(const TcpServer&) = delete;

    bool start(std::string& error);
    void stop();
    std::size_t activeClients() const { return activeClients_.load(); }
    std::uint16_t port() const { return port_; }

private:
    void acceptLoop();
    void clientLoop(socket_compat::Handle client);
    bool isQuitCommand(const std::string& line) const;

    CommandHandler& commands_;
    const std::uint16_t port_;
    const bool bindAll_;
    socket_compat::Handle listener_ = socket_compat::InvalidHandle;
    std::thread acceptThread_;
    mutable std::mutex clientsMutex_;
    std::vector<std::thread> clientThreads_;
    std::vector<socket_compat::Handle> clientSockets_;
    std::atomic<std::size_t> activeClients_{0};
    std::atomic<bool> stopping_{false};
    bool socketSystemInitialized_ = false;
    bool started_ = false;
};
