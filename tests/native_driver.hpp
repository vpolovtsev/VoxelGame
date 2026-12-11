#pragma once
#include "app.hpp"
#include <stdexcept>
namespace fgcheck {
using namespace vf;
namespace fs = std::filesystem;
inline void require(bool ok, const std::string& why) {
    if (!ok)
        throw std::runtime_error(why);
}
bool engagement(const fs::path& output, std::ostream& out);
struct Driver {
    App app;
    fs::path dir;
    explicit Driver(fs::path output, bool sound = false) : dir(std::move(output)) {
        if (!dir.empty())
            fs::create_directories(dir);
        std::string error;
        if (!app.open(GetModuleHandleW(nullptr), 1280, 800, SW_SHOWNORMAL, error, sound))
            throw std::runtime_error("Window/device initialization: " + error);
        draw();
    }
    void pump() {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    void draw(float dt = 0) {
        pump();
        app.frame(dt, false);
    }
    void capture(const wchar_t* filename) {
        pump();
        app.frame(0, false, dir / filename);
        require(app.captured(), "Backbuffer capture failed");
    }
    void mouse(UINT msg, Pixel p, WPARAM keys = 0) {
        SendMessageW(app.window(), msg, keys, MAKELPARAM(int(std::lround(p.x)), int(std::lround(p.y))));
    }
    void click(Pixel p, bool right = false) {
        mouse(WM_MOUSEMOVE, p);
        mouse(right ? WM_RBUTTONDOWN : WM_LBUTTONDOWN, p, right ? MK_RBUTTON : MK_LBUTTON);
        mouse(right ? WM_RBUTTONUP : WM_LBUTTONUP, p);
        draw();
    }
    void press(unsigned k) {
        SendMessageW(app.window(), WM_KEYDOWN, k, 0);
        SendMessageW(app.window(), WM_KEYUP, k, 0);
        draw();
    }
    bool find(UiCmd cmd, int val, Pixel& result) {
        const View& v = app.view();
        for (int y = 2; y < v.height; y += 5)
            for (int x = 2; x < v.width; x += 5) {
                auto i = app.interface().hit(float(x), float(y));
                if (i.cmd == cmd && (val < 0 || i.value == val)) {
                    result = {float(x), float(y)};
                    return true;
                }
            }
        return false;
    }
    void button(UiCmd c, int val = -1) {
        Pixel p;
        require(find(c, val, p),
                "HUD button not available: " + std::to_string(int(c)) + "/" + std::to_string(val));
        click(p);
    }
    void speed(float rate) {
        for (int i = 0; i < int(BattlePaces.size()); ++i)
            if (BattlePaces[i].rate == rate) {
                button(UiCmd::Speed, i);
                return;
            }
        throw std::runtime_error("No such battle clock rate: " + std::to_string(rate));
    }
    int current(UiCmd c) const {
        auto& d = app.view().draft;
        switch (c) {
        case UiCmd::Biome:
            return int(d.biome);
        case UiCmd::Side:
            return d.side;
        case UiCmd::Climate:
            return int(d.climate);
        case UiCmd::Mode:
            return int(d.mode);
        case UiCmd::Faction:
            return int(d.faction);
        case UiCmd::StartHour:
            return int(d.startHour);
        default:
            return -1;
        }
    }
    void choose(UiCmd c, int n) {
        for (int tries = 0; current(c) != n && tries < 6; ++tries) {
            Pixel p;
            if (find(c, n, p))
                click(p);
            else
                button(c);
        }
        require(current(c) == n, "Setup choice is not reachable: " + std::to_string(int(c)));
    }
    bool exposed(Pixel p) const {
        auto& v = app.view();
        return p.x >= 1 && p.y >= 1 && p.x < v.width - 2 && p.y < v.height - 2 &&
               app.interface().hit(std::round(p.x), std::round(p.y)).cmd == UiCmd::None;
    }
    Pixel screen(V2 pos, float height) const {
        auto& v = app.view();
        return v.camera.project({pos.x, height, pos.z}, v.width, v.height);
    }
    void mapCenter(V2 q) {
        const View& v = app.view();
        float best = 10.f;
        Pixel p{};
        for (int y = 2; y < v.height; y += 3)
            for (int x = 2; x < v.width; x += 3) {
                auto i = app.interface().hit(float(x), float(y));
                if (i.cmd == UiCmd::MapJump) {
                    float d = dot(i.point - q, i.point - q);
                    if (d < best) {
                        best = d;
                        p = {float(x), float(y)};
                    }
                }
            }
        require(best < .02f, "Cannot navigate the tactical map");
        float extent = float(app.match().world.size);
        V2 expected = app.interface().hit(p.x, p.y).point * extent;
        expected.x = std::clamp(expected.x, .5f, extent - .5f);
        expected.z = std::clamp(expected.z, .5f, extent - .5f);
        click(p);
        require(len(xz(v.camera.center) - expected) < .02f, "Chart click did not move the camera");
    }
};
} // namespace fgcheck
