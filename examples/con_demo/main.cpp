// con_demo — interactive FTXUI gallery running in the local console.
// Uses ScreenInteractive::Fullscreen() — no network, no telnet.
#include "ftxui.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

using namespace ftxui;

namespace {

constexpr int PAINT_W = 80;
constexpr int PAINT_H = 40;

struct ClickDot {
    int px, py;
    std::chrono::steady_clock::time_point when;
    Mouse::Button button;
};

struct DemoState {
    std::vector<std::string> menu_entries{"Alpha", "Beta", "Gamma", "Delta", "Epsilon"};
    int menu_selected = 0;

    std::vector<std::string> toggle_entries{"ON", "OFF"};
    int toggle_selected = 0;

    bool cb_animations = true, cb_networking = false;
    bool cb_sound      = true, cb_vsync      = false;

    std::vector<std::string> radio_entries{"640x480","1280x720","1920x1080","3840x2160"};
    int radio_selected = 2;

    std::string input_username, input_message;

    int slider_r = 180, slider_g = 74, slider_b = 212;

    std::vector<ClickDot> click_dots;
    Box         paint_box;
    int         hover_x = -1, hover_y = -1;
    std::string mouse_info{"move mouse or click/drag in the canvas to paint"};
};

Element row_elem(const std::string& label, Element content) {
    return hbox({
        text(label) | size(WIDTH, EQUAL, 12) | color(Color::GrayLight),
        separator(),
        std::move(content) | xflex,
    });
}

Element make_paint_element(const std::shared_ptr<DemoState>& s) {
    auto now = std::chrono::steady_clock::now();
    s->click_dots.erase(
        std::remove_if(s->click_dots.begin(), s->click_dots.end(),
            [&](const ClickDot& d) {
                return std::chrono::duration<double>(now - d.when).count() > 5.0;
            }),
        s->click_dots.end());

    return canvas(PAINT_W, PAINT_H, [s, now](Canvas& c) {
        for (const auto& d : s->click_dots) {
            double age = std::chrono::duration<double>(now - d.when).count();
            int r = std::max(0, (int)std::round((1.0 - age / 5.0) * 6.0));
            for (int dx = -r; dx <= r; ++dx)
                for (int dy = -r; dy <= r; ++dy) {
                    if (dx * dx + dy * dy > r * r) continue;
                    int px = d.px + dx, py = d.py + dy;
                    if (px >= 0 && px < PAINT_W && py >= 0 && py < PAINT_H)
                        c.DrawPointOn(px, py);
                }
        }
        if (s->hover_x >= 0 && s->paint_box.x_max > s->paint_box.x_min) {
            int hpx = (s->hover_x - s->paint_box.x_min) * 2 + 1;
            int hpy = (s->hover_y - s->paint_box.y_min) * 4 + 2;
            for (int d = -3; d <= 3; ++d) {
                if (d == 0) continue;
                if (hpx + d >= 0 && hpx + d < PAINT_W) c.DrawPointOn(hpx + d, hpy);
                if (hpy + d >= 0 && hpy + d < PAINT_H) c.DrawPointOn(hpx, hpy + d);
            }
        }
    });
}

} // namespace

int main() {
    auto screen = ScreenInteractive::Fullscreen();
    auto s = std::make_shared<DemoState>();

    auto menu = Menu(&s->menu_entries, &s->menu_selected, MenuOption::Horizontal());
    auto toggle = Toggle(&s->toggle_entries, &s->toggle_selected);
    auto checkboxes = Container::Vertical({
        Checkbox("Animations", &s->cb_animations),
        Checkbox("Networking", &s->cb_networking),
        Checkbox("Sound",      &s->cb_sound),
        Checkbox("V-Sync",     &s->cb_vsync),
    });
    auto radiobox       = Radiobox(&s->radio_entries, &s->radio_selected);
    auto input_username = Input(&s->input_username, "enter username...");
    auto input_message  = Input(&s->input_message,  "enter message...");
    auto sliders = Container::Vertical({
        Slider("R", &s->slider_r, 0, 255, 1),
        Slider("G", &s->slider_g, 0, 255, 1),
        Slider("B", &s->slider_b, 0, 255, 1),
    });
    auto quit_btn = Button(" Quit ", screen.ExitLoopClosure(), ButtonOption::Simple());

    auto layout = Container::Vertical({
        menu, toggle, checkboxes, radiobox,
        input_username, input_message, sliders, quit_btn,
    });

    // ScreenInteractive (via App) subtracts the render origin from mouse
    // coordinates before dispatching, so events here are already 0-indexed
    // and directly comparable to reflect()-captured box coordinates.
    auto top = CatchEvent(layout, [s](Event e) -> bool {
        if (!e.is_mouse()) return false;
        const auto& m = e.mouse();
        s->hover_x = m.x;
        s->hover_y = m.y;

        if (m.motion != Mouse::Released && m.button != Mouse::None) {
            const auto& b = s->paint_box;
            if (b.x_max > b.x_min &&
                m.x >= b.x_min && m.x <= b.x_max &&
                m.y >= b.y_min && m.y <= b.y_max) {
                int px = std::clamp((m.x - b.x_min) * 2 + 1, 0, PAINT_W - 1);
                int py = std::clamp((m.y - b.y_min) * 4 + 2, 0, PAINT_H - 1);
                s->click_dots.push_back({px, py,
                    std::chrono::steady_clock::now(), m.button});
            }
        }

        const char* btn =
            m.button == Mouse::Left      ? "Left"    :
            m.button == Mouse::Right     ? "Right"   :
            m.button == Mouse::Middle    ? "Middle"  :
            m.button == Mouse::WheelUp   ? "Wheel↑"  :
            m.button == Mouse::WheelDown ? "Wheel↓"  : "—";
        const char* mot =
            m.motion == Mouse::Pressed  ? "pressed"  :
            m.motion == Mouse::Released ? "released" : "moved";
        s->mouse_info = std::string("pos:(") +
            std::to_string(m.x) + ", " + std::to_string(m.y) +
            ")  " + btn + "  " + mot;
        return false;
    });

    auto component = Renderer(top, [=]() -> Element {
        auto swatch = [](Color c) {
            return text("  ") | bgcolor(c) | size(WIDTH, EQUAL, 6);
        };
        auto r_sw   = swatch(Color::RGB((uint8_t)s->slider_r, 0, 0));
        auto g_sw   = swatch(Color::RGB(0, (uint8_t)s->slider_g, 0));
        auto b_sw   = swatch(Color::RGB(0, 0, (uint8_t)s->slider_b));
        auto rgb_sw = swatch(Color::RGB(
            (uint8_t)s->slider_r, (uint8_t)s->slider_g, (uint8_t)s->slider_b));

        auto paint_el = make_paint_element(s) | reflect(s->paint_box);

        return vbox({
            text(" FTXUI Console Demo ") | bold | hcenter | color(Color::Cyan),
            separator(),
            row_elem(" Menu ",       menu->Render() | frame | size(HEIGHT, LESS_THAN, 6)),
            separator(),
            row_elem(" Toggle ",     toggle->Render()),
            separator(),
            row_elem(" Checkbox ",   checkboxes->Render()),
            separator(),
            row_elem(" Resolution ", radiobox->Render()),
            separator(),
            row_elem(" Username ",   input_username->Render()),
            separator(),
            row_elem(" Message ",    input_message->Render()),
            separator(),
            row_elem(" Color ", hbox({
                vbox({
                    sliders->Render(),
                    hbox({
                        text("R:" + std::to_string(s->slider_r) + " "),
                        text("G:" + std::to_string(s->slider_g) + " "),
                        text("B:" + std::to_string(s->slider_b)),
                    }) | color(Color::GrayLight),
                }),
                separator(),
                vbox({
                    hbox({r_sw, g_sw, b_sw}) | center,
                    rgb_sw | size(WIDTH, EQUAL, 18) | center,
                }) | center,
            })),
            separator(),
            row_elem(" Mouse ", vbox({
                text(s->mouse_info) | dim,
                paint_el,
            })),
            separator(),
            hbox({ filler(), quit_btn->Render(), filler() }),
            text("  Tab/arrows: navigate  •  Ctrl+C: quit  •  resize window to scroll") |
                hcenter | dim,
        }) | border;
    });

    screen.Loop(component);
    return 0;
}
