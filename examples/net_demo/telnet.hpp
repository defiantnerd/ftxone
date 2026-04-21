#pragma once
#include <cstdint>
#include <string>

// Minimal telnet negotiation for terminal size (NAWS) and raw-mode setup.
namespace telnet {

constexpr uint8_t IAC  = 0xFF;
constexpr uint8_t DONT = 0xFE;
constexpr uint8_t DO   = 0xFD;
constexpr uint8_t WONT = 0xFC;
constexpr uint8_t WILL = 0xFB;
constexpr uint8_t SB   = 0xFA;
constexpr uint8_t SE   = 0xF0;

constexpr uint8_t OPT_ECHO = 0x01;
constexpr uint8_t OPT_SGA  = 0x03;  // Suppress Go Ahead
constexpr uint8_t OPT_NAWS = 0x1F;  // Negotiate About Window Size

struct WindowSize { int cols; int rows; };

// Returns the telnet setup bytes to send immediately after accept().
// Tells the client: we echo, suppress go-ahead, and please send your window size.
inline std::string make_preamble() {
    return std::string{
        char(IAC), char(WILL), char(OPT_ECHO),
        char(IAC), char(WILL), char(OPT_SGA),
        char(IAC), char(DO),   char(OPT_SGA),
        char(IAC), char(DO),   char(OPT_NAWS),
    };
}

// Walks the raw byte stream in buf, strips all IAC sequences, and writes clean
// VT100 bytes to clean_out. Updates ws if a complete NAWS subnegotiation is found.
// Returns true if a NAWS window size was received.
// Incomplete sequences at the end are left in buf for the next call.
inline bool strip_telnet(std::string& buf,
                          std::string& clean_out,
                          WindowSize& ws) {
    bool got_naws = false;
    size_t i = 0;

    while (i < buf.size()) {
        unsigned char c = static_cast<unsigned char>(buf[i]);

        if (c != IAC) {
            clean_out += buf[i];
            ++i;
            continue;
        }

        // Need at least 2 bytes for any IAC command.
        if (i + 1 >= buf.size()) break;  // incomplete — leave in buf

        unsigned char cmd = static_cast<unsigned char>(buf[i + 1]);

        if (cmd == SB) {
            // Subnegotiation: IAC SB <opt> <data...> IAC SE
            size_t iac_se = std::string::npos;
            for (size_t j = i + 2; j + 1 < buf.size(); ++j) {
                if (static_cast<unsigned char>(buf[j])     == IAC &&
                    static_cast<unsigned char>(buf[j + 1]) == SE) {
                    iac_se = j;
                    break;
                }
            }
            if (iac_se == std::string::npos) break;  // incomplete

            // Check if it's NAWS: IAC SB OPT_NAWS w_hi w_lo h_hi h_lo IAC SE
            if (i + 2 < buf.size() &&
                static_cast<unsigned char>(buf[i + 2]) == OPT_NAWS &&
                iac_se == i + 7) {
                int w = (static_cast<unsigned char>(buf[i + 3]) << 8) |
                         static_cast<unsigned char>(buf[i + 4]);
                int h = (static_cast<unsigned char>(buf[i + 5]) << 8) |
                         static_cast<unsigned char>(buf[i + 6]);
                if (w > 0 && h > 0) {
                    ws.cols = w;
                    ws.rows = h;
                    got_naws = true;
                }
            }
            i = iac_se + 2;  // skip past IAC SE

        } else if (cmd == WILL || cmd == WONT || cmd == DO || cmd == DONT) {
            if (i + 2 >= buf.size()) break;  // incomplete
            i += 3;

        } else if (cmd == IAC) {
            // Escaped IAC (literal 0xFF in data stream)
            clean_out += char(IAC);
            i += 2;

        } else {
            i += 2;
        }
    }

    buf = buf.substr(i);
    return got_naws;
}

}  // namespace telnet
