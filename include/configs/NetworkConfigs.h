#pragma once
#include <cstddef>

namespace network::configs
{
	inline constexpr int kReceiverSocketBufferSize = 32 * 1024 * 1024; // 32 MB socket buffer
	inline constexpr std::size_t	kPacketBufferSize = 1'500;
	inline constexpr std::size_t	kMaxPacketSize = 1'400;
}
