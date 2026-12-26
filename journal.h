#pragma once
#include <windows.h>
#include <optional>
#include <string>
#include <vector>

// Журнал изменений DWORD в HKCU: исходное значение пишется на диск ДО изменения.
struct Entry {
    std::wstring key, name;
    std::optional<DWORD> before;  // пусто = параметра не было
    DWORD after = 0;
};

class Journal {
public:
    explicit Journal(std::wstring file) : file_(std::move(file)) {}
    bool load();  // false: файл есть, но прочитать его нельзя
    bool apply(const std::wstring& key, const std::wstring& name, DWORD value);
    // confirm вызывается, если значение после нас изменил кто-то другой
    bool rollback(bool (*confirm)(const Entry&));
    size_t size() const { return entries_.size(); }
private:
    bool save() const;
    std::wstring file_;
    std::vector<Entry> entries_;
};

// false = ошибка чтения; пустой out = параметра нет
bool readDword(const std::wstring& key, const std::wstring& name, std::optional<DWORD>& out);
bool writeDword(const std::wstring& key, const std::wstring& name, std::optional<DWORD> value);
