// FTXUI Network Demo Server
// Accepts one telnet/raw-TCP connection at a time and renders an interactive
// FTXUI gallery demo into the remote terminal at ~30 fps.

#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  define NOMINMAX
#  include <winsock2.h>
#  include <ws2tcpip.h>
#endif

#include <chrono>
#include <cstdio>
#include <string>

#include "demo_component.hpp"    // pulls in ftxui_module.hpp → telnet.hpp transitively
#include "telnet_connection.hpp"

static constexpr uint16_t PORT      = 2323;
static constexpr int DEFAULT_COLS   = 120;
static constexpr int DEFAULT_ROWS   = 40;
static constexpr int FRAME_MS       = (1000 / 30);
static constexpr int NAWS_WAIT_MS   = 1000;

// Non-blocking receive with a millisecond timeout.
// Returns number of bytes appended to out, 0 on timeout, -1 on disconnect.
static int recv_timeout(socket_t sock, std::string& out, int timeout_ms) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(sock, &fds);
    timeval tv{};
    tv.tv_sec  = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
#ifdef _WIN32
    int ret = ::select(0, &fds, nullptr, nullptr, &tv);
#else
    int ret = ::select(static_cast<int>(sock) + 1, &fds, nullptr, nullptr, &tv);
#endif
    if (ret <= 0) return ret;

    char buf[1024];
    auto n = ::recv(sock, buf, static_cast<int>(sizeof(buf)), 0);
    if (n <= 0) return -1;
    out.append(buf, static_cast<size_t>(n));
    return static_cast<int>(n);
}

static void handle_client(socket_t client) {
    using clock = std::chrono::steady_clock;

    // ── Telnet handshake ────────────────────────────────────────────────────
    {
        std::string preamble = telnet::make_preamble();
        if (::send(client, preamble.data(), (int)preamble.size(), 0) <= 0) return;
    }

    // Wait up to 1 s for the client's NAWS window size.
    int cols = DEFAULT_COLS, rows = DEFAULT_ROWS;
    {
        auto deadline = clock::now() + std::chrono::milliseconds(NAWS_WAIT_MS);
        std::string raw;
        while (clock::now() < deadline) {
            auto rem = std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - clock::now()).count();
            if (rem <= 0) break;
            recv_timeout(client, raw, (int)std::min<long long>(rem, 100));
            std::string clean;
            telnet::WindowSize ws{cols, rows};
            if (telnet::strip_telnet(raw, clean, ws)) {
                cols = ws.cols; rows = ws.rows; break;
            }
        }
    }
    cols = std::max(40, std::min(cols, 300));
    rows = std::max(10, std::min(rows, 100));
    printf("  terminal size: %dx%d\n", cols, rows);

    // ── Terminal identity query (XTVERSION / DA2) ───────────────────────────
    {
        const char* query = "\x1B[>0q\x1B[>c";
        ::send(client, query, (int)strlen(query), 0);

        auto deadline = clock::now() + std::chrono::milliseconds(300);
        std::string raw, clean_buf;
        while (clock::now() < deadline) {
            long long rem = std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - clock::now()).count();
            if (rem <= 0) break;
            recv_timeout(client, raw, (int)std::min(rem, 100LL));
            std::string clean;
            telnet::WindowSize ws{cols, rows};
            telnet::strip_telnet(raw, clean, ws);
            clean_buf += clean;
        }
        std::string term_id;
        size_t p = clean_buf.find("\x1BP>|");
        if (p != std::string::npos) {
            size_t e = clean_buf.find("\x1B\\", p + 4);
            if (e != std::string::npos)
                term_id = clean_buf.substr(p + 4, e - p - 4);
        }
        if (term_id.empty()) {
            size_t p2 = clean_buf.find("\x1B[>");
            if (p2 != std::string::npos) {
                size_t e = clean_buf.find('c', p2 + 3);
                if (e != std::string::npos)
                    term_id = "DA2 " + clean_buf.substr(p2 + 3, e - p2 - 3);
            }
        }
        printf("  terminal id:   %s\n",
               term_id.empty() ? "no response" : term_id.c_str());
    }
    fflush(stdout);

    // ── Module loop ─────────────────────────────────────────────────────────
    TelnetConnection conn(client);
    net_demo::DemoModule module(&conn, nullptr, nullptr);
    module.SetDimensions(cols, rows);

    auto last_frame = clock::now();
    while (!conn.HasQuit()) {
        auto now = clock::now();
        int elapsed_ms = (int)std::chrono::duration_cast<std::chrono::milliseconds>(
            now - last_frame).count();
        int wait_ms = std::max(0, FRAME_MS - elapsed_ms);

        std::string raw;
        if (recv_timeout(client, raw, wait_ms) < 0) break;  // disconnected

        if (!raw.empty())
            module.OnReceive(reinterpret_cast<const uint8_t*>(raw.data()), raw.size());

        now = clock::now();
        elapsed_ms = (int)std::chrono::duration_cast<std::chrono::milliseconds>(
            now - last_frame).count();
        if (elapsed_ms >= FRAME_MS) {
            last_frame = now;
            module.Idle();
        }
    }

    module.OnDisconnect();
#ifdef _WIN32
    closesocket(client);
#else
    ::close(client);
#endif
}

int main() {
#ifdef _WIN32
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "WSAStartup failed\n");
        return 1;
    }
#endif

    socket_t server = ::socket(AF_INET, SOCK_STREAM, 0);
#ifdef _WIN32
    if (server == INVALID_SOCKET) {
#else
    if (server < 0) {
#endif
        fprintf(stderr, "socket() failed\n");
        return 1;
    }

    {
        int yes = 1;
        ::setsockopt(server, SOL_SOCKET, SO_REUSEADDR,
                     reinterpret_cast<const char*>(&yes), sizeof(yes));
    }

    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port        = htons(PORT);

    if (::bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        fprintf(stderr, "bind() failed on port %d\n", PORT);
#ifdef _WIN32
        closesocket(server);
#else
        ::close(server);
#endif
        return 1;
    }

    if (::listen(server, 1) < 0) {
        fprintf(stderr, "listen() failed\n");
#ifdef _WIN32
        closesocket(server);
#else
        ::close(server);
#endif
        return 1;
    }

    printf("FTXUI Network Demo listening on port %d\n", PORT);
    printf("Connect with:  telnet localhost %d\n", PORT);
    printf("Or PuTTY:      host=localhost  port=%d  connection=Telnet\n\n", PORT);
    fflush(stdout);

    while (true) {
        sockaddr_in client_addr{};
#ifdef _WIN32
        int client_len = sizeof(client_addr);
#else
        socklen_t client_len = sizeof(client_addr);
#endif
        socket_t client = ::accept(server,
                                    reinterpret_cast<sockaddr*>(&client_addr),
                                    &client_len);
#ifdef _WIN32
        if (client == INVALID_SOCKET) continue;
#else
        if (client < 0) continue;
#endif
        printf("Client connected\n");
        fflush(stdout);
        handle_client(client);
        printf("Client disconnected\n\n");
        fflush(stdout);
    }

#ifdef _WIN32
    closesocket(server);
    WSACleanup();
#else
    ::close(server);
#endif
    return 0;
}
