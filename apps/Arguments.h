#pragma once

#include <charconv>
#include <stdexcept>
#include <string>
#include <string_view>

template<class T>
T textToNumber(std::string_view text, const char* name, T minimum = 1)
{
    T value {};
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);

    if (result.ec != std::errc{} || result.ptr != end || value < minimum)
    {
        throw std::invalid_argument(std::string("Invalid ") + name);
    }
    return value;
}
