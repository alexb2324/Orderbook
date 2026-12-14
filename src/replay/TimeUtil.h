#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

[[nodiscard]] inline std::optional<std::uint64_t> parseTimeOfDay(std::string_view text) noexcept
{
    if (text.size() != 5 || text[2] != ':') { return std::nullopt; }

    for (int i : {0, 1, 3, 4})
    {
        if (text[i] < '0' || text[i] > '9') { return std::nullopt; }
    }
    const int hours = 10 * (text[0] - '0') + (text[1] - '0');
    const int minutes = 10 * (text[3] - '0') + (text[4] - '0');

    if (hours >= 24 || minutes >= 60) { return std::nullopt; }

    return (hours * 3600 + minutes * 60) * 1'000'000'000ull;
}
