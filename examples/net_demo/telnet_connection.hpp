#pragma once
// NOTE: tchar must be defined before including this header.
// Include your project's platform/types header first.

#include "module.hpp"

#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  define NOMINMAX
#  include <winsock2.h>
#  include <ws2tcpip.h>
using socket_t   = SOCKET;
using ssize_t_t  = int;
inline bool tc_socket_valid(socket_t s) { return s != INVALID_SOCKET; }
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <sys/socket.h>
#  include <unistd.h>
using socket_t   = int;
using ssize_t_t  = ssize_t;
inline bool tc_socket_valid(socket_t s) { return s >= 0; }
#endif

#include <cstdint>
#include <cstring>
#include <string>

/**
 * Adapts a single TCP/telnet socket to the IOConnection interface.
 * The token parameter on all IOConnection methods is ignored —
 * this object wraps exactly one socket.
 */
class TelnetConnection : public IOConnection {
public:
    explicit TelnetConnection(socket_t sock) : mSocket(sock) {}
    ~TelnetConnection() override = default;

    bool Send(void* /*token*/, const uint8_t* message, const size_t len) override;
    bool Send(void* /*token*/, const tchar* text) override;
    void Exit(void* /*token*/) override { mQuit = true; }
    void SetOption(tIOConnectionOption optsel, int optval) override;
    bool isFree(const size_t freespace = 12000) const override;

    // Returns true once Exit() has been called.
    bool HasQuit() const { return mQuit; }

private:
    socket_t mSocket;
    bool     mQuit = false;

    // Sends all bytes; returns false if the connection dropped.
    bool send_all(const uint8_t* data, size_t len);
};

// ── Inline implementations ────────────────────────────────────────────────────

inline bool TelnetConnection::send_all(const uint8_t* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t_t n = ::send(mSocket,
                              reinterpret_cast<const char*>(data + sent),
                              static_cast<int>(len - sent), 0);
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

inline bool TelnetConnection::Send(void*, const uint8_t* message, const size_t len) {
    return send_all(message, len);
}

inline bool TelnetConnection::Send(void*, const tchar* text) {
    if (!text) return true;
    size_t len = std::strlen(text);
    return send_all(reinterpret_cast<const uint8_t*>(text), len);
}

inline void TelnetConnection::SetOption(tIOConnectionOption optsel, int optval) {
    if (optsel == IOCONNOPT_TXNODELAY) {
        int flag = optval;
        ::setsockopt(mSocket, IPPROTO_TCP, TCP_NODELAY,
                     reinterpret_cast<const char*>(&flag), sizeof(flag));
    }
}

inline bool TelnetConnection::isFree(const size_t /*freespace*/) const {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(mSocket, &fds);
    timeval tv{};  // zero timeout — non-blocking check
#ifdef _WIN32
    return ::select(0, nullptr, &fds, nullptr, &tv) > 0;
#else
    return ::select(static_cast<int>(mSocket) + 1, nullptr, &fds, nullptr, &tv) > 0;
#endif
}
