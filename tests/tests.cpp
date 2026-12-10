// Offline tests: Discord IPC against a fake Discord pipe server, JSON/UTF-8 helpers, INI parsing.
// Built by tests\run-tests.cmd with VISE_DISCORD_PIPE_PREFIX pointing at a private pipe name,
// so the real Discord app is never contacted.
#include "../src/config.hpp"
#include "../src/discord_ipc.hpp"
#include "../src/region.hpp"

#include <vise_game.hpp>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

using namespace vise_discord;

static int g_fail = 0;
#define CHECK(cond)                                                                \
    do {                                                                           \
        if (!(cond)) {                                                             \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);            \
            ++g_fail;                                                              \
        }                                                                          \
    } while (0)

// ---- fake Discord: one client, replies READY, then answers each frame; records what it got
struct Frame {
    std::uint32_t op;
    std::string body;
};

static bool read_exact(HANDLE h, char* p, DWORD n)
{
    DWORD got = 0;
    while (got < n) {
        DWORD r = 0;
        if (!ReadFile(h, p + got, n - got, &r, nullptr) || r == 0)
            return false;
        got += r;
    }
    return true;
}

static void write_frame(HANDLE h, std::uint32_t op, const std::string& body)
{
    std::vector<char> b(8 + body.size());
    const auto len = static_cast<std::uint32_t>(body.size());
    std::memcpy(b.data(), &op, 4);
    std::memcpy(b.data() + 4, &len, 4);
    std::memcpy(b.data() + 8, body.data(), body.size());
    DWORD w = 0;
    WriteFile(h, b.data(), static_cast<DWORD>(b.size()), &w, nullptr);
}

static void fake_discord(std::vector<Frame>* got, int frames_then_close)
{
    HANDLE h = CreateNamedPipeW(L"\\\\.\\pipe\\vise-discord-test-ipc-0", PIPE_ACCESS_DUPLEX,
                                PIPE_TYPE_BYTE | PIPE_WAIT, 1, 65536, 65536, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return;
    ConnectNamedPipe(h, nullptr);
    int answered = 0;
    for (;;) {
        char head[8];
        if (!read_exact(h, head, 8))
            break;
        Frame f{};
        std::uint32_t len = 0;
        std::memcpy(&f.op, head, 4);
        std::memcpy(&len, head + 4, 4);
        f.body.resize(len);
        if (len && !read_exact(h, f.body.data(), len))
            break;
        got->push_back(f);
        if (f.op == 0) {
            write_frame(h, 1, "{\"cmd\":\"DISPATCH\",\"evt\":\"READY\"}");
        } else if (answered++ < frames_then_close) {
            write_frame(h, 1, "{\"cmd\":\"SET_ACTIVITY\",\"evt\":null}");
        } else {
            write_frame(h, 2, "{\"code\":4000,\"message\":\"Invalid Client ID\"}");
            FlushFileBuffers(h);
            break;
        }
    }
    DisconnectNamedPipe(h);
    CloseHandle(h);
}

static void test_ipc_roundtrip()
{
    std::vector<Frame> got;
    std::thread server(fake_discord, &got, 100);
    Sleep(100);
    DiscordIpc ipc;
    CHECK(ipc.connect("123456789012345678"));
    CHECK(ipc.connected());
    const std::string act = "{\"details\":" + json_string("Mission: Über \"Vice\"") + "}";
    CHECK(ipc.set_activity(act, 4242));
    CHECK(ipc.set_activity("", 4242));  // clear
    ipc.close();
    server.join();

    CHECK(got.size() == 3);
    if (got.size() == 3) {
        CHECK(got[0].op == 0);
        CHECK(got[0].body == "{\"v\":1,\"client_id\":\"123456789012345678\"}");
        CHECK(got[1].op == 1);
        CHECK(got[1].body.find("\"cmd\":\"SET_ACTIVITY\"") != std::string::npos);
        CHECK(got[1].body.find("\"pid\":4242,\"activity\":{\"details\":\"Mission: \xC3\x9C" "ber \\\"Vice\\\"\"}") !=
              std::string::npos);
        CHECK(got[2].body.find("\"args\":{\"pid\":4242}") != std::string::npos);  // no activity = clear
    }
}

static void test_ipc_close_frame()
{
    std::vector<Frame> got;
    std::thread server(fake_discord, &got, 0);  // first SET_ACTIVITY gets a close frame
    Sleep(100);
    DiscordIpc ipc;
    CHECK(ipc.connect("123456789012345678"));
    CHECK(!ipc.set_activity("{\"details\":\"xx\"}", 1));
    CHECK(!ipc.connected());
    CHECK(ipc.last_error().find("Invalid Client ID") != std::string::npos);
    server.join();
}

static void test_ipc_no_server()
{
    DiscordIpc ipc;
    CHECK(!ipc.connect("123456789012345678"));
    CHECK(!ipc.connected());
}

static void test_helpers()
{
    CHECK(json_string("a\"b\\c\nd\te\x01") == "\"a\\\"b\\\\c\\nd\\te\\u0001\"");
    // "Fuß" = 46 75 C3 9F: a cut at 3 must not leave half of the ß
    CHECK(utf8_cut("Fu\xC3\x9F", 3) == "Fu");
    CHECK(utf8_cut("Fu\xC3\x9F", 4) == "Fu\xC3\x9F");
    CHECK(utf8_cut("abc", 10) == "abc");
    CHECK(std::strcmp(classify_region(-1102.0f, 789.0f), "Vice City") == 0);
    CHECK(std::strcmp(classify_region(1.0e6f, 0.0f), "Leonida") == 0);
}

static void test_config()
{
    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    const std::wstring ini = std::wstring(dir) + L"vise-discord-test.ini";
    const std::wstring mis = std::wstring(dir) + L"vise-discord-test-missions.ini";
    {
        FILE* f = nullptr;
        _wfopen_s(&f, ini.c_str(), L"wb");
        std::fputs("\xEF\xBB\xBF; comment\r\n[discord]\r\napp_id = 123456789012345678\r\nupdate_seconds = 2\r\n"
                   "[show]\r\nshow_vehicle = 0\r\n[texts]\r\ntext_on_foot = \"zu Fu\xC3\x9F\"\r\n"
                   "text_mission_prefix = Auftrag:\r\n[debug]\r\nlog_scripts = ja\r\nmark_key = 0x7A\r\n", f);
        std::fclose(f);
        _wfopen_s(&f, mis.c_str(), L"wb");
        std::fputs("[missions]\r\n0x00ABCDEF = Erste Mission\r\nmy_script = Zweite\r\n0x00000010 = ?\r\n"
                   "0x00000011 = -\r\n[other]\r\n0x1 = ignored\r\n", f);
        std::fclose(f);
    }
    const Config c = load_config(ini);
    CHECK(c.app_id == "123456789012345678");
    CHECK(c.update_seconds == 5);  // clamped to Discord's limit
    CHECK(!c.show_vehicle);
    CHECK(c.show_region);
    CHECK(c.text_on_foot == "zu Fu\xC3\x9F");
    CHECK(c.text_mission_prefix == "Auftrag: ");
    CHECK(c.log_scripts);
    CHECK(c.mark_key == 0x7A);

    const auto m = load_missions(mis);
    CHECK(m.size() == 4);
    if (m.size() == 4) {
        CHECK(m[0].script_hash == 0x00ABCDEFu && m[0].name == "Erste Mission");
        CHECK(!m[0].unnamed() && !m[0].ignored());
        CHECK(m[1].script_hash == vise::game::joaat32("my_script") && m[1].name == "Zweite");
        CHECK(m[2].script_hash == 0x10u && m[2].unnamed());
        CHECK(m[3].script_hash == 0x11u && m[3].ignored());
    }
    CHECK(c.story_detection && c.auto_learn && c.story_min_seconds == 20);
    const Config d = load_config(std::wstring(dir) + L"does-not-exist.ini");
    CHECK(d.app_id.empty() && d.update_seconds == 15 && !d.log_scripts);
    CHECK(!d.text_free_roam.empty() && !d.text_driving.empty());  // auto: filled from the Windows language
    DeleteFileW(ini.c_str());
    DeleteFileW(mis.c_str());
}

static void test_story_list()
{
    // the shipped list: 720 story scripts, all distinct, the known first script among them
    const auto list = load_hash_list(L"config\\vise-discord-story.txt");
    CHECK(list.size() == 720);
    std::vector<std::uint32_t> sorted(list);
    std::sort(sorted.begin(), sorted.end());
    CHECK(std::adjacent_find(sorted.begin(), sorted.end()) == sorted.end());
    CHECK(std::find(list.begin(), list.end(), 0x0043448Fu) != list.end());
    // a library script (used by others) is not in it
    CHECK(std::find(list.begin(), list.end(), 0xB6CB0CEBu) == list.end());

    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    const std::wstring p = std::wstring(dir) + L"vise-discord-test-hashes.txt";
    FILE* f = nullptr;
    _wfopen_s(&f, p.c_str(), L"wb");
    std::fputs("; comment\n0x0000ABCD\n  0x12345678 ; trailing\n# other\nnot a hash\n0x0\n", f);
    std::fclose(f);
    const auto h = load_hash_list(p);
    CHECK(h.size() == 2 && h[0] == 0xABCDu && h[1] == 0x12345678u);
    CHECK(load_hash_list(std::wstring(dir) + L"does-not-exist.txt").empty());
    DeleteFileW(p.c_str());
}

static void test_language()
{
    Config de;
    de.language = "de-DE";
    de.text_wanted = "Gesucht";  // set in the INI: kept
    resolve_language(de);
    CHECK(de.lang == &kGerman);
    CHECK(de.text_driving == "f\xC3\xA4hrt" && de.text_free_roam == "Freies Spiel");
    CHECK(de.text_on_foot == "zu Fu\xC3\x9F" && de.text_wanted == "Gesucht");

    Config en;
    en.language = "EN";
    resolve_language(en);
    CHECK(en.lang == &kEnglish && en.text_driving == "driving" && en.text_free_roam == "Free roam");

    Config other;
    other.language = "pt-BR";  // no Portuguese: English
    resolve_language(other);
    CHECK(other.lang == &kEnglish);
    CHECK(&texts_for("fr-CA") == &kFrench && &texts_for("ES") == &kSpanish);
    CHECK(&texts_for("it") == &kItalian && &texts_for("ru-RU") == &kRussian);
    CHECK(&texts_for("") == &kEnglish && &texts_for("x") == &kEnglish);
    for (const Texts* t : kLanguages)  // every field filled
        for (const char* s : {t->free_roam, t->mission_prefix, t->story_mission, t->loading, t->on_foot,
                              t->driving, t->vehicle_unknown, t->wanted, t->place_strip_club, t->place_home,
                              t->place_bar, t->place_club, t->place_garage, t->learned})
            CHECK(s != nullptr && *s != 0);

    CHECK(place_text(kEnglish, "Zu Hause") == "Zu Hause");
    CHECK(place_text(kGerman, "@home") == "Zu Hause");
    CHECK(place_text(kGerman, "@nope") == "nope");
}

static void test_retire()
{
    std::string t = "[missions]\r\n; learned\r\n0x074C5C69 = ?\r\n0x33cd097c = ?\r\n0x11111111 = ?\r\n"
                    "0x22222222 = Named ?\r\n0x074C5C69x = ?\r\nname = ?";
    CHECK(retire_unnamed(t, {0x074C5C69u, 0x33CD097Cu, 0x22222222u}) == 2);
    CHECK(t == "[missions]\r\n; learned\r\n0x074C5C69 = -\r\n0x33cd097c = -\r\n0x11111111 = ?\r\n"
               "0x22222222 = Named ?\r\n0x074C5C69x = ?\r\nname = ?");
    CHECK(retire_unnamed(t, {0x11111111u}) == 1 && t.find("0x11111111 = -") != std::string::npos);
}

static void test_places()
{
    // the shipped file: 3 strip clubs, 4 homes, 15 garages
    const auto shipped = load_places(L"config\\vise-discord-places.ini");
    CHECK(shipped.size() == 22);
    if (shipped.size() == 22) {
        CHECK(shipped[0].name == "NINE1NINE" && shipped[0].x == -675.0f && shipped[0].y == 478.0f);
        CHECK(shipped[0].text == "@strip_club" && !shipped[0].need_interior);
        CHECK(place_text(kGerman, shipped[0].text) == "Im Strip-Club");
        CHECK(place_text(kEnglish, shipped[0].text) == "At the strip club");
        CHECK(shipped[3].name == "Jason's Keys House" && shipped[3].text == "@home");
        CHECK(shipped[21].name == "Vela Rota Drive Garage" && shipped[21].radius == 20.0f);
        CHECK(place_text(kGerman, shipped[21].text) == "In der Garage");
    }

    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    const std::wstring p = std::wstring(dir) + L"vise-discord-test-places.ini";
    FILE* f = nullptr;
    _wfopen_s(&f, p.c_str(), L"wb");
    std::fputs("[places]\r\nMein Haus = 10.5, -20, 15, Zu Hause\r\n"
               ";Auskommentiert = 1, 2, 3, x\r\n"
               "Kaputt = 1, 2, 0, kein Radius\r\nZu kurz = 1, 2, 3\r\nKeine Zahl = a, 2, 3, x\r\n"
               "Bar = 1, 2, 3, In der Bar, INTERIOR\r\n[other]\r\nAnders = 1, 2, 3, x\r\n", f);
    std::fclose(f);
    const auto pl = load_places(p);
    CHECK(pl.size() == 2);
    if (pl.size() == 2) {
        CHECK(pl[0].name == "Mein Haus" && pl[0].x == 10.5f && pl[0].y == -20.0f && !pl[0].need_interior);
        CHECK(pl[0].text == "Zu Hause");
        CHECK(pl[1].name == "Bar" && pl[1].need_interior);
    }
    CHECK(load_places(std::wstring(dir) + L"does-not-exist.ini").empty());
    DeleteFileW(p.c_str());
}

int main()
{
    test_language();
    test_retire();
    test_places();
    test_story_list();
    test_helpers();
    test_config();
    test_ipc_no_server();
    test_ipc_roundtrip();
    test_ipc_close_frame();
    if (g_fail == 0)
        std::printf("all tests passed\n");
    return g_fail == 0 ? 0 : 1;
}
