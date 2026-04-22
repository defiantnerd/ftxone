# ftxone

**ftxone** is a single-file distribution of [FTXUI](https://github.com/ArthurSonzogni/FTXUI), the C++ terminal UI framework by Arthur Sonzogni.

It collapses the entire FTXUI library into two files — `ftxui.hpp` and `ftxui.cpp` — so you can drop them into any C++17 project without needing Git submodules, `FetchContent`, or a separate CMake build for the library.

---

## Why amalgamate?

FTXUI's standard distribution is a multi-directory project with dozens of source files. That is the right choice for the library itself, but it adds friction when you want to:

- embed FTXUI in a project that does not already use CMake or the other build systems,
- avoid submodule or package-manager dependencies,
- use it in an embedded environment with compiling restraints
- ship a self-contained code drop to a team or client, or
- just have `#include "ftxui.hpp"` be the complete answer.

ftxone provides a pre-amalgamated snapshot of **FTXUI v6.1.9** that works as a plain compile unit with any C++17 compiler.

---

## Files

| File | Purpose |
|------|---------|
| `ftxui.hpp` | Single include — exposes the complete FTXUI public API |
| `ftxui.cpp` | Single compile unit — add this one file to your build |
| `amalgamate.py` | Regenerates `ftxui.hpp` / `ftxui.cpp` from a fresh FTXUI checkout |

---

## Usage

### Option 1 — drop-in (no CMake required)

Copy `ftxui.hpp` and `ftxui.cpp` into your project tree, then add `ftxui.cpp` to your compile step.

**GCC / Clang:**
```bash
g++ -std=c++17 my_app.cpp ftxui.cpp -o my_app
```

**MSVC:**
```cmd
cl /std:c++17 /utf-8 my_app.cpp ftxui.cpp
```

In your source:
```cpp
#include "ftxui.hpp"

int main() {
    using namespace ftxui;
    auto screen = ScreenInteractive::Fullscreen();
    auto component = Renderer([] {
        return text("Hello from ftxone!") | border;
    });
    screen.Loop(component);
}
```

### Option 2 — CMake via `add_subdirectory`

```cmake
add_subdirectory(ftxone)                       # defines the ftxone target
target_link_libraries(my_target PRIVATE ftxone)
```

```cpp
#include "ftxui.hpp"   // that's it — full FTXUI API available
```

---

## Building the examples

```bash
# Configure
cmake -B build -S .

# Build (all examples on by default)
cmake --build build --config Release

# Or skip examples
cmake -B build -S . -DFTXONE_BUILD_EXAMPLES=OFF
```

---

## con_demo example

`examples/con_demo/` is a self-contained console application that runs the FTXUI gallery directly in your local terminal using `ScreenInteractive::Fullscreen()`.

**Run:**
```bash
./build/examples/con_demo/Release/con_demo.exe   # Windows
./build/examples/con_demo/con_demo               # Linux / macOS
```

Press **Quit** or **Ctrl+C** to exit.

### What it demonstrates

- Standard `ScreenInteractive` usage — the simplest way to embed FTXUI in a console app
- Full widget set: menu, toggle, checkboxes, radiobox, text inputs, RGB sliders
- Mouse tracking with a click-to-paint braille canvas
- A complete, single-file FTXUI application (~200 lines)

---

## net_demo example

`examples/net_demo/` is a TCP server that accepts a single telnet connection and renders a live interactive FTXUI gallery into the remote terminal at ~30 fps.

**Run:**
```bash
./build/examples/net_demo/Release/net_demo.exe   # Windows
./build/examples/net_demo/net_demo               # Linux / macOS
```

**Connect:**
```bash
telnet localhost 2323
```
Or PuTTY: host `localhost`, port `2323`, connection type `Telnet`.

**Kill before rebuild (Windows):**
```bash
taskkill /F /IM net_demo.exe
```

### What it demonstrates

- Rendering FTXUI to a remote terminal without a real console handle
- Delta-diff output — only changed cells are transmitted each frame
- Telnet NAWS negotiation for automatic terminal-size detection
- SGR extended mouse tracking (click and drag to paint on the canvas)
- Live bandwidth counter displayed in the status bar

The demo is built on a small `Module` / `IOConnection` abstraction (see `module.hpp`, `ftxui_module.hpp`) that cleanly separates FTXUI rendering from TCP transport, making it easy to adapt to other connection types.

---

## Platform notes

| Platform | Status |
|----------|--------|
| Windows (MSVC) | Fully supported |
| Linux (GCC / Clang) | Fully supported |
| macOS (Clang) | Fully supported |

On Windows the `net_demo` links `ws2_32` automatically via CMake.  
The ftxone library itself has no extra link dependencies.

---

## Regenerating from a newer FTXUI

`ftxui.hpp` and `ftxui.cpp` are pre-generated from FTXUI v6.1.9. To regenerate from a different version:

```bash
# Clone the desired FTXUI tag into lib/FTXUI
git clone --branch v6.1.9 https://github.com/ArthurSonzogni/FTXUI lib/FTXUI

# Regenerate
python amalgamate.py
```

The script writes directly to the project root, overwriting `ftxui.hpp` and `ftxui.cpp`. It also applies a small set of name-collision fixes required for the single-translation-unit build (documented inside `amalgamate.py`).

---

## License

ftxone is a redistribution of FTXUI and carries the same MIT License.

```
The MIT License

Copyright (c) 2019 Arthur Sonzogni.

Permission is hereby granted, free of charge, to any person obtaining a
copy of this software and associated documentation files (the "Software"),
to deal in the Software without restriction, including without limitation
the rights to use, copy, modify, merge, publish, distribute, sublicense,
and/or sell copies of the Software, and to permit persons to whom the
Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
DEALINGS IN THE SOFTWARE.
```

See [LICENSE](LICENSE) for the full text.

The amalgamation tooling and `net_demo` example are original work released under the same MIT License.
