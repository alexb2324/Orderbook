#pragma once

#include "BenchmarkUtil.h"
#include "MessageLatency.h"
#include "book_engine/BookEngine.h"
#include "data_source/filesource/FileSource.h"

template<class Timing = NoTiming>
void runBenchmark(const std::filesystem::path& path)
{
    FileSource source(path, true);
    const auto data = source.bytes();

    ItchFrameReader reader(data);
    const auto start = Clock::now();
    BookEngine engine;
    Timing timing {};

    while (!reader.empty())
    {
        const auto message = reader.next().payload();
        if constexpr (Timing::kEnabled)
        {
            const auto before = cycles();
            engine.onMessage(message);
            timing.record(std::to_integer<unsigned char>(message.front()), cycles() - before);
        }
        else
        {
            engine.onMessage(message);
        }
    }

    const double seconds = std::chrono::duration<double>(Clock::now() - start).count();
    const auto messages = engine.marketState().messageCount();

    if (!messages || seconds <= 0)
    {
        throw std::runtime_error("No measurable samples");
    }

    if constexpr (Timing::kEnabled)
    {
        const double ns = calibrateNsPerCycle();
        timing.printEachMessageLatency(ns);
        timing.printOverall(ns);
    }

    std::println("Processed {} messages ({} bytes) in {:.3f} s", messages, data.size(), seconds);
    std::println("{:.2f} M msgs/s, {:.1f} MB/s, {:.1f} ns/message",
                 messages / seconds / 1e6, data.size() / seconds / 1e6, seconds * 1e9 / messages);
    std::println("Live orders: {}, recorded trades: {}", engine.marketState().market().liveOrders(),
                 engine.marketState().tradeBook().size());
}
