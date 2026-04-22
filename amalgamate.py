#!/usr/bin/env python3
"""
Regenerate ftxui.hpp and ftxui.cpp from the FTXUI source tree.

Usage:
    python amalgamate.py

The FTXUI source must be present at lib/FTXUI/.  Clone it with:
    git clone https://github.com/ArthurSonzogni/FTXUI lib/FTXUI
or check out a specific tag:
    git clone --branch v6.1.9 https://github.com/ArthurSonzogni/FTXUI lib/FTXUI

The generated files (ftxui.hpp and ftxui.cpp) are written to the project root.
"""

import os
import re
import sys
from pathlib import Path

FTXUI_DIR  = Path("lib/FTXUI")
INCLUDE    = FTXUI_DIR / "include"
SRC        = FTXUI_DIR / "src"
OUT        = Path(".")

# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

FTXUI_INCLUDE_RE = re.compile(
    r'^\s*#\s*include\s*[<"]ftxui/[^>"]*[>"]')

SYSTEM_INCLUDE_RE = re.compile(
    r'^\s*#\s*include\s*<([^>]+)>\s*$', re.MULTILINE)

GUARD_IFNDEF_RE = re.compile(r'^\s*#\s*ifndef\s+(\w+)\s*$')
GUARD_DEFINE_RE = re.compile(r'^\s*#\s*define\s+(\w+)\s*$')
GUARD_ENDIF_RE  = re.compile(r'^\s*#\s*endif\b')
PRAGMA_ONCE_RE  = re.compile(r'^\s*#\s*pragma\s+once\s*$')


def strip_include_guard(lines: list[str]) -> list[str]:
    """Remove the outermost #ifndef/#define...#endif include guard."""
    i = 0
    n = len(lines)

    # Skip blank lines / C-style comment header
    while i < n and (not lines[i].strip() or lines[i].strip().startswith('//')):
        i += 1

    # #pragma once?
    if i < n and PRAGMA_ONCE_RE.match(lines[i]):
        return lines[:i] + lines[i+1:]

    # #ifndef GUARD
    if i >= n:
        return lines
    m = GUARD_IFNDEF_RE.match(lines[i])
    if not m:
        return lines
    guard = m.group(1)
    start_ifndef = i
    i += 1

    # #define GUARD
    while i < n and not lines[i].strip():
        i += 1
    if i >= n or not GUARD_DEFINE_RE.match(lines[i]):
        return lines
    start_define = i
    i += 1

    # Find the last #endif (the one that closes the guard)
    last_endif = -1
    for j in range(n - 1, i - 1, -1):
        if GUARD_ENDIF_RE.match(lines[j]):
            last_endif = j
            break
    if last_endif < 0:
        return lines

    return lines[:start_ifndef] + lines[start_define+1:last_endif] + lines[last_endif+1:]


def strip_ftxui_includes(lines: list[str]) -> list[str]:
    """Remove all #include "ftxui/..." and #include <ftxui/...> lines."""
    return [ln for ln in lines
            if not FTXUI_INCLUDE_RE.match(ln)]


def collect_system_includes(lines: list[str]) -> list[str]:
    """Return unique system include lines preserving first-seen order."""
    seen = set()
    result = []
    for ln in lines:
        m = SYSTEM_INCLUDE_RE.match(ln)
        if m:
            key = m.group(1)
            if key not in seen:
                seen.add(key)
                result.append(ln.rstrip())
    return result


def load_and_clean(path: Path, *, strip_guard: bool = True) -> list[str]:
    """Read a file, strip guard and ftxui-includes, return cleaned lines."""
    try:
        text = path.read_text(encoding='utf-8', errors='replace')
    except FileNotFoundError:
        print(f"  [skip] not found: {path}", file=sys.stderr)
        return []
    lines = text.splitlines(keepends=True)
    if strip_guard:
        lines = strip_include_guard(lines)
    lines = strip_ftxui_includes(lines)
    return lines


# ---------------------------------------------------------------------------
# Ordered lists
# ---------------------------------------------------------------------------

PUBLIC_HEADERS = [
    # util
    "util/autoreset.hpp",
    "util/warn_windows_macro.hpp",
    # screen (bottom-up dependency order)
    "screen/string.hpp",
    "screen/color.hpp",       # Color must precede color_info (which uses Palette16/256)
    "screen/color_info.hpp",
    "screen/box.hpp",
    "screen/cell.hpp",
    "screen/surface.hpp",
    "screen/pixel.hpp",
    "screen/image.hpp",
    "screen/terminal.hpp",
    "screen/screen.hpp",
    "screen/deprecated.hpp",
    # util (depends on screen/string)
    "util/ref.hpp",
    # dom (strict dependency order — elements.hpp is the "top", take_any_args after it)
    "dom/direction.hpp",
    "dom/flexbox_config.hpp",
    "dom/linear_gradient.hpp",
    "dom/selection.hpp",
    "dom/requirement.hpp",
    "dom/canvas.hpp",
    "dom/node.hpp",
    "dom/elements.hpp",
    "dom/take_any_args.hpp",   # MUST be after elements.hpp (uses Element, vbox, etc.)
    "dom/deprecated.hpp",      # MUST be after elements.hpp
    "dom/table.hpp",
    # component
    "component/mouse.hpp",
    "component/event.hpp",
    "component/task.hpp",
    "component/animation.hpp",
    "component/captured_mouse.hpp",
    "component/receiver.hpp",
    "component/component_base.hpp",
    "component/component_options.hpp",
    "component/component.hpp",
    "component/loop.hpp",
    "component/app.hpp",
    "component/screen_interactive.hpp",
]

PRIVATE_HEADERS = [
    "screen/string_internal.hpp",
    "screen/util.hpp",
    "dom/box_helper.hpp",
    "dom/flexbox_helper.hpp",
    "dom/node_decorator.hpp",
    "component/task_internal.hpp",
    "component/task_queue.hpp",
    "component/task_runner.hpp",
    "component/terminal_input_parser.hpp",
]

SCREEN_SOURCES = [
    "screen/box.cpp",
    "screen/color_info.cpp",
    "screen/color.cpp",
    "screen/string.cpp",
    "screen/surface.cpp",
    "screen/terminal.cpp",
    "screen/screen.cpp",
]

DOM_SOURCES = [
    "dom/node.cpp",
    "dom/node_decorator.cpp",
    "dom/box_helper.cpp",
    "dom/flexbox_config.cpp",
    "dom/flexbox_helper.cpp",
    "dom/flexbox.cpp",
    "dom/flex.cpp",
    "dom/hbox.cpp",
    "dom/vbox.cpp",
    "dom/dbox.cpp",
    "dom/gridbox.cpp",
    "dom/text.cpp",
    "dom/separator.cpp",
    "dom/border.cpp",
    "dom/gauge.cpp",
    "dom/graph.cpp",
    "dom/spinner.cpp",
    "dom/paragraph.cpp",
    "dom/color.cpp",
    "dom/bold.cpp",
    "dom/dim.cpp",
    "dom/blink.cpp",
    "dom/inverted.cpp",
    "dom/italic.cpp",
    "dom/strikethrough.cpp",
    "dom/underlined.cpp",
    "dom/underlined_double.cpp",
    "dom/automerge.cpp",
    "dom/clear_under.cpp",
    "dom/hyperlink.cpp",
    "dom/composite_decorator.cpp",
    "dom/frame.cpp",
    "dom/focus.cpp",
    "dom/size.cpp",
    "dom/scroll_indicator.cpp",
    "dom/selection.cpp",
    "dom/selection_style.cpp",
    "dom/reflect.cpp",
    "dom/canvas.cpp",
    "dom/linear_gradient.cpp",
    "dom/table.cpp",
    "dom/util.cpp",
]

COMPONENT_SOURCES = [
    "component/animation.cpp",
    "component/event.cpp",
    "component/task.cpp",
    "component/task_queue.cpp",
    "component/task_runner.cpp",
    "component/terminal_input_parser.cpp",
    "component/component.cpp",
    "component/component_options.cpp",
    "component/container.cpp",
    "component/renderer.cpp",
    "component/catch_event.cpp",
    "component/maybe.cpp",
    "component/hoverable.cpp",
    "component/button.cpp",
    "component/checkbox.cpp",
    "component/radiobox.cpp",
    "component/input.cpp",
    "component/menu.cpp",
    "component/dropdown.cpp",
    "component/slider.cpp",
    "component/collapsible.cpp",
    "component/modal.cpp",
    "component/resizable_split.cpp",
    "component/window.cpp",
    "component/loop.cpp",
    "component/app.cpp",
    "component/util.cpp",
]

# ---------------------------------------------------------------------------
# Build ftxui.hpp
# ---------------------------------------------------------------------------

def build_header() -> str:
    out: list[str] = []
    out.append("// FTXUI amalgamated header — generated by amalgamate.py")
    out.append("// Copyright Arthur Sonzogni. MIT License.")
    out.append("#ifndef FTXUI_AMALGAMATED_HPP")
    out.append("#define FTXUI_AMALGAMATED_HPP")
    out.append("")

    for rel in PUBLIC_HEADERS:
        path = INCLUDE / "ftxui" / rel
        lines = load_and_clean(path)
        out.append(f"// ---- {rel} " + "-" * max(0, 60 - len(rel)))
        out += [ln.rstrip() for ln in lines]
        out.append("")

    out.append("#endif  // FTXUI_AMALGAMATED_HPP")
    return "\n".join(out) + "\n"


# ---------------------------------------------------------------------------
# Build ftxui.cpp
# ---------------------------------------------------------------------------

# Snippets injected immediately before a source section to fix single-TU conflicts.
SECTION_PREFIX: dict[str, str] = {
    # border.cpp and separator.cpp both define 'Charset' and 'Charsets' with
    # different array sizes.  We rename separator's copies for the duration of
    # its section via macros so there is no redefinition in the merged TU.
    "dom/separator.cpp": (
        "#define Charset  _ftxui_sep_Charset\n"
        "#define Charsets _ftxui_sep_Charsets\n"
    ),
    # frame.cpp defines 'class Focus' in its anonymous namespace, which collides
    # with the 'class Focus' forward-declared in component_base.hpp (included at
    # the top of ftxui.cpp via ftxui.hpp).  Rename the DOM-internal class.
    "dom/frame.cpp": (
        "#define Focus      _ftxui_dom_Focus\n"
        "#define FocusCursor _ftxui_dom_FocusCursor\n"
    ),
    # graph.cpp defines 'static std::string charset[]' (1-D).
    # table.cpp defines 'static std::string charset[6][6]' (2-D).
    # Both end up in the merged anonymous namespace → different-subscripts error.
    # Rename table.cpp's variable.
    "dom/table.cpp": (
        "#define charset _ftxui_table_charset\n"
    ),
    # terminal.cpp (screen layer) includes <windows.h> which re-defines DrawText
    # as DrawTextA/W.  We need to undo that before canvas.cpp so that
    # Canvas::DrawText methods are not silently renamed.
    "dom/canvas.cpp": (
        "#ifdef DrawText\n"
        "#undef DrawText\n"
        "#endif\n"
    ),
    # paragraph.cpp defines 'Elements Split(const std::string&)'.
    # input.cpp defines 'std::vector<std::string> Split(const std::string&)'.
    # Both land in the merged anonymous namespace → overload-on-return-type error.
    # Rename input.cpp's version.
    "component/input.cpp": (
        "#define Split _ftxui_input_Split\n"
    ),
}

# Lines to strip from specific source files (exact-match, newline stripped).
# Used to remove checks that are irrelevant or harmful in a single-TU build.
LINES_TO_STRIP: dict[str, set[str]] = {
    # app.cpp asserts UNICODE mode for its own build system; the amalgamated
    # build compiles fine without it — the underlying Win32 calls are guarded
    # by TCHAR-free code paths already.
    "component/app.cpp": {
        "#ifndef UNICODE",
        "#error Must be compiled in UNICODE mode",
    },
}

SECTION_SUFFIX: dict[str, str] = {
    "dom/separator.cpp": (
        "#undef Charset\n"
        "#undef Charsets\n"
    ),
    "dom/frame.cpp": (
        "#undef Focus\n"
        "#undef FocusCursor\n"
    ),
    "dom/table.cpp": (
        "#undef charset\n"
    ),
    "component/input.cpp": (
        "#undef Split\n"
    ),
}


def build_source() -> str:
    out: list[str] = []
    out.append("// FTXUI amalgamated source — generated by amalgamate.py")
    out.append("// Copyright Arthur Sonzogni. MIT License.")
    out.append('#include "ftxui.hpp"')
    out.append("")

    for rel in PRIVATE_HEADERS:
        path = SRC / "ftxui" / rel
        lines = load_and_clean(path)
        label = f"[private] {rel}"
        out.append(f"// ---- {label} " + "-" * max(0, 60 - len(label)))
        out += [ln.rstrip() for ln in lines]
        out.append("")

    for rel in SCREEN_SOURCES + DOM_SOURCES + COMPONENT_SOURCES:
        path = SRC / "ftxui" / rel
        lines = load_and_clean(path)
        if rel in LINES_TO_STRIP:
            strip = LINES_TO_STRIP[rel]
            lines = [ln for ln in lines if ln.rstrip() not in strip]
        out.append(f"// ---- {rel} " + "-" * max(0, 60 - len(rel)))
        if rel in SECTION_PREFIX:
            out.append(SECTION_PREFIX[rel])
        out += [ln.rstrip() for ln in lines]
        if rel in SECTION_SUFFIX:
            out.append(SECTION_SUFFIX[rel])
        out.append("")

    return "\n".join(out) + "\n"


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def main():
    if not FTXUI_DIR.exists():
        print(f"Error: FTXUI source not found at '{FTXUI_DIR}'.", file=sys.stderr)
        print("Clone it first:", file=sys.stderr)
        print("  git clone --branch v6.1.9 https://github.com/ArthurSonzogni/FTXUI lib/FTXUI", file=sys.stderr)
        sys.exit(1)

    print("Building ftxui.hpp ...")
    hpp = build_header()
    (OUT / "ftxui.hpp").write_text(hpp, encoding='utf-8')
    lines_h = hpp.count('\n')
    print(f"  -> ftxui.hpp  ({lines_h} lines)")

    print("Building ftxui.cpp ...")
    cpp = build_source()
    (OUT / "ftxui.cpp").write_text(cpp, encoding='utf-8')
    lines_c = cpp.count('\n')
    print(f"  -> ftxui.cpp  ({lines_c} lines)")

    total = lines_h + lines_c
    print(f"\nTotal: {total} lines across 2 files.")


if __name__ == "__main__":
    main()
