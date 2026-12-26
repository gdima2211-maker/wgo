#pragma once
#include <optional>
#include <string>
#include <vector>

struct Run { std::string label; double avg = 0, p1 = 0; };

// Берёт числа из строки вида "[VProf] FPS: Avg=197.5, P1=92.0"
std::optional<Run> parseVprof(const std::string& line);
bool addRun(const std::wstring& file, const Run& run);
std::vector<Run> loadRuns(const std::wstring& file);
// +1 лучше, -1 хуже, 0 в пределах разброса; пусто = меньше 3 прогонов
std::optional<int> verdict(const std::vector<double>& base, const std::vector<double>& test);
void compare(const std::vector<Run>& runs);
