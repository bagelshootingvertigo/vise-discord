#include "config.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <vise_game.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace vise_discord {

namespace {

std::string read_file_utf8(const std::wstring& path)
{
    std::string data;
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || f == nullptr)
        return data;
    char buf[4096];
    std::size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0 && data.size() < (1u << 20))
        data.append(buf, n);
    std::fclose(f);
    if (data.size() >= 3 && static_cast<unsigned char>(data[0]) == 0xEF &&
        static_cast<unsigned char>(data[1]) == 0xBB && static_cast<unsigned char>(data[2]) == 0xBF)
        data.erase(0, 3);
    return data;
}

std::string trim(std::string_view s)
{
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a])))
        ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1])))
        --b;
    std::string out(s.substr(a, b - a));
    if (out.size() >= 2 && out.front() == '"' && out.back() == '"')
        out = out.substr(1, out.size() - 2);
    return out;
}

std::string lower(std::string s)
{
    for (auto& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

struct IniLine {
    std::string section;
    std::string key;      // lower case
    std::string value;
    std::string raw_key;  // as written
};

std::vector<IniLine> parse_ini(const std::string& text)
{
    std::vector<IniLine> out;
    std::string section;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string::npos)
            end = text.size();
        std::string line = trim(std::string_view(text).substr(pos, end - pos));
        pos = end + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#')
            continue;
        if (line.front() == '[' && line.back() == ']') {
            section = lower(trim(std::string_view(line).substr(1, line.size() - 2)));
            continue;
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        const std::string raw = trim(std::string_view(line).substr(0, eq));
        out.push_back({section, lower(raw), trim(std::string_view(line).substr(eq + 1)), raw});
    }
    return out;
}

bool to_bool(const std::string& v, bool fallback)
{
    const std::string l = lower(v);
    if (l == "1" || l == "true" || l == "yes" || l == "on" || l == "ja")
        return true;
    if (l == "0" || l == "false" || l == "no" || l == "off" || l == "nein")
        return false;
    return fallback;
}

int to_int(const std::string& v, int fallback, int lo, int hi)
{
    char* end = nullptr;
    const long n = std::strtol(v.c_str(), &end, 0);  // accepts 0x79 as well as 121
    if (end == v.c_str())
        return fallback;
    return n < lo ? lo : n > hi ? hi : static_cast<int>(n);
}

bool parse_hex_u32(const std::string& s, std::uint32_t& out)
{
    if (s.size() < 3 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X'))
        return false;
    char* end = nullptr;
    const unsigned long long v = std::strtoull(s.c_str() + 2, &end, 16);
    if (end == s.c_str() + 2 || *end != '\0' || v > 0xFFFFFFFFull)
        return false;
    out = static_cast<std::uint32_t>(v);
    return true;
}

// "de-DE", "en-US" ... from the Windows display language.
std::string windows_language()
{
    wchar_t name[LOCALE_NAME_MAX_LENGTH] = {};
    if (GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH) <= 0)
        return "en";
    std::string out;
    for (const wchar_t* p = name; *p != 0 && *p < 0x80; ++p)
        out.push_back(static_cast<char>(*p));
    return out;
}

void fill(std::string& s, const char* builtin)
{
    if (s.empty())
        s = builtin;
}

} // namespace

void resolve_language(Config& c)
{
    const std::string code = lower(trim(c.language));
    c.lang = &texts_for(code.empty() || code == "auto" ? windows_language() : code);
    const Texts& t = *c.lang;
    fill(c.text_free_roam, t.free_roam);
    fill(c.text_mission_prefix, t.mission_prefix);
    fill(c.text_loading, t.loading);
    fill(c.text_on_foot, t.on_foot);
    fill(c.text_driving, t.driving);
    fill(c.text_vehicle_unknown, t.vehicle_unknown);
    fill(c.text_wanted, t.wanted);
    fill(c.text_story_mission, t.story_mission);
}

Config load_config(const std::wstring& path)
{
    Config c;
    for (const auto& l : parse_ini(read_file_utf8(path))) {
        const std::string& k = l.key;
        const std::string& v = l.value;
        if (k == "enabled") c.enabled = to_bool(v, c.enabled);
        else if (k == "app_id") c.app_id = v;
        else if (k == "update_seconds") c.update_seconds = to_int(v, c.update_seconds, 5, 300);
        else if (k == "show_character") c.show_character = to_bool(v, c.show_character);
        else if (k == "show_region") c.show_region = to_bool(v, c.show_region);
        else if (k == "show_vehicle") c.show_vehicle = to_bool(v, c.show_vehicle);
        else if (k == "show_wanted") c.show_wanted = to_bool(v, c.show_wanted);
        else if (k == "timer_per_mission") c.timer_per_mission = to_bool(v, c.timer_per_mission);
        else if (k == "large_image") c.large_image = v;
        else if (k == "large_text") c.large_text = v;
        else if (k == "small_image_jason") c.small_image_jason = v;
        else if (k == "small_image_lucia") c.small_image_lucia = v;
        else if (k == "language") c.language = v;
        else if (k == "text_free_roam") c.text_free_roam = v;
        else if (k == "text_mission_prefix") c.text_mission_prefix = v;
        else if (k == "text_loading") c.text_loading = v;
        else if (k == "text_on_foot") c.text_on_foot = v;
        else if (k == "text_driving") c.text_driving = v;
        else if (k == "text_vehicle_unknown") c.text_vehicle_unknown = v;
        else if (k == "text_wanted") c.text_wanted = v;
        else if (k == "story_detection") c.story_detection = to_bool(v, c.story_detection);
        else if (k == "auto_learn") c.auto_learn = to_bool(v, c.auto_learn);
        else if (k == "story_min_seconds") c.story_min_seconds = to_int(v, c.story_min_seconds, 0, 600);
        else if (k == "text_story_mission") c.text_story_mission = v;
        else if (k == "story_settle_seconds") c.story_settle_seconds = to_int(v, c.story_settle_seconds, 0, 600);
        else if (k == "show_places") c.show_places = to_bool(v, c.show_places);
        else if (k == "log_scripts") c.log_scripts = to_bool(v, c.log_scripts);
        else if (k == "mark_key") c.mark_key = to_int(v, c.mark_key, 0, 0xFF);
    }
    resolve_language(c);
    // The mission prefix usually ends in a space; INI trimming would eat it.
    if (!c.text_mission_prefix.empty() && c.text_mission_prefix.back() != ' ')
        c.text_mission_prefix.push_back(' ');
    return c;
}

std::vector<MissionEntry> load_missions(const std::wstring& path)
{
    std::vector<MissionEntry> out;
    for (const auto& l : parse_ini(read_file_utf8(path))) {
        if (l.section != "missions" || l.value.empty())
            continue;
        std::uint32_t hash = 0;
        if (!parse_hex_u32(l.key, hash))
            hash = vise::game::joaat32(l.key);
        if (hash != 0u)
            out.push_back({hash, l.value});
    }
    return out;
}

std::vector<Place> load_places(const std::wstring& path)
{
    std::vector<Place> out;
    for (const auto& l : parse_ini(read_file_utf8(path))) {
        if (l.section != "places" || l.raw_key.empty())
            continue;
        // value: x, y, radius, text [, interior]
        std::vector<std::string> f;
        std::size_t start = 0;
        while (start <= l.value.size()) {
            std::size_t comma = l.value.find(',', start);
            if (comma == std::string::npos)
                comma = l.value.size();
            f.push_back(trim(std::string_view(l.value).substr(start, comma - start)));
            start = comma + 1;
        }
        if (f.size() < 4)
            continue;
        Place p;
        char* end = nullptr;
        p.x = std::strtof(f[0].c_str(), &end);
        if (end == f[0].c_str()) continue;
        p.y = std::strtof(f[1].c_str(), &end);
        if (end == f[1].c_str()) continue;
        p.radius = std::strtof(f[2].c_str(), &end);
        if (end == f[2].c_str() || !(p.radius > 0.0f)) continue;
        p.name = l.raw_key;
        p.text = f[3];
        for (std::size_t i = 4; i < f.size(); ++i)
            if (lower(f[i]) == "interior")
                p.need_interior = true;
        out.push_back(std::move(p));
    }
    return out;
}

int retire_unnamed(std::string& text, const std::vector<std::uint32_t>& hashes)
{
    int changed = 0;
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string::npos)
            end = text.size();
        const std::string line = trim(std::string_view(text).substr(pos, end - pos));
        const std::size_t eq = line.find('=');
        if (eq != std::string::npos && trim(std::string_view(line).substr(eq + 1)) == "?") {
            const std::string key = trim(std::string_view(line).substr(0, eq));
            char* stop = nullptr;
            const unsigned long h = std::strtoul(key.c_str(), &stop, 16);
            const bool hex = key.size() > 2 && key[0] == '0' && (key[1] == 'x' || key[1] == 'X') && *stop == 0;
            if (hex && std::find(hashes.begin(), hashes.end(), static_cast<std::uint32_t>(h)) != hashes.end()) {
                const std::size_t q = text.rfind('?', end);  // the '?' of this line
                if (q != std::string::npos && q >= pos) {
                    text[q] = '-';
                    ++changed;
                }
            }
        }
        pos = end + 1;
    }
    return changed;
}

std::vector<std::uint32_t> load_hash_list(const std::wstring& path)
{
    std::vector<std::uint32_t> out;
    const std::string text = read_file_utf8(path);
    std::size_t pos = 0;
    while (pos <= text.size()) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string::npos)
            end = text.size();
        std::string line = trim(std::string_view(text).substr(pos, end - pos));
        pos = end + 1;
        const std::size_t cut = line.find_first_of(";#");
        if (cut != std::string::npos)
            line = trim(std::string_view(line).substr(0, cut));
        std::uint32_t hash = 0;
        if (parse_hex_u32(line, hash) && hash != 0u)
            out.push_back(hash);
    }
    return out;
}

} // namespace vise_discord
