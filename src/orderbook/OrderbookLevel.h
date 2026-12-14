#pragma once

#include <cstdint>

struct OrderbookLevel
{
    std::uint64_t totalShares {};
    std::uint32_t price {};
    std::uint32_t orderCount {};
    bool operator==(const OrderbookLevel&) const = default;
};
