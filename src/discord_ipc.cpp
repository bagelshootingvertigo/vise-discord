#include "discord_ipc.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <vector>

namespace vise_discord {

namespace {

constexpr std::uint32_t kOpHandshake = 0;
constexpr std::uint32_t kOpFrame = 1;
constexpr std::uint32_t kOpClose = 2;
constexpr std::uint32_t kMaxFrame = 1u << 20;

} // namespace

DiscordIpc::~DiscordIpc() { close(); }

void DiscordIpc::close() noexcept
{
    if (pipe_ != nullptr) {
        ::CloseHandle(static_cast<HANDLE>(pipe_));
        pipe_ = nullptr;
    }
}

bool DiscordIpc::connect(std::string_view app_id)
{
    close();
    last_error_.clear();
    for (int i = 0; i < 10; ++i) {
#ifdef VISE_DISCORD_TEST_PIPE
#define VISE_DISCORD_PIPE_PREFIX L"\\\\.\\pipe\\vise-discord-test-ipc-"  // offline tests: fake server
#else
#define VISE_DISCORD_PIPE_PREFIX L"\\\\.\\pipe\\discord-ipc-"
#endif
        wchar_t name[96];
        std::swprintf(name, 96, VISE_DISCORD_PIPE_PREFIX L"%d", i);
        HANDLE h = ::CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            continue;
        pipe_ = h;
        std::string hello = "{\"v\":1,\"client_id\":" + json_string(app_id) + "}";
        if (write_frame(kOpHandshake, hello) && read_frame(3000))
            return true;  // READY
        close();
    }
    if (last_error_.empty())
        last_error_ = "discord is not running (no discord-ipc pipe)";
    return false;
}

bool DiscordIpc::set_activity(std::string_view activity_json, std::uint32_t pid)
{
    last_error_.clear();
    if (pipe_ == nullptr)
        return false;
    std::string args = "{\"pid\":" + std::to_string(pid);
    if (!activity_json.empty()) {
        args += ",\"activity\":";
        args += activity_json;
    }
    args += "}";
    char nonce[32];
    std::snprintf(nonce, sizeof(nonce), "vise-%llu", static_cast<unsigned long long>(++nonce_));
    std::string frame = "{\"cmd\":\"SET_ACTIVITY\",\"args\":" + args + ",\"nonce\":\"" + nonce + "\"}";
    if (write_frame(kOpFrame, frame) && read_frame(3000))
        return true;
    close();
    return false;
}

bool DiscordIpc::write_frame(std::uint32_t op, std::string_view body)
{
    std::vector<char> buf(8 + body.size());
    const auto len = static_cast<std::uint32_t>(body.size());
    std::memcpy(buf.data(), &op, 4);
    std::memcpy(buf.data() + 4, &len, 4);
    std::memcpy(buf.data() + 8, body.data(), body.size());
    DWORD written = 0;
    if (!::WriteFile(static_cast<HANDLE>(pipe_), buf.data(), static_cast<DWORD>(buf.size()), &written, nullptr) ||
        written != buf.size()) {
        last_error_ = "write to discord pipe failed";
        return false;
    }
    return true;
}

bool DiscordIpc::read_frame(std::uint32_t timeout_ms)
{
    HANDLE h = static_cast<HANDLE>(pipe_);
    auto read_exact = [&](char* out, std::uint32_t want) -> bool {
        std::uint32_t got = 0;
        const ULONGLONG deadline = ::GetTickCount64() + timeout_ms;
        while (got < want) {
            DWORD avail = 0;
            if (!::PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr)) {
                last_error_ = "discord pipe closed";
                return false;
            }
            if (avail == 0) {
                if (::GetTickCount64() > deadline) {
                    last_error_ = "no reply from discord";
                    return false;
                }
                ::Sleep(10);
                continue;
            }
            DWORD chunk = 0;
            const DWORD ask = (want - got) < avail ? (want - got) : avail;
            if (!::ReadFile(h, out + got, ask, &chunk, nullptr) || chunk == 0) {
                last_error_ = "read from discord pipe failed";
                return false;
            }
            got += chunk;
        }
        return true;
    };

    char head[8];
    if (!read_exact(head, 8))
        return false;
    std::uint32_t op = 0, len = 0;
    std::memcpy(&op, head, 4);
    std::memcpy(&len, head + 4, 4);
    if (len > kMaxFrame) {
        last_error_ = "bad frame from discord";
        return false;
    }
    std::string body(len, '\0');
    if (len > 0 && !read_exact(body.data(), len))
        return false;
    if (op == kOpClose) {
        last_error_ = "discord closed the connection: " + utf8_cut(body, 200);
        return false;
    }
    // An ERROR event (e.g. an invalid activity) still keeps the pipe usable; surface it.
    if (body.find("\"evt\":\"ERROR\"") != std::string::npos)
        last_error_ = "discord error: " + utf8_cut(body, 200);
    return true;
}

std::string json_string(std::string_view s)
{
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char esc[8];
                std::snprintf(esc, sizeof(esc), "\\u%04x", c);
                out += esc;
            } else {
                out.push_back(ch);
            }
        }
    }
    out.push_back('"');
    return out;
}

std::string utf8_cut(std::string_view s, std::size_t max_bytes)
{
    if (s.size() <= max_bytes)
        return std::string(s);
    std::size_t end = max_bytes;
    // step back over continuation bytes (10xxxxxx) so a sequence is never split
    while (end > 0 && (static_cast<unsigned char>(s[end]) & 0xC0) == 0x80)
        --end;
    return std::string(s.substr(0, end));
}

} // namespace vise_discord
