// vise-discord.ini and vise-discord-missions.ini: tiny UTF-8 INI reader.
#pragma once

#include "lang.hpp"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace vise_discord {

struct Config {
    bool enabled = true;
    std::string app_id;              // Discord application id (discord.com/developers)
    int update_seconds = 15;         // min. seconds between two presence updates (Discord allows 5 per 20 s)

    bool show_character = true;
    bool show_region = true;
    bool show_vehicle = true;
    bool show_wanted = true;
    bool timer_per_mission = false;  // false: time since the game started; true: restarts with each mission

    std::string large_image = "title";
    std::string large_text;
    std::string small_image_jason = "jason";
    std::string small_image_lucia = "lucia";

    // language = auto | en | de. "auto" follows the Windows display language; resolved by load_config.
    std::string language = "auto";
    const Texts* lang = &kEnglish;

    // Texts on Discord. Empty in the INI = the built-in text of the language.
    std::string text_free_roam;
    std::string text_mission_prefix;
    std::string text_loading;
    std::string text_on_foot;
    std::string text_driving;        // "fährt" / "driving" + vehicle name
    std::string text_vehicle_unknown;
    std::string text_wanted;
    std::string text_story_mission;  // shown for a mission without a name

    bool story_detection = true;     // a story script (vise-discord-story.txt) started after loading = mission
    bool auto_learn = true;          // write newly seen mission scripts into vise-discord-missions.ini
    int story_min_seconds = 20;      // a story script must run this long before it counts
    int story_settle_seconds = 60;   // story scripts running in the first seconds after loading are controllers

    bool show_places = true;         // vise-discord-places.ini

    bool log_scripts = false;        // write script start/stop lines to vise-discord-scripts.log
    int mark_key = 0x13;             // Pause: writes a marker line into the script log
};

struct MissionEntry {
    std::uint32_t script_hash;  // JOAAT32 of the script name
    std::string name;           // shown on Discord; "?" = mission without a name, "-" = not a mission

    [[nodiscard]] bool ignored() const { return name == "-"; }
    [[nodiscard]] bool unnamed() const { return name == "?"; }
};

// Reads <dir>\vise-discord.ini. Missing file or keys keep the defaults.
Config load_config(const std::wstring& path);

// Picks c.lang from c.language and fills every empty text_* with the language's text.
void resolve_language(Config& c);

// Reads <dir>\vise-discord-missions.ini, section [missions]:
//   0x1234ABCD = Mission name     (hash as logged by log_scripts)
//   some_script_name = Mission    (hashed with JOAAT32)
std::vector<MissionEntry> load_missions(const std::wstring& path);

struct Place {
    std::string name;            // shown instead of the region ("Delights Cabaret")
    float x = 0.0f, y = 0.0f;    // world position
    float radius = 0.0f;         // metres, measured flat (x/y)
    std::string text;            // first line on Discord when no mission runs; "@strip_club" = built-in text
    bool need_interior = false;  // only when the game says the player is inside
};

// Reads vise-discord-places.ini, section [places]:
//   Name = x, y, radius, text [, interior]
std::vector<Place> load_places(const std::wstring& path);

// In the text of vise-discord-missions.ini, turns "0x........ = ?" into "0x........ = -" for each
// given hash (scripts that turned out to be controllers). Returns how many lines changed.
int retire_unnamed(std::string& text, const std::vector<std::uint32_t>& hashes);

// Reads one 0x........ hash per line (';' and '#' start comments). Missing file = empty.
std::vector<std::uint32_t> load_hash_list(const std::wstring& path);

} // namespace vise_discord
