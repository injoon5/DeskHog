#pragma once

#include <Arduino.h>
#include <map>
#include <string>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <cstdlib>
#include <cstring>

class Preferences {
public:
    bool begin(const char* name, bool readOnly = false) {
        _ns = name ? name : "default";
        _ro = readOnly;
        ensureDir();
        load();
        return true;
    }

    void end() { save(); }

    bool putString(const char* key, const String& value) {
        if (_ro) return false;
        _kv[key] = value.str();
        save();
        return true;
    }

    String getString(const char* key, const String& defaultValue = String()) {
        auto it = _kv.find(key);
        if (it == _kv.end()) return defaultValue;
        return String(it->second);
    }

    bool putInt(const char* key, int32_t value) {
        if (_ro) return false;
        _kv[key] = std::to_string(value);
        save();
        return true;
    }

    int32_t getInt(const char* key, int32_t defaultValue = 0) {
        auto it = _kv.find(key);
        if (it == _kv.end()) return defaultValue;
        try { return std::stoi(it->second); } catch (...) { return defaultValue; }
    }

    bool putBool(const char* key, bool value) { return putInt(key, value ? 1 : 0); }
    bool getBool(const char* key, bool defaultValue = false) {
        return getInt(key, defaultValue ? 1 : 0) != 0;
    }

    bool putUInt(const char* key, uint32_t value) { return putInt(key, (int32_t)value); }
    uint32_t getUInt(const char* key, uint32_t defaultValue = 0) {
        return (uint32_t)getInt(key, (int32_t)defaultValue);
    }

    size_t putBytes(const char* key, const void* data, size_t len) {
        if (_ro) return 0;
        const char* bytes = static_cast<const char*>(data);
        _kv[key] = std::string(bytes, bytes + len);
        save();
        return len;
    }

    size_t getBytes(const char* key, void* buf, size_t maxLen) {
        auto it = _kv.find(key);
        if (it == _kv.end()) return 0;
        size_t n = std::min(maxLen, it->second.size());
        std::memcpy(buf, it->second.data(), n);
        return n;
    }

    size_t getBytesLength(const char* key) {
        auto it = _kv.find(key);
        return it == _kv.end() ? 0 : it->second.size();
    }

    bool clear() {
        if (_ro) return false;
        _kv.clear();
        save();
        return true;
    }

    bool remove(const char* key) {
        if (_ro) return false;
        _kv.erase(key);
        save();
        return true;
    }

    bool isKey(const char* key) { return _kv.count(key) > 0; }

private:
    std::string _ns;
    bool _ro = false;
    std::map<std::string, std::string> _kv;

    static std::string escape(const std::string& s) {
        std::string o;
        o.reserve(s.size());
        for (char c : s) {
            if (c == '\n') o += "\\n";
            else if (c == '\t') o += "\\t";
            else if (c == '\\') o += "\\\\";
            else o += c;
        }
        return o;
    }

    static std::string unescape(const std::string& s) {
        std::string o;
        o.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '\\' && i + 1 < s.size()) {
                char n = s[++i];
                if (n == 'n') o += '\n';
                else if (n == 't') o += '\t';
                else if (n == '\\') o += '\\';
                else o += n;
            } else {
                o += s[i];
            }
        }
        return o;
    }

    std::filesystem::path baseDir() const {
        const char* home = getenv("HOME");
        std::filesystem::path p = home ? home : ".";
        return p / ".deskhog-emu" / _ns;
    }

    void ensureDir() {
        std::error_code ec;
        std::filesystem::create_directories(baseDir(), ec);
    }

    std::filesystem::path storePath() const { return baseDir() / "store.tsv"; }

    void load() {
        _kv.clear();
        std::ifstream in(storePath());
        if (!in) return;
        std::string line;
        while (std::getline(in, line)) {
            auto tabPos = line.find('\t');
            if (tabPos == std::string::npos) continue;
            _kv[line.substr(0, tabPos)] = unescape(line.substr(tabPos + 1));
        }
    }

    void save() {
        if (_ro) return;
        ensureDir();
        std::ofstream out(storePath(), std::ios::trunc);
        for (auto& kv : _kv)
            out << kv.first << '\t' << escape(kv.second) << '\n';
    }
};
