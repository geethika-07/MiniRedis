#include "socket_compat.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cstring>

namespace socket_compat {
namespace {
#ifdef _WIN32
SOCKET native(Handle socket) { return static_cast<SOCKET>(socket); }
std::string errorText(int code) {
    return code == WSAEADDRINUSE ? "address already in use" : "socket error " + std::to_string(code);
}
int lastError() { return WSAGetLastError(); }
#else
int native(Handle socket) { return static_cast<int>(socket); }
std::string errorText(int code) {
    return code == EADDRINUSE ? "address already in use" : std::strerror(code);
}
int lastError() { return errno; }
#endif
}

bool initialize(std::string& error) {
#ifdef _WIN32
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        error = "Winsock initialization failed";
        return false;
    }
#else
    (void)error;
#endif
    return true;
}

void cleanup() {
#ifdef _WIN32
    WSACleanup();
#endif
}

Handle createTcpSocket(std::string& error) {
#ifdef _WIN32
    const SOCKET result = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
#else
    const int result = ::socket(AF_INET, SOCK_STREAM, 0);
#endif
    if (result ==
#ifdef _WIN32
        INVALID_SOCKET
#else
        -1
#endif
    ) {
        error = errorText(lastError());
        return InvalidHandle;
    }
    return static_cast<Handle>(result);
}

Handle connectLoopback(std::uint16_t port, std::string& error) {
    const auto socket = createTcpSocket(error);
    if (socket == InvalidHandle) return InvalidHandle;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(native(socket), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        error = errorText(lastError());
        closeSocket(socket);
        return InvalidHandle;
    }
    return socket;
}

std::uint16_t findAvailableLoopbackPort(std::string& error) {
    if (!initialize(error)) return 0;
    const auto socket = createTcpSocket(error);
    if (socket == InvalidHandle) {
        cleanup();
        return 0;
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = 0;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(native(socket), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        error = errorText(lastError());
        closeSocket(socket);
        cleanup();
        return 0;
    }
#ifdef _WIN32
    int length = sizeof(address);
#else
    socklen_t length = sizeof(address);
#endif
    if (::getsockname(native(socket), reinterpret_cast<sockaddr*>(&address), &length) != 0) {
        error = errorText(lastError());
        closeSocket(socket);
        cleanup();
        return 0;
    }
    closeSocket(socket);
    const auto port = ntohs(address.sin_port);
    cleanup();
    return port;
}

bool bindSocket(Handle socket, std::uint16_t port, bool bindAll, std::string& error) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(bindAll ? INADDR_ANY : INADDR_LOOPBACK);
    if (::bind(native(socket), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        error = errorText(lastError());
        return false;
    }
    return true;
}

bool listenSocket(Handle socket, std::string& error) {
    if (::listen(native(socket), SOMAXCONN) != 0) {
        error = errorText(lastError());
        return false;
    }
    return true;
}

Handle acceptSocket(Handle socket, std::string& error) {
    const auto result = ::accept(native(socket), nullptr, nullptr);
    if (result ==
#ifdef _WIN32
        INVALID_SOCKET
#else
        -1
#endif
    ) {
        error = errorText(lastError());
        return InvalidHandle;
    }
    return static_cast<Handle>(result);
}

std::ptrdiff_t receive(Handle socket, char* buffer, std::size_t size, std::string& error) {
    const int request = static_cast<int>(std::min<std::size_t>(size, 0x7fffffff));
#ifdef _WIN32
    const int result = ::recv(native(socket), buffer, request, 0);
#else
    const auto result = ::recv(native(socket), buffer, static_cast<std::size_t>(request), 0);
#endif
    if (result < 0) error = errorText(lastError());
    return static_cast<std::ptrdiff_t>(result);
}

bool sendAll(Handle socket, const char* data, std::size_t size, std::string& error) {
    std::size_t sent = 0;
    while (sent < size) {
        const int request = static_cast<int>(std::min<std::size_t>(size - sent, 0x7fffffff));
#ifdef _WIN32
        const int result = ::send(native(socket), data + sent, request, 0);
#else
        const auto result = ::send(native(socket), data + sent, static_cast<std::size_t>(request), 0);
#endif
        if (result <= 0) {
            error = errorText(lastError());
            return false;
        }
        sent += static_cast<std::size_t>(result);
    }
    return true;
}

void shutdownSocket(Handle socket) {
    if (socket == InvalidHandle) return;
#ifdef _WIN32
    ::shutdown(native(socket), SD_BOTH);
#else
    ::shutdown(native(socket), SHUT_RDWR);
#endif
}

void closeSocket(Handle socket) {
    if (socket == InvalidHandle) return;
#ifdef _WIN32
    ::closesocket(native(socket));
#else
    ::close(native(socket));
#endif
}

bool isAddressInUse(const std::string& error) {
#ifdef _WIN32
    return error == errorText(WSAEADDRINUSE);
#else
    return error == errorText(EADDRINUSE);
#endif
}
}
