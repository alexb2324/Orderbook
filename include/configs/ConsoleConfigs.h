#pragma once
#include <chrono>

namespace console::config
{
	inline constexpr auto kPublishToConsoleInterval = std::chrono::milliseconds(16); // Targeting 60 fps
}