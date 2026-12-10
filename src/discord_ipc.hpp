// Discord Rich Presence over Discord's local IPC pipe (\\.\pipe\discord-ipc-N).
// No library and no network: frames go only to the Discord app on this PC.
// Protocol: 8-byte header (u32 opcode, u32 length) + UTF-8 JSON body.
//   op 0 = handshake {"v":1,"client_id":"..."}, op 1 = frame (SET_ACTIVITY), op 2 = close.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace vise_discord {

class DiscordIpc {
public:
    DiscordIpc() = default;
    ~DiscordIpc();
    DiscordIpc(const DiscordIpc&) = delete;
    DiscordIpc& operator=(const DiscordIpc&) = delete;

    // Tries discord-ipc-0..9 and sends the handshake. False when Discord is not running
    // or refused the client id.
    bool connect(std::string_view app_id);

    [[nodiscard]] bool connected() const noexcept { return pipe_ != nullptr; }

    // activity_json is a JSON object ({"details":...}); empty clears the presence.
    // False (and disconnected) when the pipe broke.
    bool set_activity(std::string_view activity_json, std::uint32_t pid);

    void close() noexcept;

    // Last failure, for the log.
    [[nodiscard]] const std::string& last_error() const noexcept { return last_error_; }

private:
    bool write_frame(std::uint32_t op, std::string_view body);
    bool read_frame(std::uint32_t timeout_ms);  // reads and drops one reply

    void* pipe_ = nullptr;  // HANDLE
    std::uint64_t nonce_ = 0;
    std::string last_error_;
};

// JSON string literal with quotes; UTF-8 passes through unchanged.
std::string json_string(std::string_view s);

// Cuts to at most max_bytes without splitting a UTF-8 sequence.
std::string utf8_cut(std::string_view s, std::size_t max_bytes);

} // namespace vise_discord
