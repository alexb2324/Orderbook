#pragma once

#include <format>
#include <stdexcept>
#include "configs/ItchConfigs.h"
#include "Decode.h"

inline void validateMessage(itch::Bytes message)
{
    if (message.empty()) [[unlikely]] { throw std::runtime_error("Empty ITCH message"); }

    const auto type = std::to_integer<unsigned char>(message.front());
    const auto expected = itch::configs::kMessageLengths[type];

    if (message.size() != expected) [[unlikely]]
    {
        throw std::runtime_error(std::format("ITCH type 0x{:02x}: expected {} bytes, got {}", type, expected, message.size()));
    }
    if (type == 'C' && message[31] != std::byte{'Y'} && message[31] != std::byte{'N'})
    {
        throw std::runtime_error("Invalid execution printable flag");
    }
}

struct ItchFrame
{
    itch::Bytes bytes;
    [[nodiscard]] itch::Bytes payload() const { return bytes.subspan<itch::configs::kItchMessageOffset>(); }
};

class ItchFrameReader
{
public:
    explicit ItchFrameReader(itch::Bytes data)
    : remaining_ { data }
    { }

    [[nodiscard]] bool empty() const noexcept { return remaining_.empty(); }

    ItchFrame next()
    {
        constexpr auto prefix = itch::configs::kItchMessageOffset;

        if (remaining_.size() < prefix) [[unlikely]]
        {
            throw std::runtime_error("Truncated ITCH length prefix");
        }

        const auto length = convertBLEndian<itch::MessageLength>(remaining_.data());
        const std::size_t size = prefix + length;

        if (!length || size > remaining_.size()) [[unlikely]]
        {
            throw std::runtime_error("Invalid or truncated ITCH frame");
        }

        const auto frame = remaining_.first(size);
        remaining_ = remaining_.subspan(size);
        return {frame};
    }

private:
    itch::Bytes remaining_;
};
