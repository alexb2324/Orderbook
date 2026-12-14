#include <exception>
#include <print>
#include <pthread.h>
#include <sched.h>
#include <thread>
#include "Arguments.h"
#include "BenchmarkRunner.h"
#include "console/ConsoleRenderer.h"
#include "feed_handler/FeedHandler.h"
#include "network/UdpReceiver.h"

static int parseCore(std::string_view text)
{
    const int core = textToNumber<int>(text, "CPU core", 0);
    if (core >= CPU_SETSIZE) { throw std::invalid_argument("CPU index outside affinity mask"); }
    return core;
}

static void pin(pthread_t thread, int core)
{
    cpu_set_t mask;
    CPU_ZERO(&mask);
    CPU_SET(core, &mask);
    const int error = pthread_setaffinity_np(thread, sizeof(mask), &mask);
    if (error)
    {
        throw std::system_error(error, std::generic_category(), "Cannot pin CPU " + std::to_string(core));
    }
}

static void runLive(const std::string& host, std::uint16_t port, std::string_view symbol,
                    int engineCore, int rendererCore)
{
    if (symbol.empty() || symbol.size() > 8 || symbol.find_first_not_of(' ') == symbol.npos)
    {
        throw std::invalid_argument("Expected a 1-8 character symbol");
    }

    BookEngine engine;
    FeedHandler feed(engine);
    UdpReceiver receiver(host, port);
    SnapshotPublisher publisher(symbol);
    ConsoleRenderer renderer(symbol, publisher);
    std::exception_ptr renderError;
    std::stop_source stop;
    std::jthread display([&](std::stop_token token) {
        try
        {
            renderer.run(token);
        }
        catch (...)
        {
            renderError = std::current_exception();
            stop.request_stop();
        }
    });

    pin(display.native_handle(), rendererCore);
    pin(pthread_self(), engineCore);

    // Keep feed errors on the main thread. jthread stops and joins on unwind.
    while (!stop.stop_requested() && feed.onDatagram(receiver.receivePacket()))
    {
        publisher.tryPublish(engine.marketState());
    }
    publisher.tryPublish(engine.marketState(), true);
    display.request_stop();
    display.join();

    if (renderError)
    {
        std::rethrow_exception(renderError);
    }

    std::println("Session complete. {} messages, {} foreign packets ignored.",
                 engine.marketState().messageCount(), feed.ignoredPackets());
}

int main(int argc, char** argv)
try
{
    const std::string_view mode = argc > 1 ? argv[1] : "";
    if (mode == "LIVE" && argc == 7)
    {
        runLive(argv[2], textToNumber<std::uint16_t>(argv[3], "port"), argv[4], parseCore(argv[5]), parseCore(argv[6]));
    }
    else if (mode == "BENCHMARK" && (argc == 4 || (argc == 5 && std::string_view(argv[4]) == "--latency")))
    {
        pin(pthread_self(), parseCore(argv[3]));
        if (argc == 5)
        {
            runBenchmark<MessageLatency>(argv[2]);
        }
        else
        {
            runBenchmark(argv[2]);
        }
    }
    else
    {
        std::println(stderr, "Usage: {} LIVE <host> <port> <symbol> <engine-core> <renderer-core>\n"
                             "       {} BENCHMARK <itch-file> <core> [--latency]", argv[0], argv[0]);
        return 1;
    }
}
catch (const std::exception& e)
{
    std::println(stderr, "Engine stopped: {}", e.what());
    return 1;
}
