#pragma once

#include <print>
#include <thread>
#include <chrono>

#include "protocol/moldudp64/MoldUDP64Encoder.h"
#include "MessageGenerator.h"
#include "network/UdpSender.h"
#include "Pacer.h"
#include "data_source/filesource/FileSource.h"

using namespace std::chrono_literals;

class FeedSimulator
{

public:
    FeedSimulator(const std::filesystem::path& filePath, const std::string& address, std::uint16_t port, std::uint32_t playbackSpeed, std::uint64_t replayStartTime)
    :   fileSource_ { filePath },
        messageSource_ { fileSource_.bytes() },
        pacer_ { playbackSpeed, replayStartTime },
        udpSender_ { address, port }
    { }

    void run()
    {
        std::println("Starting message parsing...");
        std::this_thread::sleep_for(1s);

        while (const auto message = messageSource_.next())
        {
            auto timeNow = std::chrono::steady_clock::now();

            const auto wakeTime = pacer_.dueAt(message->timestamp, timeNow);
            if (wakeTime > timeNow)
            {
                if (!encoder_.empty())
                {
                    udpSender_.sendPacket(encoder_.finish());
                }

                while (timeNow + std::chrono::seconds(1) < wakeTime)
                {
                    std::this_thread::sleep_until(timeNow + std::chrono::seconds(1));
                    udpSender_.sendPacket(encoder_.heartBeat());
                    timeNow += std::chrono::seconds(1);
                }

                std::this_thread::sleep_until(wakeTime);
            }

            if (!encoder_.tryAddMessage(message->bytes))
            {
                udpSender_.sendPacket(encoder_.finish());
                if (!encoder_.tryAddMessage(message->bytes))
                    throw std::runtime_error("ITCH frame exceeds packet capacity");
            }
        }

        if (!encoder_.empty()) { udpSender_.sendPacket(encoder_.finish()); }

        const auto endSessionPacket = encoder_.endOfSession();
        udpSender_.sendPacket(endSessionPacket);
        std::println("Shutdown");
    }

private:
    FileSource fileSource_;
    MessageGenerator messageSource_;
    Pacer pacer_;
    UdpSender udpSender_;
    MoldUDP64Encoder encoder_;
};
