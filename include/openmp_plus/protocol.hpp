#pragma once

#include "openmp_plus/version.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace omp_plus::protocol
{
inline constexpr std::uint16_t kProtocolVersion = 1;
inline constexpr std::uint16_t kHeaderBytes = 32;
inline constexpr std::size_t kMaximumPayloadBytes = 4096;
inline constexpr std::size_t kMaximumFrameBytes = kHeaderBytes + kMaximumPayloadBytes;
inline constexpr std::uint16_t kRpcId = 221;

enum class MessageType : std::uint16_t
{
    Hello = 1,
    Welcome = 2,
    Ping = 3,
    Pong = 4,
    Error = 5,
    TargetContext = 10,
    TargetClear = 11,
    TargetMode = 12,
    TargetSelect = 13
};

enum class Capability : std::uint64_t
{
    None = 0,
    Target = 1ULL << 0,
    UserInterface = 1ULL << 1,
    Vehicle = 1ULL << 2,
    Build = 1ULL << 3,
    Diagnostics = 1ULL << 4
};

constexpr Capability operator|(Capability left, Capability right)
{
    return static_cast<Capability>(static_cast<std::uint64_t>(left) |
                                   static_cast<std::uint64_t>(right));
}

enum class DecodeError
{
    None,
    TooShort,
    BadMagic,
    UnsupportedVersion,
    BadHeaderSize,
    UnknownMessage,
    PayloadTooLarge,
    SizeMismatch,
    MalformedPayload
};

struct FrameHeader
{
    std::uint16_t protocolVersion{kProtocolVersion};
    MessageType messageType{MessageType::Error};
    std::uint16_t flags{};
    std::uint64_t sessionId{};
    std::uint32_t sequence{};
    std::uint32_t requestId{};
};

struct Frame
{
    FrameHeader header;
    std::vector<std::uint8_t> payload;
};

struct DecodeResult
{
    Frame frame;
    DecodeError error{DecodeError::None};

    [[nodiscard]] explicit operator bool() const
    {
        return error == DecodeError::None;
    }
};

struct ClientHello
{
    Version clientVersion;
    std::uint64_t capabilities{};
    std::string buildId;
};

struct ServerWelcome
{
    Version serverVersion;
    std::uint64_t acceptedCapabilities{};
    std::uint32_t heartbeatMilliseconds{5000};
};

enum class TargetFlag : std::uint16_t
{
    None = 0,
    HidePrompt = 1U << 0,
    DirectSelect = 1U << 1
};

constexpr TargetFlag operator|(TargetFlag left, TargetFlag right)
{
    return static_cast<TargetFlag>(static_cast<std::uint16_t>(left) |
                                   static_cast<std::uint16_t>(right));
}

constexpr bool hasFlag(std::uint16_t flags, TargetFlag flag)
{
    return (flags & static_cast<std::uint16_t>(flag)) != 0;
}

inline constexpr std::size_t kMaximumTargetTitleBytes = 48;
inline constexpr std::size_t kMaximumTargetLabelBytes = 48;
inline constexpr std::size_t kMaximumTargetOptions = 8;
inline constexpr std::uint16_t kDefaultTargetLifetimeMilliseconds = 1000;
inline constexpr std::uint16_t kMaximumTargetLifetimeMilliseconds = 30000;

struct TargetOption
{
    std::uint32_t id{};
    bool enabled{true};
    std::string label;

    friend bool operator==(const TargetOption&, const TargetOption&) = default;
};

struct TargetContext
{
    std::uint64_t contextId{};
    std::uint32_t targetId{};
    std::uint16_t lifetimeMilliseconds{kDefaultTargetLifetimeMilliseconds};
    std::uint16_t flags{};
    std::string title;
    std::vector<TargetOption> options;

    friend bool operator==(const TargetContext&, const TargetContext&) = default;
};

struct TargetMode
{
    std::uint64_t contextId{};
    std::uint32_t targetId{};
    bool opened{};
};

struct TargetSelection
{
    std::uint64_t contextId{};
    std::uint32_t targetId{};
    std::uint32_t optionId{};
};

[[nodiscard]] std::vector<std::uint8_t> encodeFrame(const FrameHeader& header,
                                                    std::span<const std::uint8_t> payload);

[[nodiscard]] DecodeResult decodeFrame(std::span<const std::uint8_t> bytes);

[[nodiscard]] std::vector<std::uint8_t> encodeClientHello(const ClientHello& hello);
[[nodiscard]] bool decodeClientHello(std::span<const std::uint8_t> bytes, ClientHello& hello);

[[nodiscard]] std::vector<std::uint8_t> encodeServerWelcome(const ServerWelcome& welcome);
[[nodiscard]] bool decodeServerWelcome(std::span<const std::uint8_t> bytes, ServerWelcome& welcome);

[[nodiscard]] std::vector<std::uint8_t> encodeTargetContext(const TargetContext& context);
[[nodiscard]] bool decodeTargetContext(std::span<const std::uint8_t> bytes, TargetContext& context);
[[nodiscard]] std::vector<std::uint8_t> encodeTargetClear(std::uint64_t contextId);
[[nodiscard]] bool decodeTargetClear(std::span<const std::uint8_t> bytes, std::uint64_t& contextId);
[[nodiscard]] std::vector<std::uint8_t> encodeTargetMode(const TargetMode& mode);
[[nodiscard]] bool decodeTargetMode(std::span<const std::uint8_t> bytes, TargetMode& mode);
[[nodiscard]] std::vector<std::uint8_t> encodeTargetSelection(const TargetSelection& selection);
[[nodiscard]] bool decodeTargetSelection(std::span<const std::uint8_t> bytes,
                                         TargetSelection& selection);

[[nodiscard]] const char* toString(DecodeError error);
} // namespace omp_plus::protocol
