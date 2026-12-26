#include "common.h"
#include <fstream>
#include <iostream>
#include <sstream>

int main() {
    SetConsoleOutputCP(CP_UTF8);
    std::ostringstream report;
    report << "WGO diagnostics 0.1 (только чтение, настройки не меняются)\n";
    reportCpu(report);
    reportMemoryAndBoard(report);
    reportGpu(report);
    reportDisplays(report);
    reportDisks(report);
    reportWindows(report);
    reportCs2(report);

    std::cout << report.str();
    std::ofstream file("wgo_report.txt", std::ios::binary);
    file << "\xEF\xBB\xBF" << report.str();
    file.close();
    std::cout << (file ? "\nОтчёт сохранён: wgo_report.txt\n" : "\nНе удалось сохранить отчёт\n");
    std::cout << "Нажмите Enter для выхода...";
    std::cin.get();
}
