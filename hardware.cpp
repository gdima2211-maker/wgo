#include "common.h"
#include <dxgi.h>
#include <intrin.h>
#include <powerbase.h>
#include <winioctl.h>
#include <cstring>
#include <vector>

void reportCpu(std::ostream& out) {
    out << "\n[Процессор]\n";
    int r[4]{};
    char brand[49]{};
    __cpuid(r, 0x80000000);
    if ((unsigned)r[0] >= 0x80000004) {
        for (int i = 0; i < 3; ++i) {
            __cpuid(r, 0x80000002 + i);
            std::memcpy(brand + i * 16, r, 16);
        }
    }
    out << "Модель: " << brand << "\n";
    __cpuid(r, 1);
    out << "SSE4.2: " << ((r[2] >> 20) & 1 ? "да" : "нет") << ", AVX: " << ((r[2] >> 28) & 1 ? "да" : "нет");
    __cpuidex(r, 7, 0);
    out << ", AVX2: " << ((r[1] >> 5) & 1 ? "да" : "нет") << "\n";

    DWORD len = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &len);
    std::vector<BYTE> buf(len);
    unsigned cores = 0;
    if (len && GetLogicalProcessorInformationEx(RelationProcessorCore,
            reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data()), &len)) {
        for (DWORD off = 0; off < len; ++cores)
            off += reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buf.data() + off)->Size;
    }
    DWORD threads = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    out << "Ядер: " << cores << ", потоков: " << threads << "\n";

    struct PowerInfo { ULONG number, maxMhz, currentMhz, mhzLimit, maxIdle, curIdle; };
    std::vector<PowerInfo> p(GetActiveProcessorCount(0));
    if (CallNtPowerInformation(ProcessorInformation, nullptr, 0, p.data(),
            (ULONG)(p.size() * sizeof(PowerInfo))) == 0 && !p.empty())
        out << "Частота по данным Windows: номинальная " << p[0].maxMhz << " МГц, лимит " << p[0].mhzLimit
            << " МГц (турбо здесь не видно)\n";
}

// SMBIOS: плата, BIOS и модули памяти без WMI
static std::string smbiosString(const BYTE* s, BYTE index) {
    if (!index) return "?";
    const char* p = reinterpret_cast<const char*>(s + s[1]);
    while (--index && *p) p += std::strlen(p) + 1;
    return *p ? p : "?";
}
static WORD word(const BYTE* p) { WORD v; std::memcpy(&v, p, 2); return v; }

void reportMemoryAndBoard(std::ostream& out) {
    out << "\n[Память, плата, BIOS]\n";
    MEMORYSTATUSEX m{sizeof(m)};
    if (GlobalMemoryStatusEx(&m))
        out << "RAM всего: " << m.ullTotalPhys / (1024 * 1024) << " МБ, свободно: "
            << m.ullAvailPhys / (1024 * 1024) << " МБ\n";

    UINT size = GetSystemFirmwareTable('RSMB', 0, nullptr, 0);
    std::vector<BYTE> data(size);
    if (size < 8 || GetSystemFirmwareTable('RSMB', 0, data.data(), size) != size) {
        out << "SMBIOS: не удалось прочитать\n";
        return;
    }
    const BYTE* p = data.data() + 8;
    const BYTE* end = data.data() + size;
    while (p + 4 <= end && p[1] >= 4 && p + p[1] <= end) {
        BYTE type = p[0], len = p[1];
        if (type == 0 && len > 5) out << "BIOS: " << smbiosString(p, p[5]) << "\n";
        if (type == 2 && len > 5) out << "Плата: " << smbiosString(p, p[4]) << " " << smbiosString(p, p[5]) << "\n";
        if (type == 17 && len >= 0x17) {
            WORD mb = word(p + 0x0C);
            if (mb != 0 && mb != 0xFFFF) {
                unsigned long sizeMb = (mb & 0x8000) ? (mb & 0x7FFF) / 1024 : mb;
                if (mb == 0x7FFF && len >= 0x20) std::memcpy(&sizeMb, p + 0x1C, 4);
                out << "Модуль " << smbiosString(p, p[0x10]) << ": " << sizeMb << " МБ, паспортная "
                    << word(p + 0x15) << " МТ/с";
                if (len >= 0x22) out << ", работает на " << word(p + 0x20) << " МТ/с";
                out << "\n";
            }
        }
        const BYTE* s = p + len;               // пропустить строки структуры
        while (s + 1 < end && (s[0] || s[1])) ++s;
        p = s + 2;
        if (type == 127) break;
    }
}

void reportGpu(std::ostream& out) {
    out << "\n[Видеокарта]\n";
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory)))) {
        out << "DXGI недоступен\n";
        return;
    }
    IDXGIAdapter1* a = nullptr;
    for (UINT i = 0; factory->EnumAdapters1(i, &a) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 d{};
        if (SUCCEEDED(a->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
            out << utf8(d.Description) << ": VRAM " << d.DedicatedVideoMemory / (1024 * 1024)
                << " МБ, общая " << d.SharedSystemMemory / (1024 * 1024) << " МБ\n";
            LARGE_INTEGER v{};
            if (SUCCEEDED(a->CheckInterfaceSupport(__uuidof(IDXGIDevice), &v))) {
                unsigned c = LOWORD(v.LowPart), build = HIWORD(v.LowPart), prod = HIWORD(v.HighPart),
                         sub = LOWORD(v.HighPart);
                out << "Драйвер: " << prod << "." << sub << "." << build << "." << c << "\n";
                if (d.VendorId == 0x10DE) {
                    unsigned n = (build % 10) * 10000 + c;
                    out << "Версия NVIDIA: " << n / 100 << "." << (n % 100 < 10 ? "0" : "") << n % 100 << "\n";
                }
            }
        }
        a->Release();
    }
    factory->Release();
}

void reportDisplays(std::ostream& out) {
    out << "\n[Мониторы]\n";
    DISPLAY_DEVICEW dd{sizeof(dd)};
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &dd, 0); ++i) {
        if (!(dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)) continue;
        DEVMODEW cur{}, mode{};
        cur.dmSize = mode.dmSize = sizeof(DEVMODEW);
        if (!EnumDisplaySettingsW(dd.DeviceName, ENUM_CURRENT_SETTINGS, &cur)) continue;
        DWORD best = cur.dmDisplayFrequency;
        for (DWORD j = 0; EnumDisplaySettingsW(dd.DeviceName, j, &mode); ++j)
            if (mode.dmPelsWidth == cur.dmPelsWidth && mode.dmPelsHeight == cur.dmPelsHeight &&
                mode.dmDisplayFrequency > best) best = mode.dmDisplayFrequency;
        out << cur.dmPelsWidth << "x" << cur.dmPelsHeight << " @ " << cur.dmDisplayFrequency
            << " Гц (максимум для этого разрешения: " << best << " Гц)\n";
    }
}

static HANDLE openDevice(const std::wstring& path) {
    return CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
}

void reportDisks(std::ostream& out) {
    out << "\n[Накопители]\n";
    for (int n = 0; n < 16; ++n) {
        HANDLE h = openDevice(L"\\\\.\\PhysicalDrive" + std::to_wstring(n));
        if (h == INVALID_HANDLE_VALUE) continue;
        DWORD got = 0;
        BYTE buf[1024]{};
        STORAGE_PROPERTY_QUERY q{StorageDeviceProperty, PropertyStandardQuery, {0}};
        out << "Диск " << n << ": ";
        if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q), buf, sizeof(buf) - 1, &got, nullptr)) {
            auto* d = reinterpret_cast<STORAGE_DEVICE_DESCRIPTOR*>(buf);
            if (d->ProductIdOffset) out << reinterpret_cast<char*>(buf + d->ProductIdOffset);
            out << (d->BusType == BusTypeNvme ? ", NVMe" : d->BusType == BusTypeSata ? ", SATA"
                    : d->BusType == BusTypeUsb ? ", USB" : ", другая шина");
        }
        DEVICE_SEEK_PENALTY_DESCRIPTOR seek{};
        q.PropertyId = StorageDeviceSeekPenaltyProperty;
        if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q), &seek, sizeof(seek), &got, nullptr))
            out << (seek.IncursSeekPenalty ? ", HDD" : ", SSD");
        else out << ", тип неизвестен";
        out << "\n";
        CloseHandle(h);
    }
    DWORD mask = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        if (!(mask & (1u << i))) continue;
        std::wstring letter{wchar_t(L'A' + i), L':'};
        if (GetDriveTypeW((letter + L"\\").c_str()) != DRIVE_FIXED) continue;
        ULARGE_INTEGER freeB{}, total{};
        if (!GetDiskFreeSpaceExW((letter + L"\\").c_str(), &freeB, &total, nullptr)) continue;
        out << utf8(letter) << " свободно " << freeB.QuadPart / (1ull << 30) << " из "
            << total.QuadPart / (1ull << 30) << " ГБ";
        HANDLE h = openDevice(L"\\\\.\\" + letter);
        if (h != INVALID_HANDLE_VALUE) {
            STORAGE_DEVICE_NUMBER num{};
            DWORD got = 0;
            if (DeviceIoControl(h, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &num, sizeof(num), &got, nullptr))
                out << " (диск " << num.DeviceNumber << ")";
            CloseHandle(h);
        }
        out << "\n";
    }
}
