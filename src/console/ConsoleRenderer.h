#pragma once

#include <format>
#include <iterator>
#include <string>

#include "../../third_party/rigtorp/Seqlock.h"
#include "ConsoleSnapshotMessage.h"

class ConsoleRenderer
{
public:
    explicit ConsoleRenderer(std::string_view symbol, const rigtorp::Seqlock<ConsoleSnapshotMessage>& seqLock)
    :   symbol_ { symbol },
        snapshotSeqLock_ { seqLock }
    {}

    void run(const std::stop_token& stopToken)
    {
        while (!stopToken.stop_requested())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            const auto snapshot = snapshotSeqLock_.load(); // Read snapshot from SeqLock

            render(snapshot);
            std::fwrite(consoleFrame_.data(), 1, consoleFrame_.size(), stdout);
            std::fflush(stdout);
        }
    }

    void render(const ConsoleSnapshotMessage& message)
    {
        consoleFrame_.clear();
        const auto outputIt = std::back_inserter(consoleFrame_);
        std::format_to(outputIt, "\x1b[H\x1b[J"); // cursor home + clear: one write, no flicker

        std::format_to(outputIt, "Msgs Processed: {:>12} ({:>3.2f}M Msg/s)     Live Orders: {:>12}\n",
            formatNumberWithCommas(message.messages),
            message.wallSeconds > 0 ? message.messages / message.wallSeconds / 1e6 : 0.0,
            formatNumberWithCommas(message.liveOrders));
        std::format_to(outputIt, "Stock: {:<6}   Price: {:<8}              Exchange Time: {}\n\n\n", symbol_, formatPriceHeader(message.recentTrades.front().price), formatTime(message.exchangeTime));

        std::format_to(outputIt, " ------------------------------ Orderbook ------------------------------\n");
        std::format_to(outputIt, " |   {:>6} {:>9} {:>11}   |   {:<11} {:<9} {:<6}   |\n", "Volume", "Shares", "Price", "Price", "Shares", "Volume");

        if (!message.symbolFound)
        {
            std::format_to(outputIt, "\n{:<14}(15 Second Session Timeout)\n"," ");
            std::format_to(outputIt, "\n{:<14}(Symbol not in stock directory yet!)\n"," "); return;
        }

        for (int i {}; i < message.bids.size(); ++i)
        {
            std::string left(29, ' '), right;
            left = std::format(" |   {:>6} {:>9} {:>11}", message.bids[i].orderCount, message.bids[i].totalShares, formatPrice(message.bids[i].price));
            right = std::format("{:<11} {:<9} {:<6}   |", formatPrice(message.asks[i].price), message.asks[i].totalShares, message.asks[i].orderCount);

            std::format_to(outputIt, "{}   |   {}\n", left, right);
        }



        // Trades processing
        std::format_to(outputIt, " -----------------------------------------------------------------------\n\n");
        std::format_to(outputIt, "       ---------------------- Recent Trades ----------------------\n");
        std::format_to(outputIt, "       |   {:<13} {:>11} {:>9} {:>7} {:>7}   |\n", "Time", "Price", "Shares", "Side", "Type");

        for (std::size_t i {}; i < message.recentTrades.size(); ++i)
        {
            if (i < message.tradeCount)
            {
                const auto& trade = message.recentTrades[i];

                std::format_to(outputIt, "       |   {:<13} {:>11} {:>9} {:>7} {:>7}   |\n",
                    formatTime(trade.timestamp),
                    formatPrice(trade.price),
                    trade.shares,
                    trade.side,
                    static_cast<char>(trade.tradeType));
            }
            else
            {
                std::format_to(outputIt, "       |   {:<13} {:>11} {:>9} {:>7} {:>7}   |\n",
                    "-", "-", "-", "-", "-");
            }
        }
        std::format_to(outputIt, "       -----------------------------------------------------------\n");
    }

    static std::string formatPriceHeader(market::Price p) { return std::format("{}.{:02}", p / 10'000, (p % 10'000) / 100); }

    static std::string formatPrice(market::Price p) { return std::format("{}.{:04}", p / 10'000, p % 10'000); }

    static std::string formatTime(itch::Timestamp ns)
    {
        const auto s = ns / 1'000'000'000;
        return std::format("{:02}:{:02}:{:02}.{:03}", s / 3600, s / 60 % 60, s % 60, ns % 1'000);
    }

    static std::string formatNumberWithCommas(std::size_t value)
    {
        std::string result = std::to_string(value);

        for (std::ptrdiff_t i = static_cast<std::ptrdiff_t>(result.size()) - 3; i > 0; i -= 3)
        {
            result.insert(static_cast<std::size_t>(i), ",");
        }
        return result;
    }

private:
    std::string symbol_ {};
    const rigtorp::Seqlock<ConsoleSnapshotMessage>& snapshotSeqLock_;
    std::string consoleFrame_ {};
};