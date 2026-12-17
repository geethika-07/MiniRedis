#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

// Platform-neutral socket handles and operations used by the TCP server.
namespace socket_compat {
using Handle = std::uintptr_t;
constexpr Handle InvalidHandle = static_cast<Handle>(~Handle{0});

bool initialize(std::string& error);
void cleanup();
Handle createTcpSocket(std::string& error);
Handle connectLoopback(std::uint16_t port, std::string& error);
std::uint16_t findAvailableLoopbackPort(std::string& error);
bool bindSocket(Handle socket, std::uint16_t port, bool bindAll, std::string& error);
bool listenSocket(Handle socket, std::string& error);
Handle acceptSocket(Handle socket, std::string& error);
std::ptrdiff_t receive(Handle socket, char* buffer, std::size_t size, std::string& error);
bool sendAll(Handle socket, const char* data, std::size_t size, std::string& error);
void shutdownSocket(Handle socket);
void closeSocket(Handle socket);
bool isAddressInUse(const std::string& error);
}
