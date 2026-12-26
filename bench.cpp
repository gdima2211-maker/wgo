#include "bench.h"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numeric>
#include <sstream>

static double number(const std::string& s, const char* key) {
    auto pos = s.find(key);
    return pos == std::string::npos ? 0 : std::atof(s.c_str() + pos + std::string(key).size());
}

std::optional<Run> parseVprof(const std::string& line) {
    Run r{"", number(line, "Avg="), number(line, "P1=")};
    if (r.avg <= 0 || r.p1 <= 0) return std::nullopt;
    return r;
}

bool addRun(const std::wstring& file, const Run& run) {
    std::ofstream out(std::filesystem::path(file), std::ios::app);
    out << run.label << '\t' << run.avg << '\t' << run.p1 << '\n';
    out.flush();
    return static_cast<bool>(out);
}

std::vector<Run> loadRuns(const std::wstring& file) {
    std::ifstream in{std::filesystem::path(file)};
    std::vector<Run> runs;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        Run r;
        if (std::getline(row, r.label, '\t') && (row >> r.avg >> r.p1)) runs.push_back(r);
    }
    return runs;
}

// Разница засчитывается, только если диапазоны двух серий не пересекаются
std::optional<int> verdict(const std::vector<double>& base, const std::vector<double>& test) {
    if (base.size() < 3 || test.size() < 3) return std::nullopt;
    auto [bMin, bMax] = std::minmax_element(base.begin(), base.end());
    auto [tMin, tMax] = std::minmax_element(test.begin(), test.end());
    if (*tMin > *bMax) return 1;
    if (*tMax < *bMin) return -1;
    return 0;
}

static double mean(const std::vector<double>& v) {
    return std::accumulate(v.begin(), v.end(), 0.0) / v.size();
}

void compare(const std::vector<Run>& runs) {
    if (runs.empty()) { std::cout << "Результатов пока нет\n"; return; }
    std::vector<std::string> labels;
    for (const auto& r : runs)
        if (std::find(labels.begin(), labels.end(), r.label) == labels.end()) labels.push_back(r.label);

    std::vector<double> baseAvg, baseP1;
    for (const auto& label : labels) {
        std::vector<double> avg, p1;
        for (const auto& r : runs)
            if (r.label == label) { avg.push_back(r.avg); p1.push_back(r.p1); }
        std::cout << "\n" << label << ": прогонов " << avg.size() << ", Avg " << mean(avg) << ", P1 " << mean(p1) << "\n";
        if (label == labels.front()) {
            baseAvg = avg;
            baseP1 = p1;
            std::cout << "  (точка отсчёта)\n";
            continue;
        }
        auto text = [](std::optional<int> v) {
            if (!v) return "мало данных (нужно по 3 прогона)";
            return *v > 0 ? "лучше" : *v < 0 ? "хуже" : "в пределах разброса";
        };
        std::cout << "  Avg: " << text(verdict(baseAvg, avg)) << "\n  P1:  " << text(verdict(baseP1, p1)) << "\n";
    }
}
