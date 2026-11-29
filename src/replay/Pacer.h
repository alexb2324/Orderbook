#pragma once

#include <chrono>
#include <cstdint>

using Timepoint = std::chrono::time_point<std::chrono::steady_clock>;

class Pacer
{
public:

	Pacer(std::uint32_t speed, std::uint64_t startTime)
	:	playbackSpeed_ { speed },
		startAt_ { startTime }
	{ }

	// Returns timepoint when simulator thread should wake and process the next message
	[[nodiscard]] Timepoint dueAt(const std::uint64_t nextTimestamp) const
	{
		const auto elapsedTime = std::chrono::nanoseconds { nextTimestamp - exchangeStartTime_ };

		// Fast-forward
		if (nextTimestamp < startAt_)
		{
			return wallStartTime_ + elapsedTime / 1000;
		}

		// Calculate how much exchange time was spent fast-forwarding
		const auto fastForwardDuration = std::chrono::nanoseconds { startAt_ - exchangeStartTime_ };

		// Calculate exchange time elapsed since normal playback began
		const auto normalDuration = elapsedTime - fastForwardDuration;

		return wallStartTime_ + fastForwardDuration / 1000 + normalDuration / playbackSpeed_;
	}

	[[nodiscard]] bool isDue(const std::uint64_t timestamp, const Timepoint now) noexcept
	{
		if (!started_) [[unlikely]]
		{
			exchangeStartTime_ = timestamp;
			wallStartTime_ = now;
			started_ = true;
		}

		return dueAt(timestamp) <= now;
	}

private:
	std::uint32_t playbackSpeed_ { 1 };
	std::uint64_t startAt_ {};
	std::uint64_t exchangeStartTime_ {};
	Timepoint wallStartTime_;
	bool started_ { false };
};
