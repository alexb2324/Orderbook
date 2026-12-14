#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>

namespace market::configs
{
	static constexpr std::size_t kStockDirectoryMaxSize = 1u << 16;
	static constexpr std::uint32_t kInvalidPrice = std::numeric_limits<std::uint32_t>::max();
	static constexpr std::uint64_t kTradeBookReserveDailyTradeCount = 10'000'000;
	static constexpr std::size_t kOrderTableReserveDailyOrderCount = 10'000'000;
}
