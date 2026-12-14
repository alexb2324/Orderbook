#pragma once
#include <ranges>

#include <chrono>
#include <mutex>
#include <string>
#include "MarketSnapshot.h"
#include "configs/ConsoleConfigs.h"
#include "market_state/MarketState.h"

class SnapshotPublisher
{
    using Clock = std::chrono::steady_clock;

public:
    explicit SnapshotPublisher(std::string_view symbol)
    : symbol_ { symbol }
    { }

    // Single writer. Only the completed snapshot is shared with the renderer.
    void tryPublish(const MarketState& state, bool force = false)
    {
        const auto now = Clock::now();
        if (!force && now - last_ < console::config::kPublishToConsoleInterval) return;
        last_ = now;
        if (!locate_) locate_ = state.stockDirectory().findLocate(symbol_);

        MarketSnapshot next {};
        next.messages = state.messageCount();
        next.liveOrders = state.market().liveOrders();
        next.exchangeTime = state.lastTimestamp();
        next.wallSeconds = std::chrono::duration<double>(now - start_).count();
        next.symbolFound = locate_.has_value();
        if (locate_)
        {
            const auto& book = state.market().orderbook(*locate_);
            copyLevels(book.bestBids(), next.bids);
            copyLevels(book.bestAsks(), next.asks);

            // Bound work even for an inactive symbol.
            std::size_t count = 0;
            for (const auto& trade : state.tradeBook().trades() | std::views::reverse | std::views::take(50'000))
            {
                if (trade.stockLocate != *locate_ || trade.broken) continue;
                next.recentTrades[count++] = trade;
                if (count == next.recentTrades.size()) break;
            }
        }

        // Never wait for the renderer.
        std::unique_lock lock(mutex_, std::try_to_lock);
        if (!lock.owns_lock()) { return; }

        snapshot_ = next;
    }

    [[nodiscard]] MarketSnapshot load() const
    {
        std::lock_guard lock(mutex_);
        return snapshot_;
    }

private:
    static void copyLevels(auto levels, auto& output)
    {
        std::size_t i = 0;
        for (const auto& level : levels | std::views::take(output.size()))
        {
            output[i++] = {level.totalShares, level.price, level.orderCount};
        }
    }

    std::string symbol_;
    std::optional<itch::StockLocate> locate_;
    Clock::time_point start_ = Clock::now();
    Clock::time_point last_ {};
    mutable std::mutex mutex_;
    MarketSnapshot snapshot_ {};
};
