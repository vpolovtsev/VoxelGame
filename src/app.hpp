#pragma once
#include "front.hpp"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <array>
#include <chrono>
#include <filesystem>
namespace vf {
// Vertical orthographic span needed to frame the whole theater at this view angle and aspect.
float overviewSpan(const View&, int fieldEdge);
class App {
  public:
    App() = default;
    explicit App(std::filesystem::path preferences) : graphicsFile(std::move(preferences)) {}
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;
    bool open(HINSTANCE, int width, int height, int show, std::string& error, bool outputSound = true);
    int run();
    void advance(float dt);
    void frame(float dt, bool vsync = true, const std::filesystem::path& capture = {});
    HWND window() const { return hwnd; }
    const Game& match() const { return game; }
    const View& view() const { return v; }
    const Ui& interface() const { return ui; }
    std::string adapter() const { return renderer.adapter(); }
    int maxSampling() const {return renderer.maxSampling();}
    bool captured() const { return captureOk; }
    void finishRendering() { renderer.finish(); }
    static std::filesystem::path executableDir();

  private:
    HWND hwnd = nullptr;
    HWND fieldWindow = nullptr;
    enum class FieldLoad { None, Preview, Deployment };
    FieldLoad fieldLoad = FieldLoad::None;
    bool showFieldOnPresent = false;
    wchar_t loadingRegion[128]{}, loadingLobby[128]{};
    Renderer renderer;
    Ui ui;
    Audio audio;
    Game game;
    View v{PlayerGraphics};
    bool ready = false, quitting = false, soundReady = false, captureOk = false,
         focused = false, leftDown = false, middleDown = false, hudReady = false;
    bool orbitDrag = false, chartDrag = false, graphicsClick = false;
    LONG_PTR windowedStyle = 0;
    WINDOWPLACEMENT windowedPlacement{sizeof(WINDOWPLACEMENT)};
    float zoomLimit = 0;
    bool key[256]{};
    Pixel lastPan{};
    RECT dragBounds{};
    std::array<std::vector<Id>, 9> groups;
    std::array<Id, 9> groupBuildings{};
    float fpsDuration = 0, previewTime = 0;
    unsigned fpsFrames = 0;
    bool graphicsPending = false, measuringPlay = false;
    std::string soundIssue;
    std::filesystem::path assets, graphicsFile;
    int pendingW = 0, pendingH = 0;
    static LRESULT CALLBACK procedure(HWND, UINT, WPARAM, LPARAM);
    LRESULT event(UINT, WPARAM, LPARAM);
    void command(Intent);
    void requestField(FieldLoad);
    void prepareField();
    void start();
    void resetCamera(bool preview = false);
    void center(V2);
    void focusSelection(float dt);
    void pan(float right, float up);
    void clampCamera();
    void refitZoomLimit();
    void pickPoint();
    void toggleFullscreen();
    void applyGraphics(GraphicsSettings);
    bool changeGraphics(Intent);
    void loadGraphics();
    bool saveGraphics() const;
    void notify(std::string);
    void releaseDrag();
    void cancel();
    void send(Action, Id target = 0);
    void train(Kind);
    void upgrade(Upgrade);
    void select(Pixel, bool additive);
    void keydown(unsigned, bool);
    void play(Cue, V2);
    void syncSelection();
};
} // namespace vf
