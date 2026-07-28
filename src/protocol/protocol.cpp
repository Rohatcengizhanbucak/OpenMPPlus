#include "openmp_plus/protocol.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>

namespace omp_plus::protocol
{
namespace
{
constexpr std::array<std::uint8_t, 4> kMagic{'O', 'M', 'P', '+'};
constexpr std::size_t kMaximumBuildIdBytes = 40;

class Writer
{
  public:
    void u8(std::uint8_t value)
    {
        bytes_.push_back(value);
    }

    void u16(std::uint16_t value)
    {
        bytes_.push_back(static_cast<std::uint8_t>(value & 0xFFU));
        bytes_.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
    }

    void u32(std::uint32_t value)
    {
        for (unsigned shift = 0; shift < 32; shift += 8)
            bytes_.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFU));
    }

    void u64(std::uint64_t value)
    {
        for (unsigned shift = 0; shift < 64; shift += 8)
            bytes_.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFU));
    }

    void raw(std::span<const std::uint8_t> bytes)
    {
        bytes_.insert(bytes_.end(), bytes.begin(), bytes.end());
    }

    [[nodiscard]] std::vector<std::uint8_t> take()
    {
        return std::move(bytes_);
    }

  private:
    std::vector<std::uint8_t> bytes_;
};

class Reader
{
  public:
    explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

    [[nodiscard]] bool u8(std::uint8_t& value)
    {
        if (remaining() < 1)
            return false;
        value = bytes_[offset_++];
        return true;
    }

    [[nodiscard]] bool u16(std::uint16_t& value)
    {
        if (remaining() < 2)
            return false;
        value = static_cast<std::uint16_t>(bytes_[offset_]) |
                static_cast<std::uint16_t>(bytes_[offset_ + 1]) << 8U;
        offset_ += 2;
        return true;
    }

    [[nodiscard]] bool u32(std::uint32_t& value)
    {
        if (remaining() < 4)
            return false;
        value = 0;
        for (unsigned shift = 0; shift < 32; shift += 8)
            value |= static_cast<std::uint32_t>(bytes_[offset_++]) << shift;
        return true;
    }

    [[nodiscard]] bool u64(std::uint64_t& value)
    {
        if (remaining() < 8)
            return false;
        value = 0;
        for (unsigned shift = 0; shift < 64; shift += 8)
            value |= static_cast<std::uint64_t>(bytes_[offset_++]) << shift;
        return true;
    }

    [[nodiscard]] bool raw(std::size_t size, std::span<const std::uint8_t>& value)
    {
        if (remaining() < size)
            return false;
        value = bytes_.subspan(offset_, size);
        offset_ += size;
        return true;
    }

    [[nodiscard]] std::size_t remaining() const
    {
        return bytes_.size() - offset_;
    }

  private:
    std::span<const std::uint8_t> bytes_;
    std::size_t offset_{};
};

[[nodiscard]] bool isKnownMessage(std::uint16_t raw)
{
    switch (static_cast<MessageType>(raw))
    {
    case MessageType::Hello:
    case MessageType::Welcome:
    case MessageType::Ping:
    case MessageType::Pong:
    case MessageType::Error:
        return true;
    }
    return false;
}

void writeVersion(Writer& writer, Version version)
{
    writer.u16(version.major);
    writer.u16(version.minor);
    writer.u16(version.patch);
}

[[nodiscard]] bool readVersion(Reader& reader, Version& version)
{
    return reader.u16(version.major) && reader.u16(version.minor) && reader.u16(version.patch);
}
} // namespace

std::vector<std::uint8_t> encodeFrame(const FrameHeader& header,
                                      std::span<const std::uint8_t> payload)
{
    if (payload.size() > kMaximumPayloadBytes)
        throw std::length_error("OpenMP+ payload exceeds the protocol limit.");

    Writer writer;
    writer.raw(kMagic);
    writer.u16(header.protocolVersion);
    writer.u16(kHeaderBytes);
    writer.u16(static_cast<std::uint16_t>(header.messageType));
    writer.u16(header.flags);
    writer.u64(header.sessionId);
    writer.u32(header.sequence);
    writer.u32(header.requestId);
    writer.u32(static_cast<std::uint32_t>(payload.size()));
    writer.raw(payload);
    return writer.take();
}

DecodeResult decodeFrame(std::span<const std::uint8_t> bytes)
{
    DecodeResult result;
    if (bytes.size() < kHeaderBytes)
    {
        result.error = DecodeError::TooShort;
        return result;
    }

    Reader reader(bytes);
    std::span<const std::uint8_t> magic;
    std::uint16_t headerBytes{};
    std::uint16_t message{};
    std::uint32_t payloadBytes{};

    if (!reader.raw(kMagic.size(), magic) ||
        !std::equal(magic.begin(), magic.end(), kMagic.begin()))
    {
        result.error = DecodeError::BadMagic;
        return result;
    }

    if (!reader.u16(result.frame.header.protocolVersion) || !reader.u16(headerBytes) ||
        !reader.u16(message) || !reader.u16(result.frame.header.flags) ||
        !reader.u64(result.frame.header.sessionId) || !reader.u32(result.frame.header.sequence) ||
        !reader.u32(result.frame.header.requestId) || !reader.u32(payloadBytes))
    {
        result.error = DecodeError::TooShort;
        return result;
    }

    if (result.frame.header.protocolVersion != kProtocolVersion)
    {
        result.error = DecodeError::UnsupportedVersion;
        return result;
    }
    if (headerBytes != kHeaderBytes)
    {
        result.error = DecodeError::BadHeaderSize;
        return result;
    }
    if (!isKnownMessage(message))
    {
        result.error = DecodeError::UnknownMessage;
        return result;
    }
    if (payloadBytes > kMaximumPayloadBytes)
    {
        result.error = DecodeError::PayloadTooLarge;
        return result;
    }
    if (reader.remaining() != payloadBytes)
    {
        result.error = DecodeError::SizeMismatch;
        return result;
    }

    result.frame.header.messageType = static_cast<MessageType>(message);
    result.frame.payload.assign(bytes.begin() + kHeaderBytes, bytes.end());
    return result;
}

std::vector<std::uint8_t> encodeClientHello(const ClientHello& hello)
{
    if (hello.buildId.size() > kMaximumBuildIdBytes)
        throw std::length_error("OpenMP+ build id exceeds the protocol limit.");

    Writer writer;
    writeVersion(writer, hello.clientVersion);
    writer.u64(hello.capabilities);
    writer.u8(static_cast<std::uint8_t>(hello.buildId.size()));
    writer.raw(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(hello.buildId.data()), hello.buildId.size()));
    return writer.take();
}

bool decodeClientHello(std::span<const std::uint8_t> bytes, ClientHello& hello)
{
    Reader reader(bytes);
    std::uint8_t buildIdBytes{};
    if (!readVersion(reader, hello.clientVersion) || !reader.u64(hello.capabilities) ||
        !reader.u8(buildIdBytes) || buildIdBytes > kMaximumBuildIdBytes ||
        reader.remaining() != buildIdBytes)
    {
        return false;
    }

    std::span<const std::uint8_t> buildId;
    if (!reader.raw(buildIdBytes, buildId))
        return false;

    hello.buildId.assign(reinterpret_cast<const char*>(buildId.data()), buildId.size());
    return true;
}

std::vector<std::uint8_t> encodeServerWelcome(const ServerWelcome& welcome)
{
    Writer writer;
    writeVersion(writer, welcome.serverVersion);
    writer.u64(welcome.acceptedCapabilities);
    writer.u32(welcome.heartbeatMilliseconds);
    return writer.take();
}

bool decodeServerWelcome(std::span<const std::uint8_t> bytes, ServerWelcome& welcome)
{
    Reader reader(bytes);
    return readVersion(reader, welcome.serverVersion) && reader.u64(welcome.acceptedCapabilities) &&
           reader.u32(welcome.heartbeatMilliseconds) && reader.remaining() == 0;
}

const char* toString(DecodeError error)
{
    switch (error)
    {
    case DecodeError::None:
        return "none";
    case DecodeError::TooShort:
        return "too_short";
    case DecodeError::BadMagic:
        return "bad_magic";
    case DecodeError::UnsupportedVersion:
        return "unsupported_version";
    case DecodeError::BadHeaderSize:
        return "bad_header_size";
    case DecodeError::UnknownMessage:
        return "unknown_message";
    case DecodeError::PayloadTooLarge:
        return "payload_too_large";
    case DecodeError::SizeMismatch:
        return "size_mismatch";
    case DecodeError::MalformedPayload:
        return "malformed_payload";
    }
    return "unknown";
}
} // namespace omp_plus::protocol
