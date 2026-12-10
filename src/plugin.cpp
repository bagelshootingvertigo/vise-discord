// vise-discord.asi: Discord Rich Presence for the title, as a VISE plugin (no launcher needed).
//
// Game thread (VISE tick, once a second): reads character, region, vehicle, wanted level and the
// running script threads, picks the mission from vise-discord-missions.ini, and builds the activity.
// Worker thread: talks to Discord over its local pipe, so the game never waits on Discord.
//
// Files next to the .asi (in plugins/):
//   vise-discord.ini            settings (app_id is required)
//   vise-discord-missions.ini   script hash -> mission name
//   vise-discord-scripts.log    script start/stop lines while log_scripts=1 (to fill the mission list)

#include "config.hpp"
#include "discord_ipc.hpp"
#include "region.hpp"
#include "vehicle_names.hpp"

#include <vise.hpp>
#include <vise_game.hpp>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <deque>
#include <mutex>
#include <string>
#include <climits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

using namespace vise_discord;

constexpr const char* kPluginName = "vise-discord";
constexpr const char* kPluginVersion = "0.4.0";
constexpr double kScanInterval = 1.0;     // seconds between two game reads
constexpr int kMaxThreads = 1024;          // guard for the script thread iterator

struct Shared {
    std::mutex mu;
    std::string activity;                  // JSON object, empty = nothing to show yet
    std::deque<std::string> logs;          // lines from the worker, written to the VISE log by the tick
};

struct State {
    vise::Host host{nullptr};
    vise_handle_t tick{};
    std::wstring dir;                      // folder of this .asi, with trailing backslash
    Config cfg;
    std::vector<MissionEntry> missions;

    double since_scan = kScanInterval;     // scan on the first tick
    long long session_start = 0;           // unix seconds of the first in-game tick
    long long mission_start = 0;
    std::uint32_t mission_hash = 0;
    bool mark_was_down = false;

    bool scripts_baseline_done = false;
    std::unordered_set<std::uint32_t> running;   // script hashes seen in the last scan

    // story detection
    std::unordered_set<std::uint32_t> story;            // vise-discord-story.txt
    std::unordered_set<std::uint32_t> story_baseline;   // story scripts already running once in the world
    bool story_baseline_done = false;
    long long out_of_world_since = 0;                   // unix seconds, 0 = in the world
    std::unordered_map<std::uint32_t, long long> first_seen;  // script -> when it started running
    int learned = 0;

    // places
    std::vector<Place> places;               // vise-discord-places.ini
    std::string current_place;               // for the log: name of the place last shown
    bool place_was_down = false;

    HANDLE worker = nullptr;
    HANDLE stop = nullptr;
};

State g{};
Shared g_shared{};

// ---------------------------------------------------------------- helpers

void log_info(const std::string& msg)
{
    if (g.host)
        g.host.log(VISE_LOG_INFO, std::string(kPluginName) + ": " + msg);
}

void log_warn(const std::string& msg)
{
    if (g.host)
        g.host.log(VISE_LOG_WARN, std::string(kPluginName) + ": " + msg);
}

void queue_log(std::string msg)
{
    std::lock_guard<std::mutex> lock(g_shared.mu);
    if (g_shared.logs.size() < 64)
        g_shared.logs.push_back(std::move(msg));
}

std::wstring module_dir()
{
    HMODULE self = nullptr;
    if (!::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(&module_dir), &self))
        return L"";
    wchar_t path[MAX_PATH * 2];
    const DWORD n = ::GetModuleFileNameW(self, path, static_cast<DWORD>(std::size(path)));
    if (n == 0 || n >= std::size(path))
        return L"";
    std::wstring p(path, n);
    const auto slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"" : p.substr(0, slash + 1);
}

std::string format_hash(std::uint32_t h)
{
    char buf[16];
    std::snprintf(buf, sizeof(buf), "0x%08X", h);
    return buf;
}

const char* vehicle_name(std::uint64_t model)
{
    for (const auto& v : kVehicleNames)
        if (v.model == model)
            return v.name;
    return nullptr;
}

const MissionEntry* entry_for(std::uint32_t h)
{
    for (const auto& m : g.missions)
        if (m.script_hash == h)
            return &m;
    return nullptr;
}

struct Active {
    std::uint32_t hash = 0;  // 0 = free roam
    std::string name;        // empty when unnamed
};

std::string stamp_now(const char* fmt)
{
    std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_s(&tm, &now);
    char buf[40];
    std::strftime(buf, sizeof(buf), fmt, &tm);
    return buf;
}

std::string where_text(const vise::game::NativeInvoker& inv);  // below

// Appends "0x........ = ?" to vise-discord-missions.ini, under [missions].
void learn_mission(std::uint32_t h, const vise::game::NativeInvoker& inv)
{
    const std::wstring path = g.dir + L"vise-discord-missions.ini";
    std::string existing;
    if (FILE* r = nullptr; _wfopen_s(&r, path.c_str(), L"rb") == 0 && r != nullptr) {
        char buf[4096];
        std::size_t n = 0;
        while ((n = std::fread(buf, 1, sizeof(buf), r)) > 0)
            existing.append(buf, n);
        std::fclose(r);
    }
    // the new line must land in [missions]: add the header when the last section is another one
    std::string last_section;
    for (std::size_t pos = existing.find('['); pos != std::string::npos; pos = existing.find('[', pos + 1)) {
        if (pos != 0 && existing[pos - 1] != '\n')
            continue;
        const std::size_t close = existing.find(']', pos);
        if (close != std::string::npos)
            last_section = existing.substr(pos, close - pos + 1);
    }
    std::string add;
    if (!existing.empty() && existing.back() != '\n')
        add += "\r\n";
    if (last_section != "[missions]")
        add += "\r\n[missions]\r\n";
    ++g.learned;
    add += "\r\n; " + std::string(g.cfg.lang->learned) + " " + stamp_now("%Y-%m-%d %H:%M") + where_text(inv) + "\r\n" + format_hash(h) + " = ?\r\n";

    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"ab") != 0 || f == nullptr) {
        log_warn("could not write vise-discord-missions.ini");
        return;
    }
    std::fwrite(add.data(), 1, add.size(), f);
    std::fclose(f);
    g.missions.push_back({h, "?"});
    log_info("learned mission script " + format_hash(h) + " (name it in vise-discord-missions.ini)");
}

// Picks what to show: a named mission first (file order), else the oldest story script that
// started after the game had loaded and has run for story_min_seconds.
Active choose_mission(const std::unordered_set<std::uint32_t>& running, long long now,
                      const vise::game::NativeInvoker& inv)
{
    for (const auto& m : g.missions)
        if (!m.ignored() && !m.unnamed() && running.count(m.script_hash) != 0)
            return {m.script_hash, m.name};

    if (!g.story_baseline_done)
        return {};
    std::uint32_t best = 0;
    long long best_t = LLONG_MAX;
    for (const auto h : running) {
        const MissionEntry* e = entry_for(h);
        if (e != nullptr && e->ignored())
            continue;
        const bool candidate = (e != nullptr && e->unnamed()) || (g.cfg.story_detection && g.story.count(h) != 0);
        if (!candidate || g.story_baseline.count(h) != 0)
            continue;
        const auto it = g.first_seen.find(h);
        if (it == g.first_seen.end() || now - it->second < g.cfg.story_min_seconds)
            continue;
        if (it->second < best_t || (it->second == best_t && h < best)) {
            best = h;
            best_t = it->second;
        }
    }
    if (best == 0)
        return {};
    if (entry_for(best) == nullptr && g.cfg.auto_learn)
        learn_mission(best, inv);
    return {best, ""};
}

// ---------------------------------------------------------------- script log

void append_script_log(const std::string& line)
{
    FILE* f = nullptr;
    if (_wfopen_s(&f, (g.dir + L"vise-discord-scripts.log").c_str(), L"ab") != 0 || f == nullptr)
        return;
    std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_s(&tm, &now);
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tm);
    std::fprintf(f, "[%s] %s\r\n", stamp, line.c_str());
    std::fclose(f);
}

std::string where_text(const vise::game::NativeInvoker& inv)
{
    const auto ped = vise::game::Player::local(inv).ped();
    if (!ped.valid())
        return "";
    const vise::Vec3 p = ped.coords();
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
        return "";
    char buf[128];
    std::snprintf(buf, sizeof(buf), "  @ %s (%.0f, %.0f, %.0f)", classify_region(p.x, p.y),
                  static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z));
    return buf;
}

std::string mission_label(std::uint32_t h)
{
    std::string s = g.story.count(h) != 0 ? "  [story]" : "";
    if (const MissionEntry* m = entry_for(h))
        s += "  = " + m->name;
    return s;
}

// ---------------------------------------------------------------- game reads

std::unordered_set<std::uint32_t> scan_scripts(const vise::game::NativeInvoker& inv)
{
    std::unordered_set<std::uint32_t> out;
    const vise::game::Script script(inv);
    if (!script.reset_thread_iterator())
        return out;
    for (int i = 0; i < kMaxThreads; ++i) {
        const int32_t id = script.next_thread_id();
        if (id <= 0)
            break;
        const std::uint32_t h = script.script_name_hash_for_thread(id);
        if (h != 0u)
            out.insert(h);
    }
    return out;
}

void log_script_changes(const vise::game::NativeInvoker& inv, const std::unordered_set<std::uint32_t>& now)
{
    if (!g.scripts_baseline_done) {
        g.scripts_baseline_done = true;
        std::vector<std::uint32_t> sorted(now.begin(), now.end());
        std::sort(sorted.begin(), sorted.end());
        append_script_log("==== session start: " + std::to_string(sorted.size()) + " scripts running" + where_text(inv));
        for (const auto h : sorted)
            append_script_log("  base " + format_hash(h) + mission_label(h));
        return;
    }
    const std::string where = where_text(inv);
    for (const auto h : now)
        if (g.running.count(h) == 0)
            append_script_log("+ start " + format_hash(h) + mission_label(h) + where);
    for (const auto h : g.running)
        if (now.count(h) == 0)
            append_script_log("- stop  " + format_hash(h) + mission_label(h) + where);
}

// The first place (file order) the player is in, or nullptr.
const Place* find_place(const vise::game::NativeInvoker& inv, const vise::game::Ped& ped, const vise::Vec3& p)
{
    if (!g.cfg.show_places || g.places.empty() || !std::isfinite(p.x) || !std::isfinite(p.y))
        return nullptr;
    int interior = -1;  // read once, only when a place needs it
    for (const auto& pl : g.places) {
        const float dx = p.x - pl.x, dy = p.y - pl.y;
        if (dx * dx + dy * dy > pl.radius * pl.radius)
            continue;
        if (pl.need_interior) {
            if (interior < 0)
                interior = vise::game::Interior(inv).from_entity(ped.handle());
            if (interior <= 0)
                continue;
        }
        return &pl;
    }
    return nullptr;
}

// F11: append the current position to vise-discord-places.ini as a ready line, commented out.
void record_place(const vise::game::NativeInvoker& inv)
{
    const auto ped = vise::game::Player::local(inv).ped();
    if (!ped.valid() || !ped.exists())
        return;
    const vise::Vec3 p = ped.coords();
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
        return;
    const int32_t interior = vise::game::Interior(inv).from_entity(ped.handle());
    char line[256];
    std::snprintf(line, sizeof(line),
                  "\r\n; F11 %s, %s, %s\r\n;%s = %.0f, %.0f, 30, %s%s\r\n",
                  stamp_now("%Y-%m-%d %H:%M").c_str(), classify_region(p.x, p.y),
                  interior > 0 ? g.cfg.lang->inside : g.cfg.lang->outside, g.cfg.lang->new_place, static_cast<double>(p.x), static_cast<double>(p.y),
                  g.cfg.lang->place_text, interior > 0 ? ", interior" : "");
    FILE* f = nullptr;
    if (_wfopen_s(&f, (g.dir + L"vise-discord-places.ini").c_str(), L"ab") != 0 || f == nullptr) {
        log_warn("could not write vise-discord-places.ini");
        return;
    }
    std::fputs(line, f);
    std::fclose(f);
    char msg[160];
    std::snprintf(msg, sizeof(msg), "position written to vise-discord-places.ini: %.0f, %.0f (%s)",
                  static_cast<double>(p.x), static_cast<double>(p.y), interior > 0 ? "inside" : "outside");
    log_info(msg);
}

bool player_in_world(const vise::game::NativeInvoker& inv)
{
    const auto ped = vise::game::Player::local(inv).ped();
    return ped.valid() && ped.exists();
}

std::string build_activity(const vise::game::NativeInvoker& inv, const Active& mission, bool in_world)
{
    const Config& c = g.cfg;
    const auto player = vise::game::Player::local(inv);
    const auto ped = player.ped();

    const vise::Vec3 pos = in_world ? ped.coords() : vise::Vec3{};
    const Place* place = in_world ? find_place(inv, ped, pos) : nullptr;
    const std::string place_name = place != nullptr ? place->name : "";
    if (place_name != g.current_place) {
        log_info(place != nullptr ? "place: " + place_name : "place: none (left " + g.current_place + ")");
        g.current_place = place_name;
    }

    std::string details;
    if (!in_world)
        details = c.text_loading;
    else if (mission.hash == 0 && place != nullptr)
        details = std::string(place_text(*c.lang, place->text));
    else if (mission.hash == 0)
        details = c.text_free_roam;
    else if (mission.name.empty())
        details = c.text_story_mission;
    else
        details = c.text_mission_prefix + mission.name;

    std::vector<std::string> parts;
    std::string small_image, small_text;
    if (in_world) {
        if (c.show_character) {
            const vise::game::Protagonist prot(inv);
            if (prot.is_jason()) {
                parts.emplace_back("Jason");
                small_image = c.small_image_jason;
                small_text = "Jason";
            } else if (prot.is_lucia()) {
                parts.emplace_back("Lucia");
                small_image = c.small_image_lucia;
                small_text = "Lucia";
            }
        }
        if (place != nullptr) {
            // "Delights Cabaret, Port Gellhorn" says more than the region alone
            parts.push_back(c.show_region ? place->name + ", " + classify_region(pos.x, pos.y) : place->name);
        } else if (c.show_region && std::isfinite(pos.x) && std::isfinite(pos.y)) {
            parts.emplace_back(classify_region(pos.x, pos.y));
        }
        if (c.show_vehicle) {
            const auto veh = player.current_vehicle();
            if (veh.valid() && veh.exists()) {
                const char* name = vehicle_name(veh.model_hash());
                parts.push_back(c.text_driving + " " + (name != nullptr ? name : c.text_vehicle_unknown));
            } else if (!c.text_on_foot.empty()) {
                parts.push_back(c.text_on_foot);
            }
        }
        if (c.show_wanted) {
            const int32_t stars = player.wanted_level();
            if (stars > 0 && stars <= 6) {
                std::string s = c.text_wanted + " ";
                for (int i = 0; i < stars; ++i)
                    s += "\xE2\x98\x85";  // U+2605 black star
                parts.push_back(std::move(s));
            }
        }
    }
    std::string state;
    for (const auto& p : parts) {
        if (!state.empty())
            state += " \xC2\xB7 ";  // U+00B7 middle dot
        state += p;
    }

    // Discord wants 2..128 bytes for details and state.
    auto fit = [](std::string s) {
        s = utf8_cut(s, 128);
        while (s.size() < 2)
            s.push_back(' ');
        return s;
    };

    const long long start = (c.timer_per_mission && g.mission_start != 0) ? g.mission_start : g.session_start;

    std::string j = "{\"details\":" + json_string(fit(details));
    if (!state.empty())
        j += ",\"state\":" + json_string(fit(state));
    if (start > 0)
        j += ",\"timestamps\":{\"start\":" + std::to_string(start) + "}";
    std::string assets;
    if (!c.large_image.empty()) {
        assets += "\"large_image\":" + json_string(c.large_image);
        if (!c.large_text.empty())
            assets += ",\"large_text\":" + json_string(fit(c.large_text));
    }
    if (!small_image.empty()) {
        if (!assets.empty())
            assets += ",";
        assets += "\"small_image\":" + json_string(small_image) + ",\"small_text\":" + json_string(small_text);
    }
    if (!assets.empty())
        j += ",\"assets\":{" + assets + "}";
    j += "}";
    return j;
}

// ---------------------------------------------------------------- worker (Discord side)

DWORD WINAPI worker_main(void* /*arg*/)
{
    const std::string app_id = g.cfg.app_id;
    const ULONGLONG min_gap = static_cast<ULONGLONG>(g.cfg.update_seconds) * 1000ull;
    const DWORD pid = ::GetCurrentProcessId();

    DiscordIpc ipc;
    std::string sent;
    bool have_sent = false;
    bool said_offline = false;
    ULONGLONG next_connect = 0, next_send = 0;

    while (::WaitForSingleObject(g.stop, 500) == WAIT_TIMEOUT) {
        const ULONGLONG now = ::GetTickCount64();
        std::string want;
        {
            std::lock_guard<std::mutex> lock(g_shared.mu);
            want = g_shared.activity;
        }
        if (want.empty())
            continue;

        if (!ipc.connected()) {
            if (now < next_connect)
                continue;
            if (!ipc.connect(app_id)) {
                if (!said_offline) {
                    queue_log("waiting for Discord (" + ipc.last_error() + "), retrying every 15 s");
                    said_offline = true;
                }
                next_connect = now + 15000;
                continue;
            }
            queue_log("connected to Discord");
            said_offline = false;
            have_sent = false;
            next_send = 0;
        }

        if ((have_sent && want == sent) || now < next_send)
            continue;
        if (ipc.set_activity(want, pid)) {
            sent = want;
            have_sent = true;
            next_send = now + min_gap;
            if (!ipc.last_error().empty())
                queue_log(ipc.last_error());
        } else {
            queue_log("lost Discord (" + ipc.last_error() + ")");
            next_connect = now + 5000;
        }
    }

    if (ipc.connected())
        ipc.set_activity("", pid);  // clear at once instead of waiting for Discord to notice
    ipc.close();
    return 0;
}

DWORD WINAPI worker_entry(void* arg)
{
    // The thread holds its own reference on this module, so the code it runs stays mapped
    // even if the host unloads the plugin before the thread has finished.
    HMODULE self = nullptr;
    ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&worker_entry), &self);
    worker_main(arg);
    if (self != nullptr)
        ::FreeLibraryAndExitThread(self, 0);
    return 0;
}

// ---------------------------------------------------------------- tick (game side)

void VISE_CALL on_tick(void* /*user*/, double dt)
{
    // flush worker messages to the VISE log on the game thread
    {
        std::deque<std::string> lines;
        {
            std::lock_guard<std::mutex> lock(g_shared.mu);
            lines.swap(g_shared.logs);
        }
        for (const auto& l : lines)
            log_info(l);
    }

    if (!std::isfinite(dt) || dt < 0.0)
        return;
    const vise::game::NativeInvoker inv(g.host);
    if (!inv.ready())
        return;

    // marker hotkey for the script log
    if (g.cfg.log_scripts && g.cfg.mark_key > 0) {
        const bool down = (::GetAsyncKeyState(g.cfg.mark_key) & 0x8000) != 0;
        if (down && !g.mark_was_down) {
            append_script_log("######## MARK" + where_text(inv));
            log_info("marker written to vise-discord-scripts.log");
        }
        g.mark_was_down = down;
    }

    // position hotkey for the places list
    if (g.cfg.place_key > 0) {
        const bool down = (::GetAsyncKeyState(g.cfg.place_key) & 0x8000) != 0;
        if (down && !g.place_was_down)
            record_place(inv);
        g.place_was_down = down;
    }

    g.since_scan += dt;
    if (g.since_scan < kScanInterval)
        return;
    g.since_scan = 0.0;

    const long long now = static_cast<long long>(std::time(nullptr));
    if (g.session_start == 0)
        g.session_start = now;

    auto running = scan_scripts(inv);
    if (g.cfg.log_scripts)
        log_script_changes(inv, running);

    // when each script started running (forgotten once it stops, so a restart counts anew)
    for (auto it = g.first_seen.begin(); it != g.first_seen.end();)
        it = running.count(it->first) != 0 ? std::next(it) : g.first_seen.erase(it);
    for (const auto h : running)
        g.first_seen.emplace(h, now);

    // Story scripts already running when the world is there are controllers, not missions.
    // Taken again after a long loading screen (another save loaded).
    const bool in_world = player_in_world(inv);
    if (!in_world) {
        if (g.out_of_world_since == 0)
            g.out_of_world_since = now;
    } else {
        const bool reloaded = g.out_of_world_since != 0 && now - g.out_of_world_since >= 10;
        g.out_of_world_since = 0;
        if (!g.story_baseline_done || reloaded) {
            g.story_baseline.clear();
            for (const auto h : running)
                if (g.story.count(h) != 0)
                    g.story_baseline.insert(h);
            g.story_baseline_done = true;
            log_info(std::to_string(g.story_baseline.size()) + " story scripts already running, not counted as missions");
        }
    }

    const Active mission = in_world ? choose_mission(running, now, inv) : Active{};
    if (mission.hash != g.mission_hash) {
        g.mission_hash = mission.hash;
        g.mission_start = mission.hash != 0u ? now : 0;
        log_info(mission.hash == 0u ? std::string("mission: none (free roam)")
                                    : "mission: " + format_hash(mission.hash) +
                                          (mission.name.empty() ? " (no name yet)" : " = " + mission.name));
    }
    g.running = std::move(running);

    std::string activity = build_activity(inv, mission, in_world);
    std::lock_guard<std::mutex> lock(g_shared.mu);
    g_shared.activity = std::move(activity);
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    const vise::Host api(host);
    if (const auto status = api.check(); status != VISE_OK)
        return status;
    if (g.host)
        return VISE_ERR_ALREADY_REGISTERED;
    if (!api.has_capability("script_tick"))
        return VISE_ERR_NOT_SUPPORTED;
    if (const auto status = vise::fill_info(info, kPluginName, kPluginVersion, "vise-discord"); status != VISE_OK)
        return status;

    g = State{};
    g.host = api;
    g.dir = module_dir();
    g.cfg = load_config(g.dir + L"vise-discord.ini");
    g.missions = load_missions(g.dir + L"vise-discord-missions.ini");
    for (const auto h : load_hash_list(g.dir + L"vise-discord-story.txt"))
        g.story.insert(h);
    g.places = load_places(g.dir + L"vise-discord-places.ini");

    if (!g.cfg.enabled) {
        log_info("disabled in vise-discord.ini (enabled=0)");
        g = State{};
        return VISE_OK;
    }
    if (g.cfg.app_id.size() < 15) {
        log_warn("no app_id in plugins/vise-discord.ini - create a Discord application and paste its id (see README)");
        g = State{};
        return VISE_OK;
    }

    vise_handle_t handle{};
    if (const auto status = api.register_tick(&on_tick, nullptr, &handle); status != VISE_OK) {
        g = State{};
        return status;
    }
    g.tick = handle;

    g.stop = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g.worker = g.stop != nullptr ? ::CreateThread(nullptr, 0, &worker_entry, nullptr, 0, nullptr) : nullptr;
    if (g.worker == nullptr)
        log_warn("could not start the Discord thread");

    log_info(std::string("loaded ") + kPluginVersion + ", " + std::to_string(g.missions.size()) +
             " missions known, " + std::to_string(g.story.size()) + " story scripts, " +
             std::to_string(g.places.size()) + " places" +
             (g.cfg.story_detection ? "" : " (story detection off)") + (g.cfg.auto_learn ? ", auto-learn on" : "") +
             (g.cfg.log_scripts ? ", script log on" : ""));
    if (g.cfg.story_detection && g.story.empty())
        log_warn("vise-discord-story.txt missing or empty: only missions from vise-discord-missions.ini are shown");
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (!g.host || g.host.get() != host)
        return;
    if (vise_handle_valid(g.tick))
        (void)g.host.unregister_tick(g.tick);
    if (g.stop != nullptr)
        ::SetEvent(g.stop);
    if (g.worker != nullptr) {
        // Wait briefly so the presence is cleared; the thread keeps the module loaded if it needs longer.
        ::WaitForSingleObject(g.worker, 2000);
        ::CloseHandle(g.worker);
    }
    // g.stop stays open on purpose: a worker still running after the wait above reads it.
    g.worker = nullptr;
    g.host = vise::Host{nullptr};
}
