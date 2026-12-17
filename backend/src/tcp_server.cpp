#include "tcp_server.h"
#include "tokenizer.h"

#include <algorithm>
#include <cctype>

bool LineBuffer::append(const char* data, std::size_t size, std::vector<std::string>& lines) {
    for (std::size_t i = 0; i < size; ++i) {
        const char ch = data[i];
        if (ch == '\n') {
            if (!pending_.empty() && pending_.back() == '\r') pending_.pop_back();
            lines.push_back(std::move(pending_));
            pending_.clear();
        } else {
            pending_.push_back(ch);
            if (pending_.size() > MaxLineBytes) {
                pending_.clear();
                return false;
            }
        }
    }
    return true;
}

TcpServer::TcpServer(CommandHandler& commands, std::uint16_t port, bool bindAll)
    : commands_(commands), port_(port), bindAll_(bindAll) {}

TcpServer::~TcpServer() { stop(); }

bool TcpServer::start(std::string& error) {
    if (started_) {
        error = "TCP server is already started";
        return false;
    }
    if (!socket_compat::initialize(error)) return false;
    socketSystemInitialized_ = true;

    listener_ = socket_compat::createTcpSocket(error);
    if (listener_ == socket_compat::InvalidHandle ||
        !socket_compat::bindSocket(listener_, port_, bindAll_, error) ||
        !socket_compat::listenSocket(listener_, error)) {
        socket_compat::closeSocket(listener_);
        listener_ = socket_compat::InvalidHandle;
        socket_compat::cleanup();
        socketSystemInitialized_ = false;
        return false;
    }

    stopping_.store(false);
    started_ = true;
    acceptThread_ = std::thread(&TcpServer::acceptLoop, this);
    return true;
}

void TcpServer::stop() {
    if (!started_) return;
    stopping_.store(true);
    // A local connection reliably wakes a blocking accept on both Winsock and POSIX.
    std::string wakeError;
    const auto wakeClient = socket_compat::connectLoopback(port_, wakeError);
    socket_compat::closeSocket(wakeClient);
    socket_compat::shutdownSocket(listener_);
    socket_compat::closeSocket(listener_);
    listener_ = socket_compat::InvalidHandle;
    if (acceptThread_.joinable()) acceptThread_.join();

    {
        std::lock_guard<std::mutex> lock(clientsMutex_);
        for (const auto client : clientSockets_) socket_compat::shutdownSocket(client);
    }
    for (auto& worker : clientThreads_) {
        if (worker.joinable()) worker.join();
    }
    clientThreads_.clear();
    clientSockets_.clear();
    if (socketSystemInitialized_) socket_compat::cleanup();
    socketSystemInitialized_ = false;
    started_ = false;
}

void TcpServer::acceptLoop() {
    while (!stopping_.load()) {
        std::string error;
        const auto client = socket_compat::acceptSocket(listener_, error);
        if (client == socket_compat::InvalidHandle) {
            if (!stopping_.load()) stopping_.store(true);
            break;
        }
        std::lock_guard<std::mutex> lock(clientsMutex_);
        if (stopping_.load()) {
            socket_compat::closeSocket(client);
            break;
        }
        clientSockets_.push_back(client);
        clientThreads_.emplace_back(&TcpServer::clientLoop, this, client);
    }
}

bool TcpServer::isQuitCommand(const std::string& line) const {
    std::vector<std::string> args;
    std::string error;
    if (!tokenize(line, args, error) || args.size() != 1) return false;
    std::string command = args.front();
    std::transform(command.begin(), command.end(), command.begin(), [](unsigned char ch) {
        return static_cast<char>(std::toupper(ch));
    });
    return command == "QUIT";
}

void TcpServer::clientLoop(socket_compat::Handle client) {
    activeClients_.fetch_add(1);
    LineBuffer linesBuffer;
    char received[4096];
    bool keepConnection = true;
    while (keepConnection && !stopping_.load()) {
        std::string error;
        const auto receivedSize = socket_compat::receive(client, received, sizeof(received), error);
        if (receivedSize <= 0) break;
        std::vector<std::string> lines;
        if (!linesBuffer.append(received, static_cast<std::size_t>(receivedSize), lines)) {
            const std::string response = "ERROR: line exceeds 64 KB\n";
            socket_compat::sendAll(client, response.data(), response.size(), error);
            break;
        }
        for (const auto& line : lines) {
            if (line.empty()) continue;
            const bool quit = isQuitCommand(line);
            std::string response;
            try {
                response = commands_.execute(line);
            } catch (const std::exception&) {
                response = "ERROR: command could not be completed";
            }
            response.push_back('\n');
            if (!socket_compat::sendAll(client, response.data(), response.size(), error) || quit) {
                keepConnection = false;
                break;
            }
        }
    }

    // Coordinate close with stop() so it cannot shutdown a reused OS handle.
    {
        std::lock_guard<std::mutex> lock(clientsMutex_);
        socket_compat::shutdownSocket(client);
        socket_compat::closeSocket(client);
        const auto found = std::find(clientSockets_.begin(), clientSockets_.end(), client);
        if (found != clientSockets_.end()) *found = socket_compat::InvalidHandle;
    }
    activeClients_.fetch_sub(1);
}
