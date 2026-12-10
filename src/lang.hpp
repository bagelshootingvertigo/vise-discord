// Built-in texts. language = auto | en | de | es | fr | it | ru in vise-discord.ini;
// any text_* key there overrides one text.
// This file is UTF-8 and is compiled with /utf-8.
// To add a language: add a Texts block below and add it to kLanguages.
#pragma once

#include <array>
#include <string_view>

namespace vise_discord {

struct Texts {
    const char* code;
    // Discord, first line
    const char* free_roam;
    const char* mission_prefix;
    const char* story_mission;
    const char* loading;
    // Discord, second line
    const char* on_foot;
    const char* driving;          // before the vehicle name: "driving Pegassi Tempesta"
    const char* vehicle_unknown;
    const char* wanted;
    // place texts usable as @key in vise-discord-places.ini
    const char* place_strip_club;
    const char* place_home;
    const char* place_bar;
    const char* place_club;
    // lines the plugin writes into its own files
    const char* learned;          // "; learned 2026-12-10 20:14 ..."
    const char* new_place;        // ";New place = x, y, 30, Text"
    const char* place_text;
    const char* inside;
    const char* outside;
};

inline constexpr Texts kEnglish{
    "en",
    "Free roam", "Mission:", "Story mission", "Loading...",
    "on foot", "driving", "a vehicle", "Wanted",
    "At the strip club", "At home", "At a bar", "At a club",
    "learned", "New place", "Text", "inside", "outside",
};

inline constexpr Texts kGerman{
    "de",
    "Freies Spiel", "Mission:", "Story-Mission", "Lädt...",
    "zu Fuß", "fährt", "ein Fahrzeug", "Fahndung",
    "Im Strip-Club", "Zu Hause", "In einer Bar", "Im Club",
    "gelernt", "Neuer Ort", "Text", "drinnen", "draußen",
};

inline constexpr Texts kSpanish{
    "es",
    "Juego libre", "Misión:", "Misión principal", "Cargando...",
    "a pie", "conduciendo", "un vehículo", "Buscado",
    "En el club de striptease", "En casa", "En un bar", "En un club",
    "aprendido", "Nuevo lugar", "Texto", "dentro", "fuera",
};

inline constexpr Texts kFrench{
    "fr",
    "Exploration libre", "Mission :", "Mission principale", "Chargement...",
    "à pied", "conduit", "un véhicule", "Recherché",
    "Au club de strip-tease", "À la maison", "Dans un bar", "En boîte",
    "appris", "Nouveau lieu", "Texte", "dedans", "dehors",
};

inline constexpr Texts kItalian{
    "it",
    "Esplorazione libera", "Missione:", "Missione principale", "Caricamento...",
    "a piedi", "guida", "un veicolo", "Ricercato",
    "Allo strip club", "A casa", "In un bar", "In un club",
    "appreso", "Nuovo luogo", "Testo", "dentro", "fuori",
};

inline constexpr Texts kRussian{
    "ru",
    "Свободная игра", "Миссия:", "Сюжетная миссия", "Загрузка...",
    "пешком", "за рулём", "транспорт", "Розыск",
    "В стрип-клубе", "Дома", "В баре", "В клубе",
    "найдено", "Новое место", "Текст", "внутри", "снаружи",
};

inline constexpr std::array<const Texts*, 6> kLanguages{&kEnglish, &kGerman, &kSpanish,
                                                        &kFrench,  &kItalian, &kRussian};

// "de", "de-DE", "FR-ca" ... -> that language by its first two letters; anything unknown -> English.
inline const Texts& texts_for(std::string_view code)
{
    if (code.size() >= 2) {
        const char a = static_cast<char>(code[0] | 0x20), b = static_cast<char>(code[1] | 0x20);
        for (const Texts* t : kLanguages)
            if (t->code[0] == a && t->code[1] == b)
                return *t;
    }
    return kEnglish;
}

// A place text from vise-discord-places.ini: "@strip_club" -> the language's text, anything else as written.
inline std::string_view place_text(const Texts& t, std::string_view text)
{
    if (text.empty() || text[0] != '@')
        return text;
    const std::string_view key = text.substr(1);
    if (key == "strip_club") return t.place_strip_club;
    if (key == "home") return t.place_home;
    if (key == "bar") return t.place_bar;
    if (key == "club") return t.place_club;
    return key;  // unknown key: show it rather than nothing
}

} // namespace vise_discord
