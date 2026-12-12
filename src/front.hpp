#pragma once
#include "game.hpp"
#include "mesh.hpp"
#include <string_view>
#include <utility>
struct ID2D1RenderTarget;
namespace vf {
Hit pickField(const Game&, Ray);
enum class Screen : uint8_t { Setup, Battle, Pause, Result };
enum class AudioMode : uint8_t { Generated, Library };
inline const char* samplingLabel(int mode) {
    switch(mode){case -3:return "Quality";case -2:return "Performance";case -1:return "Balanced";
                 case 1:return "Fine 1.5x";case 2:return "Ultra 2x";default:return "Native";}
}
struct BattlePace { float rate; const char* label; };
inline constexpr std::array<BattlePace,5> BattlePaces={{{.5f,"0.5x"},{.8f,"0.8x"},{1.f,"1x"},{2.f,"2x"},{4.f,"4x"}}};
inline constexpr std::array<int,8> FrameLimits={0,30,60,90,120,144,165,240};
struct GraphicsSettings {
    int nativeLighting = 2; // standalone views use cinematic lighting for reference renders
    int sampling = 0; // negative reconstructs terrain, zero is 1:1, positive supersamples the world
    int vegetation = 2, precipitation = 2;
    bool shadows = true, contactShadows = true;
    bool verticalSync = false, fullscreen = false, showFps = false;
    int frameLimit = 0; // active play only; menus and background windows sync to the display
};
inline constexpr GraphicsSettings PlayerGraphics{1}; // high, real-time native lighting
struct View : GraphicsSettings {
    Screen screen = Screen::Setup;
    Config draft{};
    int width = 1280, height = 800;
    Camera camera{};
    std::vector<Id> selected;
    Id building = 0;
    bool dragging = false, help = false, pointValid = false, cleanView = false;
    bool orbitalDesk = false;
    // Keep screen as the actual caller: the renderer uses it for survey vs. field visibility.
    bool graphics = false, nativeOnly = false, graphicsSaveFailed = false;
    bool playing() const { return screen == Screen::Battle && !help && !graphics; }
    Pixel dragStart{}, cursor{};
    Action aiming = Action::None;
    Build blueprint = Build::Barracks;
    V2 point{};
    int pace=0; // index in BattlePaces, also used by UiCmd::Speed
    float buildYaw = 0, realTime = 0, fps = 0, toastUntil = 0;
    AudioMode audio = AudioMode::Generated;
    std::string toast;
};
enum class PickScope { Player, Hostile, Inspect };
struct FieldPick { Id unit=0,building=0; };
FieldPick pickObject(const Game&,const View&,Pixel,PickScope);
// Ui returns direct enum/index values for setup choices, Kind/Build/Upgrade and Climate. MapJump uses point =
// normalized map X,Z.
enum class UiCmd : uint8_t {
    None,
    Consume,
    Start,
    Side,
    Biome,
    Faction,
    Mode,
    Climate,
    Seed,
    Audio,
    Shadows,
    Help,
    Pause,
    Resume,
    Setup,
    Quit,
    Speed,
    MapJump,
    Train,
    Build,
    Upgrade,
    Stop,
    AttackMove,
    FireGround,
    DeployMines,
    Rally,
    RotateCamera,
    Spaceport,
    OrbitOrder,
    Sampling,
    Fullscreen,
    SyncDisplay,
    StartHour,
    Graphics,
    GraphicsDefaults,
    PixelMode,
    NativeLighting,
    Vegetation,
    Precipitation,
    ContactShadows,
    ShowFps,
    FrameLimit
};
struct Intent {
    UiCmd cmd = UiCmd::None;
    int value = 0;
    V2 point{};
};
// Colors use 0xRRGGBB; fitted portraits carry a wardrobe key in the high byte.
// Unit geometry is instanced and depth-tested against traced voxels. Local yaw about Y
// then pitch/roll in model space; yaw=0 faces +Z.
struct Part {
    V3 center{}, half{};
    float yaw = 0, pitch = 0, roll = 0;
    uint32_t color = 0xffffff;
    uint16_t mesh = 0;
    Finish finish = Finish::Paint;
    uint16_t tile=0; // zero for untiled details; otherwise a 1-based authored livery slice
};
void unitParts(const Unit&, Faction, uint32_t teamColor, float time, std::vector<Part>& append);
void squadParts(const Game&,const Unit&,Faction,uint32_t teamColor,float time,std::vector<Part>& append,bool preview=false);
void vehicleParts(const World&,const Unit&,const Pose&,Faction,uint32_t teamColor,float time,std::vector<Part>& append);
void appendOrbitalParts(const Game&,const View&,float presentationTime,std::vector<Part>&);
void visitLaunchExhaust(const Game&,const View&,float presentationTime,void* sink,void (*emit)(void*,const Fx&,float age,float floor));
uint32_t teamColor(int owner, int team, int myTeam);
class Renderer {
    struct Impl;
    std::unique_ptr<Impl> p;

  public:
    Renderer();
    ~Renderer();
    void restoreOverlay();
    bool init(void* hwnd, int w, int h, std::string& error);
    bool resize(int w, int h, std::string& error);
    void draw(const Game&, const View&, float wallDt);
    ID2D1RenderTarget* overlay();
    bool present(bool vsync = true); // false when DXGI reports the window occluded
    void markCompletion();
    void waitCompletion();
    void finish();
    bool capture(const std::wstring& bmp);
    std::string adapter() const;
    uint64_t sceneUploadBytes() const; // CPU bytes submitted for voxel, surface, intel and imprint buffers in the last draw
    uint32_t weatherInstances() const; // quads submitted by the most recent weather draw, not visible-pixel count
    int maxSampling() const;
    std::pair<int,int> worldExtent() const;
    void startProfile();
    std::array<double,5> endProfile(); // upload, sun+reflected meshes, terrain, actors/effects, reconstruction/resolve (ms)
    std::array<double,2> nativeStages() const; // GPU milliseconds: primary visibility, surface lighting; valid after endProfile()
};
class Ui {
    struct Impl;
    std::unique_ptr<Impl> p;

  public:
    Ui();
    ~Ui();
    bool targetLost() const;
    void releaseTarget(); // before replacing the swap-chain surface
    void draw(ID2D1RenderTarget*, const Game&, const View&);
    Intent hit(float x, float y) const;
};
class Audio {
    struct Impl;
    std::unique_ptr<Impl> p;

  public:
    Audio();
    ~Audio();
    bool init(const std::wstring& assetDirectory, std::string& error);
    void mode(AudioMode);
    void play(const Sound&, const Camera&);
    void ambience(const Game&, const Camera&, float wallDt);
};
bool testAudio(const std::wstring& assets, std::ostream& out);
bool testModels(std::ostream& out);
} // namespace vf
