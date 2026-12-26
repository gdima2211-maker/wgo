#include "bench.h"
#include "boost.h"
#include "journal.h"
#include <iostream>

static const wchar_t* GAMEBAR = L"Software\\Microsoft\\GameBar";

static bool askUser(const Entry& e) {
    std::wcout << e.name;
    std::cout << ": значение изменили после нас. Всё равно вернуть исходное? (y/n): ";
    std::string a;
    std::getline(std::cin, a);
    return a == "y" || a == "Y";
}
static bool yes(const Entry&) { return true; }

static int selfTest() {
    const std::wstring key = L"Software\\WGOSelfTest", file = L"selftest_journal.txt";
    RegDeleteTreeW(HKEY_CURRENT_USER, key.c_str());
    DeleteFileW(file.c_str());
    int failed = 0;
    auto check = [&](bool ok, const char* what) {
        std::cout << (ok ? "OK   " : "FAIL ") << what << "\n";
        if (!ok) ++failed;
    };
    check(writeDword(key, L"old", 5), "подготовка");
    {
        Journal j(file);
        check(j.load() && j.apply(key, L"old", 1) && j.apply(key, L"old", 2) && j.apply(key, L"new", 7), "изменение");
    }
    Journal j(file);  // как после перезапуска программы
    check(j.load() && j.size() == 2, "журнал читается с диска");
    check(j.rollback(yes) && j.size() == 0, "откат");
    std::optional<DWORD> a, b;
    check(readDword(key, L"old", a) && a == 5u, "старое значение вернулось");
    check(readDword(key, L"new", b) && !b, "нового параметра снова нет");
    RegDeleteTreeW(HKEY_CURRENT_USER, key.c_str());
    DeleteFileW(file.c_str());
    auto r = parseVprof("[VProf] FPS: Avg=197.5, P1=92.0");
    check(r && r->avg == 197.5 && r->p1 == 92.0 && !parseVprof("abc"), "разбор строки FPS");
    check(verdict({92, 96, 97}, {101, 103, 105}) == 1 && verdict({92, 96, 97}, {95, 99, 101}) == 0
          && !verdict({92, 96, 97}, {110}), "сравнение серий");
    return failed;
}

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    if (argc > 1 && std::string(argv[1]) == "--selftest") return selfTest();

    wchar_t appData[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", appData, MAX_PATH);
    if (!n || n >= MAX_PATH) { std::cout << "Не найдена папка LOCALAPPDATA\n"; return 1; }
    std::wstring dir = std::wstring(appData) + L"\\WGO";
    CreateDirectoryW(dir.c_str(), nullptr);
    Journal journal(dir + L"\\journal.txt");
    if (!journal.load()) {
        std::cout << "Журнал повреждён или недоступен. Ничего не меняю.\n";
        std::cin.get();
        return 1;
    }
    for (;;) {
        std::cout << "\nИзменений в журнале: " << journal.size()
                  << "\n1 - включить Game Mode\n2 - откатить всё\n3 - записать результат бенчмарка"
                     "\n4 - сравнить результаты\n5 - Game Boost для CS2\n0 - выход\n> ";
        std::string c;
        if (!std::getline(std::cin, c) || c == "0") break;
        if (c == "1") {
            std::optional<DWORD> v;
            if (readDword(GAMEBAR, L"AutoGameModeEnabled", v) && v == 1u) std::cout << "Уже включён\n";
            else std::cout << (journal.apply(GAMEBAR, L"AutoGameModeEnabled", 1) ? "Готово\n" : "Ошибка\n");
        } else if (c == "3") {
            std::cout << "Вставьте строку FPS из консоли CS2: ";
            std::string line, label;
            std::getline(std::cin, line);
            auto run = parseVprof(line);
            if (!run) { std::cout << "Не нашёл Avg= и P1=\n"; continue; }
            std::cout << "Метка латиницей (например browser или closed): ";
            std::getline(std::cin, label);
            if (label.empty() || label.find('\t') != std::string::npos) { std::cout << "Пустая метка\n"; continue; }
            run->label = label;
            std::cout << (addRun(dir + L"\\results.txt", *run) ? "Записано\n" : "Ошибка записи\n");
        } else if (c == "4") {
            compare(loadRuns(dir + L"\\results.txt"));
        } else if (c == "5") {
            runGameBoost();
        } else if (c == "2") {
            std::cout << (journal.rollback(askUser) ? "Откат выполнен\n" : "Откат выполнен не полностью\n");
        }
    }
}
