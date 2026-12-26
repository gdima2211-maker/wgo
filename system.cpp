#include "common.h"
#include <powrprof.h>
#include <filesystem>
#include <fstream>

void reportWindows(std::ostream& out) {
    out << "\n[Windows]\n";
    const wchar_t* cv = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    auto build = regString(HKEY_LOCAL_MACHINE, cv, L"CurrentBuildNumber");
    out << "Версия: " << utf8(regString(HKEY_LOCAL_MACHINE, cv, L"DisplayVersion").value_or(L"?"))
        << ", редакция: " << utf8(regString(HKEY_LOCAL_MACHINE, cv, L"EditionID").value_or(L"?"))
        << ", сборка: " << utf8(build.value_or(L"?")) << "."
        << regDword(HKEY_LOCAL_MACHINE, cv, L"UBR").value_or(0) << "\n";

    GUID* scheme = nullptr;
    if (PowerGetActiveScheme(nullptr, &scheme) == ERROR_SUCCESS) {
        wchar_t name[256]{};
        DWORD size = sizeof(name);
        if (PowerReadFriendlyName(nullptr, scheme, nullptr, nullptr, (UCHAR*)name, &size) == ERROR_SUCCESS)
            out << "План питания: " << utf8(name) << "\n";
        const GUID cpu{0x54533251, 0x82be, 0x4824, {0x96, 0xc1, 0x47, 0xb6, 0x0b, 0x74, 0x0d, 0x00}};
        const GUID minCores{0x0cc5b647, 0xc1df, 0x4637, {0x89, 0x1a, 0xde, 0xc3, 0x5c, 0x31, 0x85, 0x83}};
        DWORD value = 0;
        if (PowerReadACValueIndex(nullptr, scheme, &cpu, &minCores, &value) == ERROR_SUCCESS)
            out << "Минимум непаркованных ядер: " << value << "%\n";
        else out << "Парковка ядер: не удалось прочитать\n";
        LocalFree(scheme);
    }

    auto show = [&](const char* title, std::optional<DWORD> v) {
        out << title << ": ";
        if (v) out << *v << "\n"; else out << "не задано (действует значение по умолчанию)\n";
    };
    show("HAGS, HwSchMode (2 = вкл, 1 = выкл)", regDword(HKEY_LOCAL_MACHINE,
         L"SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers", L"HwSchMode"));
    show("Game Mode (0 = выкл)", regDword(HKEY_CURRENT_USER, L"Software\\Microsoft\\GameBar", L"AutoGameModeEnabled"));
    show("Game DVR (0 = выкл)", regDword(HKEY_CURRENT_USER, L"System\\GameConfigStore", L"GameDVR_Enabled"));
    show("Фоновая запись (0 = выкл)", regDword(HKEY_CURRENT_USER,
         L"Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR", L"HistoricalCaptureEnabled"));
}

void reportCs2(std::ostream& out) {
    namespace fs = std::filesystem;
    out << "\n[CS2]\n";
    auto steam = regString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath");
    if (!steam) { out << "Steam не найден\n"; return; }
    std::ifstream vdf(fs::path(*steam) / "steamapps" / "libraryfolders.vdf");
    std::string line;
    while (std::getline(vdf, line)) {
        // строка вида:  "path"   "D:\\SteamLibrary"
        auto key = line.find("\"path\"");
        if (key == std::string::npos) continue;
        auto a = line.find('"', key + 6);
        auto b = line.rfind('"');
        if (a == std::string::npos || b <= a) continue;
        std::string raw = line.substr(a + 1, b - a - 1), path;
        for (size_t i = 0; i < raw.size(); ++i) {
            path += raw[i];
            if (raw[i] == '\\' && i + 1 < raw.size() && raw[i + 1] == '\\') ++i;
        }
        fs::path lib(std::u8string(path.begin(), path.end()));
        std::error_code ec;
        if (fs::exists(lib / "steamapps" / "appmanifest_730.acf", ec)) {
            // только буква диска: в полном пути может быть имя пользователя
            out << "Установлена на диске " << utf8(lib.root_name().wstring()) << "\n";
            return;
        }
    }
    out << "CS2 в библиотеках Steam не найдена\n";
}
