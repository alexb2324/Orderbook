#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <stdexcept>

class Pacer
{
    using Timepoint = std::chrono::steady_clock::time_point;

    static constexpr std::uint64_t fastForwardAfterMarketClose = (16ULL * 3600 + 5 * 60) * 1'000'000'000; // Start fast-forward at 16:05

public:
    Pacer(std::uint32_t speed, std::uint64_t startTime)
    :   speed_ { speed },
        startAt_ { startTime }
    {
        if (!speed) { throw std::invalid_argument("Playback speed must be positive"); }
    }

    Timepoint dueAt(std::uint64_t timestamp, Timepoint now)
    {
        if (!started_)
        {
            exchangeStart_ = timestamp;
            wallStart_ = now;
            startAt_ = std::max(startAt_, timestamp);
            started_ = true;
        }
        // Only the interval from the requested start to 16:00 uses the selected speed.
        const auto elapsed = std::max(timestamp, exchangeStart_) - exchangeStart_;
        const auto regularEnd = std::min(timestamp, fastForwardAfterMarketClose);
        const auto regular = regularEnd > startAt_ ? regularEnd - startAt_ : 0;
        const auto fast = elapsed - regular;

        return wallStart_ + std::chrono::nanoseconds(fast / 1000 + regular / speed_);
    }

private:
    std::uint32_t speed_;
    std::uint64_t startAt_;
    std::uint64_t exchangeStart_ {};
    Timepoint wallStart_ {};
    bool started_ {};
};
