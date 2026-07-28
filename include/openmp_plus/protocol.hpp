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
    TargetSelect = 13,
    UiDocumentOpen = 20,
    UiDocumentClose = 21,
    UiDocumentAction = 22,
    VehicleState = 30,
    VehicleClear = 31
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

enum class UiActionFlag : std::uint16_t
{
    None = 0,
    CloseOnSuccess = 1U << 0,
    AllowPayload = 1U << 1
};

constexpr UiActionFlag operator|(UiActionFlag left, UiActionFlag right)
{
    return static_cast<UiActionFlag>(static_cast<std::uint16_t>(left) |
                                     static_cast<std::uint16_t>(right));
}

constexpr bool hasFlag(std::uint16_t flags, UiActionFlag flag)
{
    return (flags & static_cast<std::uint16_t>(flag)) != 0;
}

inline constexpr std::size_t kMaximumUiDocumentTitleBytes = 64;
inline constexpr std::size_t kMaximumUiSlotLabelBytes = 40;
inline constexpr std::size_t kMaximumUiSlotValueBytes = 64;
inline constexpr std::size_t kMaximumUiActionLabelBytes = 40;
inline constexpr std::size_t kMaximumUiActionPayloadBytes = 64;
inline constexpr std::size_t kMaximumUiDocumentSlots = 16;
inline constexpr std::size_t kMaximumUiDocumentActions = 8;
inline constexpr std::uint32_t kDefaultUiDocumentLifetimeMilliseconds = 30000;
inline constexpr std::uint32_t kMaximumUiDocumentLifetimeMilliseconds = 300000;

struct UiDocumentSlot
{
    std::uint32_t id{};
    bool enabled{true};
    std::string label;
    std::string value;

    friend bool operator==(const UiDocumentSlot&, const UiDocumentSlot&) = default;
};

struct UiDocumentAction
{
    std::uint32_t id{};
    std::uint32_t slotId{};
    std::uint16_t flags{};
    bool enabled{true};
    std::string label;

    friend bool operator==(const UiDocumentAction&, const UiDocumentAction&) = default;
};

struct UiDocumentOpen
{
    std::uint64_t documentSessionId{};
    std::uint32_t documentId{};
    std::uint32_t lifetimeMilliseconds{kDefaultUiDocumentLifetimeMilliseconds};
    std::string title;
    std::vector<UiDocumentSlot> slots;
    std::vector<UiDocumentAction> actions;

    friend bool operator==(const UiDocumentOpen&, const UiDocumentOpen&) = default;
};

struct UiDocumentActionRequest
{
    std::uint64_t documentSessionId{};
    std::uint32_t documentId{};
    std::uint32_t actionId{};
    std::uint32_t slotId{};
    std::string payload;

    friend bool operator==(const UiDocumentActionRequest&,
                           const UiDocumentActionRequest&) = default;
};

enum class VehicleFlag : std::uint16_t
{
    None = 0,
    Engine = 1U << 0,
    Locked = 1U << 1,
    Lights = 1U << 2
};

constexpr VehicleFlag operator|(VehicleFlag left, VehicleFlag right)
{
    return static_cast<VehicleFlag>(static_cast<std::uint16_t>(left) |
                                    static_cast<std::uint16_t>(right));
}

constexpr bool hasFlag(std::uint16_t flags, VehicleFlag flag)
{
    return (flags & static_cast<std::uint16_t>(flag)) != 0;
}

inline constexpr std::uint16_t kDefaultVehicleStateLifetimeMilliseconds = 1500;
inline constexpr std::uint16_t kMaximumVehicleStateLifetimeMilliseconds = 30000;
inline constexpr std::uint16_t kMaximumVehicleSpeedKph = 1000;

struct VehicleState
{
    std::uint32_t vehicleId{};
    std::uint16_t lifetimeMilliseconds{kDefaultVehicleStateLifetimeMilliseconds};
    std::uint16_t speedKph{};
    std::uint8_t healthPercent{};
    std::uint8_t fuelPercent{};
    std::uint16_t flags{};

    friend bool operator==(const VehicleState&, const VehicleState&) = default;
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
[[nodiscard]] std::vector<std::uint8_t> encodeUiDocumentOpen(const UiDocumentOpen& document);
[[nodiscard]] bool decodeUiDocumentOpen(std::span<const std::uint8_t> bytes,
                                        UiDocumentOpen& document);
[[nodiscard]] std::vector<std::uint8_t>
encodeUiDocumentClose(std::uint64_t documentSessionId);
[[nodiscard]] bool decodeUiDocumentClose(std::span<const std::uint8_t> bytes,
                                         std::uint64_t& documentSessionId);
[[nodiscard]] std::vector<std::uint8_t>
encodeUiDocumentAction(const UiDocumentActionRequest& request);
[[nodiscard]] bool decodeUiDocumentAction(std::span<const std::uint8_t> bytes,
                                          UiDocumentActionRequest& request);
[[nodiscard]] std::vector<std::uint8_t> encodeVehicleState(const VehicleState& state);
[[nodiscard]] bool decodeVehicleState(std::span<const std::uint8_t> bytes,
                                      VehicleState& state);
[[nodiscard]] std::vector<std::uint8_t> encodeVehicleClear(std::uint32_t vehicleId);
[[nodiscard]] bool decodeVehicleClear(std::span<const std::uint8_t> bytes,
                                      std::uint32_t& vehicleId);

[[nodiscard]] const char* toString(DecodeError error);
} // namespace omp_plus::protocol
