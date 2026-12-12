#include "app.hpp"
#include <exception>

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int show) {
    try {
        vf::App game(vf::App::executableDir() / L"Fieldglass.graphics");
        std::string error;
        if (game.open(instance, 1440, 900, show, error))
            return game.run();
        MessageBoxA(nullptr, error.c_str(), "Fieldglass could not start", MB_ICONERROR);
    } catch (const std::exception& e) {
        MessageBoxA(nullptr, e.what(), "Fieldglass", MB_ICONERROR);
    }
    return 1;
}
