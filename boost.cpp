#include "boost.h"
#include <windows.h>
#include <tlhelp32.h>
#include <conio.h>
#include <cwchar>
#include <iostream>

static HANDLE game = nullptr;
static DWORD previous = 0;  // не 0 = приоритет меняли мы

static DWORD findProcess(const wchar_t* exe) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W e{};
    e.dwSize = sizeof(e);
    DWORD id = 0;
    for (BOOL ok = Process32FirstW(snap, &e); ok; ok = Process32NextW(snap, &e))
        if (_wcsicmp(e.szExeFile, exe) == 0) { id = e.th32ProcessID; break; }
    CloseHandle(snap);
    return id;
}

static void restore() {
    if (game && previous && WaitForSingleObject(game, 0) == WAIT_TIMEOUT) SetPriorityClass(game, previous);
    previous = 0;
}

// Ctrl+C или закрытие окна: сначала вернуть приоритет
static BOOL WINAPI onClose(DWORD) {
    restore();
    return FALSE;
}

void runGameBoost() {
    SetConsoleCtrlHandler(onClose, TRUE);
    std::cout << "Жду CS2. Любая клавиша: выйти из Game Boost.\n";
    DWORD handled = 0;
    while (!_kbhit()) {
        if (!game) {
            DWORD id = findProcess(L"cs2.exe");
            if (id && id != handled) {
                handled = id;
                game = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE,
                                   FALSE, id);
                if (!game) {
                    std::cout << "CS2 найдена, но Windows не дала доступ (ошибка " << GetLastError() << ")\n";
                } else {
                    DWORD current = GetPriorityClass(game);
                    if (current != NORMAL_PRIORITY_CLASS) {
                        std::cout << "CS2 найдена, приоритет уже не обычный. Не трогаю.\n";
                    } else if (SetPriorityClass(game, ABOVE_NORMAL_PRIORITY_CLASS)
                               && GetPriorityClass(game) == ABOVE_NORMAL_PRIORITY_CLASS) {
                        previous = current;
                        std::cout << "CS2 найдена: приоритет выше среднего\n";
                    } else {
                        std::cout << "Не удалось изменить приоритет\n";
                    }
                }
            }
        } else if (WaitForSingleObject(game, 0) == WAIT_OBJECT_0) {
            CloseHandle(game);
            game = nullptr;
            previous = 0;
            std::cout << "CS2 закрыта. Жду следующий запуск.\n";
        }
        Sleep(1000);
    }
    _getch();
    restore();
    if (game) CloseHandle(game);
    game = nullptr;
    SetConsoleCtrlHandler(onClose, FALSE);
    std::cout << "Game Boost выключен\n";
}
