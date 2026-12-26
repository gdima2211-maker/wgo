#include "journal.h"
#include <sstream>

bool readDword(const std::wstring& key, const std::wstring& name, std::optional<DWORD>& out) {
    DWORD v = 0, size = sizeof(v);
    LSTATUS s = RegGetValueW(HKEY_CURRENT_USER, key.c_str(), name.c_str(), RRF_RT_REG_DWORD, nullptr, &v, &size);
    out.reset();
    if (s == ERROR_FILE_NOT_FOUND) return true;
    if (s != ERROR_SUCCESS) return false;
    out = v;
    return true;
}

bool writeDword(const std::wstring& key, const std::wstring& name, std::optional<DWORD> value) {
    if (value)
        return RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name.c_str(), REG_DWORD,
                               &*value, sizeof(DWORD)) == ERROR_SUCCESS;
    LSTATUS s = RegDeleteKeyValueW(HKEY_CURRENT_USER, key.c_str(), name.c_str());
    return s == ERROR_SUCCESS || s == ERROR_FILE_NOT_FOUND;
}

// Строка журнала: key \t name \t было(0/1) \t старое \t новое. Ключи только латиницей.
bool Journal::load() {
    entries_.clear();
    HANDLE h = CreateFileW(file_.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND;
    }
    std::string data;
    char buf[4096];
    DWORD got = 0;
    BOOL ok;
    while ((ok = ReadFile(h, buf, sizeof(buf), &got, nullptr)) && got) data.append(buf, got);
    CloseHandle(h);
    if (!ok) return false;

    std::istringstream in(data);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        std::string key, name;
        int existed = 0;
        unsigned long before = 0, after = 0;
        if (!std::getline(row, key, '\t') || !std::getline(row, name, '\t') || !(row >> existed >> before >> after))
            return false;
        Entry e{std::wstring(key.begin(), key.end()), std::wstring(name.begin(), name.end()), std::nullopt, after};
        if (existed) e.before = before;
        entries_.push_back(e);
    }
    return true;
}

bool Journal::save() const {
    std::string data;
    for (const auto& e : entries_) {
        for (wchar_t c : e.key) data += static_cast<char>(c);
        data += '\t';
        for (wchar_t c : e.name) data += static_cast<char>(c);
        data += '\t' + std::to_string(e.before ? 1 : 0) + '\t' + std::to_string(e.before.value_or(0)) +
                '\t' + std::to_string(e.after) + '\n';
    }
    // сначала временный файл, потом замена: сбой не оставит половину журнала
    std::wstring tmp = file_ + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr)
              && written == data.size() && FlushFileBuffers(h);
    CloseHandle(h);
    return ok && MoveFileExW(tmp.c_str(), file_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

bool Journal::apply(const std::wstring& key, const std::wstring& name, DWORD value) {
    std::optional<DWORD> current;
    if (!readDword(key, name, current)) return false;
    if (current == value) return true;
    bool found = false;
    for (auto& e : entries_)
        if (e.key == key && e.name == name) { e.after = value; found = true; }  // исходное не трогаем
    if (!found) entries_.push_back({key, name, current, value});
    return save() && writeDword(key, name, value);
}

bool Journal::rollback(bool (*confirm)(const Entry&)) {
    bool allOk = true;
    for (size_t i = entries_.size(); i-- > 0;) {
        const Entry e = entries_[i];
        std::optional<DWORD> current;
        if (!readDword(e.key, e.name, current)) { allOk = false; continue; }
        bool restore = current != e.before;
        if (restore && current != e.after) restore = confirm(e);  // «нет» = оставить значение пользователя
        if (restore && !writeDword(e.key, e.name, e.before)) { allOk = false; continue; }
        entries_.erase(entries_.begin() + i);
        if (!save()) return false;
    }
    return allOk;
}
