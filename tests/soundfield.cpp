#include "app.hpp"
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <mmdeviceapi.h>
#include <wrl/implements.h>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <ostream>
#include <sstream>
#include <stdexcept>

namespace fgcheck {
namespace {
using namespace vf;
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using Pcm = std::vector<int16_t>;
constexpr int Hz = 44100, Channels = 2, PassMs = 8500;
constexpr int frames(int ms) { return Hz * ms / 1000; }
constexpr int Pass = frames(PassMs), Total = 2 * Pass;

void checked(HRESULT hr, const char* operation) {
    if (FAILED(hr)) {
        std::ostringstream s;
        s << operation << " failed (HRESULT 0x" << std::hex << static_cast<uint32_t>(hr) << ')';
        throw std::runtime_error(s.str());
    }
}
struct Apartment {
    Apartment() { checked(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "MTA initialization"); }
    ~Apartment() { CoUninitialize(); }
};
struct Event {
    HANDLE h = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    Event() = default;
    Event(const Event&) = delete;
    ~Event() { if (h) CloseHandle(h); }
    void wait(DWORD ms, const char* what) const {
        DWORD r = WaitForSingleObject(h, ms);
        if (r == WAIT_TIMEOUT) throw std::runtime_error(std::string(what) + " timed out");
        if (r != WAIT_OBJECT_0) checked(HRESULT_FROM_WIN32(GetLastError()), what);
    }
};
// FTM: Windows calls this on a COM worker. The signal and result belong to the
// handler, not to a stack frame that could have returned on activation timeout.
class Activation final : public Microsoft::WRL::RuntimeClass<
    Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
    IActivateAudioInterfaceCompletionHandler, Microsoft::WRL::FtmBase> {
  public:
    Event ready;
    HRESULT result = E_PENDING;
    ComPtr<IAudioClient> client;
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation* op) override {
        ComPtr<IUnknown> object;
        HRESULT activated = E_PENDING;
        result = op->GetActivateResult(&activated, object.GetAddressOf());
        if (SUCCEEDED(result)) result = activated;
        if (SUCCEEDED(result)) result = object.As(&client);
        SetEvent(ready.h);
        return S_OK;
    }
};

struct Loopback {
    Event available;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioCaptureClient> capture;
    unsigned packets = 0, gaps = 0, flaggedSilent = 0;
    Loopback() {
        auto done = Microsoft::WRL::Make<Activation>();
        if (!available.h || !done || !done->ready.h) throw std::runtime_error("Cannot allocate process-loopback events");
        AUDIOCLIENT_ACTIVATION_PARAMS params{};
        params.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
        params.ProcessLoopbackParams.TargetProcessId = GetCurrentProcessId();
        // The API scopes to a PID tree. This check launches NO children.
        params.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
        PROPVARIANT prop{};
        prop.vt = VT_BLOB;
        prop.blob = {sizeof(params), reinterpret_cast<BYTE*>(&params)};
        ComPtr<IActivateAudioInterfaceAsyncOperation> operation;
        checked(ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof(IAudioClient), &prop,
                                           done.Get(), operation.GetAddressOf()), "Activate process-loopback device");
        done->ready.wait(10000, "Process-loopback activation");
        checked(done->result, "Activate this PID's audio client");
        client = std::move(done->client);
        // The virtual device need not implement GetMixFormat. Request the PCM
        // explicitly; never enumerate or substitute an endpoint or microphone.
        WAVEFORMATEX fmt{WAVE_FORMAT_PCM, Channels, Hz, Hz * 4, 4, 16, 0};
        checked(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK,
                                   0, 0, &fmt, nullptr), "Initialize stereo PCM16 process capture");
        checked(client->GetService(IID_PPV_ARGS(capture.GetAddressOf())), "Get process capture service");
        checked(client->SetEventHandle(available.h), "Set process capture event");
    }
    void drain(Pcm& pcm) {
        available.wait(2000, "Waiting for this PID's render packets");
        for (;;) {
            UINT32 n = 0;
            checked(capture->GetNextPacketSize(&n), "Read packet size");
            if (!n) return;
            BYTE* data = nullptr;
            DWORD flags = 0;
            HRESULT hr = capture->GetBuffer(&data, &n, &flags, nullptr, nullptr);
            if (hr == AUDCLNT_S_BUFFER_EMPTY) return;
            checked(hr, "Read process render packet");
            // WASAPI may flag the first packet as discontinuous. Later flags are
            // failures. Only a SILENT packet represents actual zero-valued frames.
            if (packets++ && (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)) ++gaps;
            const size_t count = std::min(size_t(n) * Channels, size_t(Total) * Channels - pcm.size());
            if (flags & AUDCLNT_BUFFERFLAGS_SILENT) {
                pcm.insert(pcm.end(), count, 0);
                flaggedSilent += static_cast<unsigned>(count / Channels);
            } else {
                const auto* p = reinterpret_cast<const int16_t*>(data);
                pcm.insert(pcm.end(), p, p + count);
            }
            checked(capture->ReleaseBuffer(n), "Release process render packet");
            if (pcm.size() == size_t(Total) * Channels) return;
        }
    }
};

// An in-memory listening stage, not a battle simulation or a separate mix.
// Pose/surface/visibility lookup, emitter selection, loop starts and one-shots
// all run through Game and the shipping Audio. The two passes have the same
// moving soles during every one-shot window, including the cue-free control.
struct Stage {
    Game game;
    Camera camera;
    Stage() {
        camera.center = {12, 2, 12}; camera.span = 24; camera.yaw = 0;
        game.world.reset(24);
        game.world.fillTerrain(std::vector<Tile>(24 * 24, Tile{2, Mat::Grass}));
        for (auto& s : game.world.surface) s.wet = .18f; // firm grass during rain
        game.setClimate(Climate::Rain);
        game.players.emplace_back(); // friendly NATO, visible to listener 0
        game.units.resize(2);
        auto& tank = game.units[0]; tank.id = 17; tank.kind = Kind::Tank;
        auto& squad = game.units[1]; squad.id = 31; squad.kind = Kind::Rifle; squad.members = 5;
    }
    void place(float t, bool control) {
        auto& tank = game.units[0];
        const float driving = std::max(0.f, t - 4.2f);
        tank.hp = t < .50f ? 0.f : 1.f;
        tank.motion = .94f * sat(driving / .55f); tank.moving = tank.motion > 0;
        tank.mud = .56f * tank.motion; tank.driveBlend = tank.motion;
        tank.pos = {15, 10.5f + .75f * driving}; tank.y = 2;
        tank.previous.pos = tank.pos; tank.previous.y = tank.y;

        auto& u = game.units[1];
        // In the control the squad waits at the end of the first approach. It
        // resumes at the very same station/time as the foreground take.
        const float approach = control ? 1.4f : std::clamp(t - 1.2f, 0.f, 1.4f);
        const float march = std::max(0.f, t - 2.9f), distance = .8f * (approach + march);
        u.moving = (!control && t >= 1.2f && t < 2.6f) || t >= 2.9f;
        u.motion = u.moving ? .94f : 0.f; u.travelPhase = distance;
        u.pos = {9.5f, 9.8f + distance}; u.y = 2; u.previous.pos = u.pos; u.previous.y = u.y;
        auto& w = u.squadState.walk; w.kind = u.kind; w.count = u.members; w.anchor = u.pos;
        constexpr std::array<V2,5> stations{{{0,0},{-.40f,-.40f},{.40f,-.58f},{-.43f,-.87f},{.48f,-1.01f}}};
        for (int i = 0; i < u.members; ++i) {
            auto& m = w.members[i];
            m.current = {u.pos + stations[i], u.y, 0, distance + .09f*i, u.motion, 0};
            m.previous = m.current;
        }
    }
};
struct Mark { int ms; Cue cue; float gain; const char* name; };
constexpr Mark Marks[] = {{3500,Cue::Order,1,"idle order"}, {5500,Cue::Order,1,"load order"},
                          {6200,Cue::Rifle,.65f,"load rifle"}, {7600,Cue::Impact,.42f,"load impact"}};

void saveWave(const fs::path& path, const Pcm& pcm) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.exceptions(std::ios::failbit | std::ios::badbit);
    auto word = [&](uint16_t n){ f.write(reinterpret_cast<const char*>(&n), 2); };
    auto dword = [&](uint32_t n){ f.write(reinterpret_cast<const char*>(&n), 4); };
    const uint32_t bytes = static_cast<uint32_t>(pcm.size() * sizeof(int16_t));
    f.write("RIFF", 4); dword(36 + bytes); f.write("WAVEfmt ", 8); dword(16);
    word(WAVE_FORMAT_PCM); word(Channels); dword(Hz); dword(Hz * 4); word(4); word(16);
    f.write("data", 4); dword(bytes); f.write(reinterpret_cast<const char*>(pcm.data()), bytes);
    f.close();
}

double db(double power) { return power > 0 ? 10 * std::log10(power) : -INFINITY; }
double rmsDb(const Pcm& pcm, int start, int end) {
    double energy = 0;
    for (int i = Channels * start; i < Channels * end; ++i) {
        double v = pcm[i] / 32768.; energy += v*v;
    }
    return db(energy / (Channels * (end - start)));
}
// Matched 10 ms blocks, both ears. An engine fundamental need not get louder
// when a click cuts through it: also measure either side of a broad 700 Hz
// split. No per-bank reference gain, peak normalization or source/stem access.
using Bands = std::array<double,3>;
Bands attacks(const Pcm& pcm, int first, int last, bool footsteps) {
    std::array<Bands,3> top{};
    std::array<double,Channels> low{};
    const double alpha = 1 - std::exp(-2 * 3.141592653589793 * 700 / Hz);
    constexpr int block = frames(10);
    for (int b = first - block; b + block <= last; b += block) {
        Bands sum{};
        for (int i = b; i < b + block; ++i) for (int c = 0; c < Channels; ++c) {
            const double v = pcm[Channels*i+c] / 32768.;
            low[c] += alpha * (v - low[c]); const double high = v - low[c];
            sum[0] += v*v; sum[1] += low[c]*low[c]; sum[2] += high*high;
        }
        if (b < first) continue; // warm up filter from actual preceding audio
        for (int band = 0; band < 3; ++band) {
            double v = sum[band] / (block * Channels);
            for (auto& rank : top) if (v > rank[band]) std::swap(v, rank[band]);
        }
    }
    return top[footsteps ? 2 : 0]; // several strong blocks for boots; retain short switch clicks
}
bool contrast(const Pcm& pcm, std::ostream& log, const char* name, int first, int last, bool steps = false) {
    if (last > Pass) { log << "  FAIL: " << name << " too late for its matched control\n"; return false; }
    Bands rise{};
    // Compare locally: a footfall later in the 400 ms search window must not
    // hide an earlier click. Give the control an extra 50 ms on either side
    // for independent scheduling of the real voices in the two passes.
    const int span = steps ? last-first : frames(100);
    for (int i = first; i < last; i += span) {
        const int end = std::min(i+span, last);
        auto on = attacks(pcm, i, end, steps);
        auto bed = attacks(pcm, Pass+i-frames(50), Pass+std::min(Pass,end+frames(50)), steps);
        for (size_t k = 0; k < rise.size(); ++k)
            if (bed[k] > 0) rise[k] = std::max(rise[k], on[k]/bed[k]);
    }
    log << "  " << name << " [" << double(first)/Hz << ',' << double(last)/Hz << ") vs ["
        << double(Pass+first)/Hz << ',' << double(Pass+last)/Hz << "): best matched rise dB (wide/low/high)";
    bool emerges = false;
    for (double ratio : rise) {
        log << ' ' << db(ratio);
        emerges |= ratio >= 1.585; // gross masking screen, not an audible-identification verdict
    }
    log << (emerges ? " OK\n" : " FAIL: no transient above matched bed\n");
    return emerges;
}

bool record(Stage& stage, const fs::path& assets, AudioMode mode, const fs::path& path, std::ostream& log) {
    Audio audio; audio.mode(mode);
    std::string why;
    if (!audio.init(assets.wstring(), why)) throw std::runtime_error(why);
    Loopback tap;
    Pcm pcm; pcm.reserve(size_t(Total)*Channels);
    std::array<int, std::size(Marks)> submitted{};
    int oldFrame = 0, currentPass = 0; size_t nextMark = 0;
    stage.place(0, false);
    checked(tap.client->Start(), "Start process capture");
    const auto start = Clock::now();
    audio.ambience(stage.game, stage.camera, .03f); // active render stream before waiting for its first packet
    int longestTick = 0;
    while (int(pcm.size()/Channels) < Total) {
        tap.drain(pcm);
        const int frame = static_cast<int>(pcm.size()/Channels);
        if (Clock::now() - start > std::chrono::milliseconds(2*PassMs + 2000))
            throw std::runtime_error("Truncated process capture: only " + std::to_string(frame) + " frames before deadline");
        longestTick = std::max(longestTick, frame - oldFrame);
        if (frame == Total || frame == oldFrame) continue;
        int pass = frame / Pass, at = frame % Pass;
        if (pass != currentPass) { audio.ambience(stage.game, stage.camera, 0); currentPass = pass; }
        // The capture clock advances at real playback rate. Never fast-forward the
        // engine, or assume a thread sleep equals a particular number of WAV samples.
        stage.place(float(at)/Hz, pass != 0);
        audio.ambience(stage.game, stage.camera, float(frame - oldFrame)/Hz); oldFrame = frame;
        if (!pass) while (nextMark < std::size(Marks) && at >= frames(Marks[nextMark].ms)) {
            const auto& m = Marks[nextMark];
            V2 p = m.cue == Cue::Impact ? V2{13.5f, 11.5f} : stage.game.memberPose(stage.game.units[1],0).pos;
            audio.play({m.cue, p, m.gain}, stage.camera);
            submitted[nextMark++] = at;
        }
    }
    checked(tap.client->Stop(), "Stop process capture");
    const double elapsed = std::chrono::duration<double>(Clock::now()-start).count();
    audio.ambience(stage.game, stage.camera, 0);
    saveWave(path, pcm);
    log << path.string() << ": " << pcm.size()/Channels << " frames, wall " << elapsed << " s, packets " << tap.packets
        << ", post-start discontinuities " << tap.gaps << ", silent-flag frames " << tap.flaggedSilent
        << ", maximum host update " << 1000.*longestTick/Hz << " ms\n";
    bool ok = !tap.gaps && longestTick <= frames(100) && std::abs(elapsed - 2.*Pass/Hz) < 1 && nextMark == std::size(Marks);
    if (!ok) log << "  FAIL: incomplete, discontinuous or late capture timeline\n";
    int peak[Channels]{}, rails = 0, longestZero = 0, zeros = 0;
    for (int i = 0; i < Total; ++i) {
        for (int c = 0; c < Channels; ++c) {
            int v = pcm[Channels*i+c]; peak[c] = std::max(peak[c], std::abs(v)); rails += v == 32767 || v == -32768;
        }
        zeros = i % Pass > frames(300) && pcm[Channels*i] == 0 && pcm[Channels*i+1] == 0 ? zeros + 1 : 0;
        longestZero = std::max(longestZero, zeros);
    }
    const double left = db(std::pow(peak[0]/32768.,2)), right = db(std::pow(peak[1]/32768.,2));
    log << "  peak L/R " << left << '/' << right << " dBFS; headroom " << -std::max(left,right)
        << " dB; rail samples " << rails << "; longest digital silence after settling " << 1000.*longestZero/Hz << " ms\n";
    if (rails || !peak[0] || !peak[1] || longestZero >= frames(100)) { log << "  FAIL: silence/dropout or full-scale PCM\n"; ok = false; }
    for (int pass = 0; pass < 2; ++pass) {
        const int base = pass * Pass;
        log << "  " << (pass ? "control" : "scene") << " rain / rain+idle / common march+load RMS dBFS: ";
        for (auto w : {std::pair{220,480}, {860,1180}, {5080,5420}}) {
            const double level = rmsDb(pcm, base+frames(w.first), base+frames(w.second));
            log << level << ' '; if (!(level > -80)) { log << "(effectively silent) "; ok = false; }
        }
        log << '\n';
    }
    ok = contrast(pcm, log, "moving boots over idle", frames(1480), frames(2580), true) && ok;
    for (size_t i = 0; i < nextMark; ++i)
        ok = contrast(pcm, log, Marks[i].name, submitted[i], submitted[i]+frames(400)) && ok;
    return ok;
}
} // namespace

bool soundField(const std::filesystem::path& output, std::ostream& out) {
    const auto dir = output / "mix"; std::filesystem::create_directories(dir);
    std::ofstream file(dir / "soundfield.txt", std::ios::trunc);
    file.exceptions(std::ios::failbit | std::ios::badbit);
    std::ostringstream log; log << std::fixed << std::setprecision(3);
    bool ok = true;
    try {
        Apartment apartment;
        const auto bin = vf::App::executableDir();
        const auto exe = bin / "FieldglassCheck.exe";
        log << "Staged native listening comparison, not a live firefight. " << exe.string() << ", " << fs::file_size(exe)
            << " bytes, file clock " << fs::last_write_time(exe).time_since_epoch().count() << "; assets " << (bin/"assets").string() << '\n'
            << "Windows process loopback INCLUDE PID " << GetCurrentProcessId() << " (no children); XAudio2 -> playback stream -> WASAPI, "
            << Hz << " Hz stereo PCM16. No endpoint capture, microphone, volume change, normalization or added silence.\n"
            << "Fixed 24x24 grass stage (no random map/AI/save), wetness .18, forced Rain, NATO tank ID 17, rifle squad ID 31, "
               "camera (12,2,12) yaw 0 span 24. Submit times below, not sample-exact acoustic onsets.\n"
            << "0.00 rain; 0.50 tank idles at X/Z 15/10.5; 1.20-2.60 five boots approach from 9.5/9.8; 2.90 onward squad marches +Z; "
               "3.50 order; 4.20-4.75 tank ramps to .94 motion under load, rolls +Z; 5.50 order; 6.20 rifle at lead sole; 7.60 impact at 13.5/11.5.\n"
            << "8.50-17.00 matched bed replay (+8.50 s): omit first approach and all one-shots, keep common march, rain and motor. "
               "Native marks allow 400 ms for latency/attack; compare 100 ms slices to control with +/-50 ms tolerance. "
               "10 ms RMS, strongest block (third strongest across approach for boots); gross loss if no wide/low/high rise of 2 dB. Listening judgment remains separate.\n";
        Stage stage;
        for (auto mode : {vf::AudioMode::Generated, vf::AudioMode::Library}) {
            const auto wav = dir / (mode == vf::AudioMode::Generated ? "native-generated.wav" : "native-library.wav");
            ok = record(stage, bin/"assets", mode, wav, log) && ok;
        }
    } catch (const std::exception& e) {
        log << "  FAIL: " << e.what() << " (no alternate capture path)\n"; ok = false;
    }
    log << (ok ? "PASS\n" : "FAIL\n");
    const auto text = log.str(); file << text; file.close(); out << text;
    return ok;
}
} // namespace fgcheck
