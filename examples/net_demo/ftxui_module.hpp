#pragma once
// NOTE: tchar must be defined before including this header.
// Include your project's platform/types header first.

#include "module.hpp"
#include "ftxui.hpp"                  // amalgamated — add lib/ftxui_amalgated to include path
#include "telnet.hpp"
#include "terminal_input_parser.hpp"

#include <chrono>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

/**
 * Base class for FTXUI mini-applications hosted inside a Module.
 *
 * The host drives the lifecycle:
 *   - OnReceive() feeds raw bytes (telnet stream); NAWS updates mCols/mRows.
 *   - Idle()      renders one frame and dispatches queued input events.
 *   - OnDisconnect() sends the terminal cleanup sequence.
 *
 * Subclass contract:
 *   - Override CreateComponent() to return your ftxui::Component tree (called once).
 *   - Override OnIdle()           for per-frame logic after events are dispatched.
 *   - Override OnConnected()      for one-time setup after the alt-screen is sent.
 *   - Override OnFtxuiDisconnect() to react before the terminal is restored.
 */
class FtxuiModule : public Module {
protected:
    FtxuiModule(IOConnection* connection, void* token, const tchar* arguments);
public:
    ~FtxuiModule() override = default;

    // Sealed — the host calls these; do not override in subclasses.
    void OnReceive(const uint8_t* message, size_t len) final;
    void OnDisconnect() final;
    void Idle() final;

    // May be called before the first Idle() to set initial terminal size
    // (e.g. from a pre-loop NAWS negotiation).
    void SetDimensions(int cols, int rows) { mCols = cols; mRows = rows; }

    // ── Subclass interface ────────────────────────────────────────────────────
    virtual ftxui::Component CreateComponent() = 0;
    virtual void OnIdle() {}
    virtual void OnConnected() {}
    virtual void OnFtxuiDisconnect() {}

protected:
    int mCols = 80;
    int mRows = 24;

    // Bytes sent per second, updated every ~1 s inside Idle().
    const std::size_t& GetBwPerSec() const { return mBwPerSec; }

private:
    using clock = std::chrono::steady_clock;

    std::string                                  mTelnetBuf;
    std::vector<ftxui::Event>                    mPendingEvents;
    std::unique_ptr<ftxui::TerminalInputParser>  mParser;
    ftxui::Component                             mComponent;
    bool                                         mStarted = false;

    // Bandwidth tracking
    std::size_t      mBwAcc     = 0;
    std::size_t      mBwPerSec  = 0;
    clock::time_point mBwTick   {clock::now()};

    // ESC-sequence disambiguation timer
    clock::time_point mLastIdle {clock::now()};

    // Delta-diff state: previous frame's cells (flat, row-major)
    std::vector<ftxui::Cell> mPrevCells;
    int mPrevCols = 0;
    int mPrevRows = 0;

    static bool SameStyle(const ftxui::Cell& a, const ftxui::Cell& b);
    static bool CellsEqual(const ftxui::Cell& a, const ftxui::Cell& b);
    static void EmitCellStyle(std::string& out,
                               const ftxui::Cell& prev,
                               const ftxui::Cell& next);
    std::string BuildDiff(const ftxui::Screen& screen) const;
};

// ── Inline implementations ────────────────────────────────────────────────────

inline FtxuiModule::FtxuiModule(IOConnection* conn, void* token, const tchar* args)
    : Module(conn, token, args) {
    mParser = std::make_unique<ftxui::TerminalInputParser>(
        [this](ftxui::Event e) { mPendingEvents.push_back(std::move(e)); });
}

inline void FtxuiModule::OnReceive(const uint8_t* message, size_t len) {
    mTelnetBuf.append(reinterpret_cast<const char*>(message), len);
    std::string clean;
    telnet::WindowSize ws{mCols, mRows};
    if (telnet::strip_telnet(mTelnetBuf, clean, ws)) {
        mCols = ws.cols;
        mRows = ws.rows;
    }
    for (char c : clean) mParser->Add(c);
}

inline void FtxuiModule::Idle() {
    // Advance ESC-disambiguation timer.
    auto now = clock::now();
    int elapsed_ms = static_cast<int>(
        std::chrono::duration_cast<std::chrono::milliseconds>(now - mLastIdle).count());
    mLastIdle = now;
    mParser->Timeout(elapsed_ms);

    if (!mStarted) {
        mComponent = CreateComponent();
        static const std::string kEnter =
            "\x1B[?1049h\x1B[?25l\x1B[2J\x1B[H\x1B[?1003h\x1B[?1006h";
        Send(reinterpret_cast<const uint8_t*>(kEnter.data()), kEnter.size());
        mStarted = true;
        OnConnected();
    }

    // Dispatch pending events; honour Ctrl+C / Ctrl+Q as a safety exit.
    for (auto& ev : mPendingEvents) {
        if (ev == ftxui::Event::CtrlC || ev == ftxui::Event::CtrlQ) {
            Exit();
            mPendingEvents.clear();
            return;
        }
        if (ev.is_mouse()) {
            ev.mouse().x--;
            ev.mouse().y--;
        }
        mComponent->OnEvent(ev);
    }
    mPendingEvents.clear();

    // Render frame.
    auto screen = ftxui::Screen::Create(ftxui::Dimensions{mCols, mRows});
    ftxui::Render(screen, mComponent->Render());

    bool resized = (mCols != mPrevCols || mRows != mPrevRows);
    std::string frame;
    if (resized) {
        frame  = "\x1B[H";
        frame += screen.ToString();
    } else {
        frame = BuildDiff(screen);
    }

    if (!frame.empty())
        Send(reinterpret_cast<const uint8_t*>(frame.data()), frame.size());

    // Update prev-cells snapshot.
    if (resized) {
        mPrevCols = mCols;
        mPrevRows = mRows;
        mPrevCells.resize(static_cast<std::size_t>(mCols) * mRows);
    }
    for (int y = 0; y < mRows; ++y)
        for (int x = 0; x < mCols; ++x)
            mPrevCells[static_cast<std::size_t>(y) * mCols + x] = screen.CellAt(x, y);

    // Bandwidth accounting.
    mBwAcc += frame.size();
    auto bw_now = clock::now();
    long long bw_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        bw_now - mBwTick).count();
    if (bw_ms >= 1000) {
        mBwPerSec = mBwAcc * 1000 / static_cast<std::size_t>(bw_ms);
        mBwAcc  = 0;
        mBwTick = bw_now;
    }

    OnIdle();
}

inline void FtxuiModule::OnDisconnect() {
    OnFtxuiDisconnect();
    static const std::string kLeave =
        "\x1B[?1003l\x1B[?1006l\x1B[?25h\x1B[?1049l";
    Send(reinterpret_cast<const uint8_t*>(kLeave.data()), kLeave.size());
}

inline bool FtxuiModule::SameStyle(const ftxui::Cell& a, const ftxui::Cell& b) {
    return a.foreground_color  == b.foreground_color  &&
           a.background_color  == b.background_color  &&
           a.bold              == b.bold              &&
           a.dim               == b.dim               &&
           a.italic            == b.italic            &&
           a.underlined        == b.underlined        &&
           a.underlined_double == b.underlined_double &&
           a.blink             == b.blink             &&
           a.inverted          == b.inverted          &&
           a.strikethrough     == b.strikethrough;
}

inline bool FtxuiModule::CellsEqual(const ftxui::Cell& a, const ftxui::Cell& b) {
    return a.character == b.character && SameStyle(a, b);
}

// Replicates FTXUI's internal UpdateCellStyle() (file-scope in screen.cpp).
// Emits only the SGR codes needed to go from `prev` to `next` terminal style.
inline void FtxuiModule::EmitCellStyle(std::string& out,
                                        const ftxui::Cell& prev,
                                        const ftxui::Cell& next) {
    if ((next.bold ^ prev.bold) | (next.dim ^ prev.dim)) {
        if ((prev.bold && !next.bold) || (prev.dim && !next.dim))
            out += "\x1B[22m";
        if (next.bold) out += "\x1B[1m";
        if (next.dim)  out += "\x1B[2m";
    }
    if (next.underlined != prev.underlined ||
        next.underlined_double != prev.underlined_double) {
        out += (next.underlined        ? "\x1B[4m"
              : next.underlined_double ? "\x1B[21m"
                                       : "\x1B[24m");
    }
    if (next.blink         != prev.blink)
        out += next.blink         ? "\x1B[5m"  : "\x1B[25m";
    if (next.inverted      != prev.inverted)
        out += next.inverted      ? "\x1B[7m"  : "\x1B[27m";
    if (next.italic        != prev.italic)
        out += next.italic        ? "\x1B[3m"  : "\x1B[23m";
    if (next.strikethrough != prev.strikethrough)
        out += next.strikethrough ? "\x1B[9m"  : "\x1B[29m";
    if (next.foreground_color != prev.foreground_color ||
        next.background_color != prev.background_color) {
        out += "\x1B[";
        next.foreground_color.PrintTo(out, false);
        out += 'm';
        out += "\x1B[";
        next.background_color.PrintTo(out, true);
        out += 'm';
    }
}

// Builds a minimal ANSI update string containing only the cells that differ
// from the previous frame.
//
// Two cost-saving techniques are layered:
//
//  1. Emitted-style tracker — carries the terminal's current SGR state across
//     all cursor jumps so redundant attribute codes are never repeated.
//
//  2. Gap filling — when two changed cells are in the same row and the
//     unchanged cells between them (a) all share the current emitted style and
//     (b) are cheaper to re-emit as characters than a cursor-position command,
//     the gap is bridged inline instead of issuing a new cursor move.
//     Break-even: a cursor-position command is ~9 bytes; each same-style ASCII
//     cell is 1 byte, so gaps up to 8 same-style cells are always filled.
inline std::string FtxuiModule::BuildDiff(const ftxui::Screen& screen) const {
    static constexpr int kCursorMoveCost = 9; // \x1B[RR;CCCH worst-case
    const ftxui::Cell default_cell;
    std::string out;
    int cursor_col = -1, cursor_row = -1;
    ftxui::Cell emitted = default_cell;

    for (int y = 0; y < mRows; ++y) {
        for (int x = 0; x < mCols; ++x) {
            const ftxui::Cell& curr = screen.CellAt(x, y);
            const ftxui::Cell& prev = mPrevCells[static_cast<std::size_t>(y) * mCols + x];
            if (CellsEqual(curr, prev)) continue;

            // Try gap filling before falling back to a cursor-position command.
            bool gap_filled = false;
            if (cursor_row == y && cursor_col >= 0 && cursor_col < x) {
                // Measure the cost of re-emitting the unchanged gap cells.
                // Only worth it when all gap cells share the current emitted
                // style (zero SGR overhead) and their raw chars are fewer
                // bytes than a cursor-position command.
                int fill_cost = 0;
                bool fill_ok  = true;
                for (int gx = cursor_col; gx < x; ++gx) {
                    const ftxui::Cell& gc =
                        mPrevCells[static_cast<std::size_t>(y) * mCols + gx];
                    if (!SameStyle(gc, emitted)) { fill_ok = false; break; }
                    fill_cost += gc.character.empty()
                                     ? 1
                                     : static_cast<int>(gc.character.size());
                }
                if (fill_ok && fill_cost < kCursorMoveCost) {
                    for (int gx = cursor_col; gx < x; ++gx) {
                        const ftxui::Cell& gc =
                            mPrevCells[static_cast<std::size_t>(y) * mCols + gx];
                        out += gc.character.empty() ? " " : gc.character;
                    }
                    cursor_col = x;
                    gap_filled = true;
                }
            }

            if (!gap_filled && (cursor_row != y || cursor_col != x)) {
                out += "\x1B[";
                out += std::to_string(y + 1);
                out += ';';
                out += std::to_string(x + 1);
                out += 'H';
                cursor_row = y;
                cursor_col = x;
            }

            EmitCellStyle(out, emitted, curr);
            emitted = curr;
            out += curr.character.empty() ? " " : curr.character;
            ++cursor_col;
        }
    }
    EmitCellStyle(out, emitted, default_cell);
    return out;
}
