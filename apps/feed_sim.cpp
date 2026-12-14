#include <print>
#include "Arguments.h"
#include "replay/FeedSimulator.h"
#include "replay/TimeUtil.h"

int main(int argc, char** argv)
try
{
    if (argc != 5 && argc != 6)
    {
        std::println(stderr, "Usage: {} <itch-file> <host> <port> <speed> [HH:MM]", argv[0]);
        return 1;
    }

    const auto start = parseTimeOfDay(argc == 6 ? argv[5] : "00:00");
    if (!start) { throw std::invalid_argument("Expected start time HH:MM"); }

    FeedSimulator simulation(argv[1], argv[2], textToNumber<std::uint16_t>(argv[3], "port"),
                             textToNumber<std::uint32_t>(argv[4], "speed"), *start);
    simulation.run();
}
catch (const std::exception& e)
{
    std::println(stderr, "Replay stopped: {}", e.what());
    return 1;
}
