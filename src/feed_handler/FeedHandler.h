#pragma once

#include <thread>
#include <print>
#include <array>
#include <memory>

#include "../network/UdpReceiver.h"
#include "../protocol/moldudp64/MoldUDP64Decoder.h"
#include "../parser/Dispatch.h"
#include "../market_state/MarketState.h"
#include "../book_engine/BookEngine.h"

#include "configs/ItchConfigs.h"
#include "configs/MoldUDP64Constants.h"

using namespace std::chrono_literals;


template<typename Engine>
class FeedHandler
{
public:

    FeedHandler(const std::string& address, const std::uint16_t port, Engine& engine)
    :   receiver_ {address, port},
        engine_ { engine }
    { }

    void run(const std::stop_token& stopToken)
    {
        while (running_ && !stopToken.stop_requested())
        {
            if (auto packet = receiver_.receivePacket())
            {
                onDatagram(*packet);
            }
            else if ((packet.error() == ReceiverError::Timeout) || packet.error() == ReceiverError::Error)
            {
                running_ = false;
            }
            engine_.tryPublishSnapshot();
        }

        engine_.tryPublishSnapshot(true);
        printSummary();
    }

    void onDatagram(const itch::Bytes packet)
    {
        const auto decodedPacket = decodePacket(packet);

        if (!decodedPacket) { ++badPackets_; throw std::runtime_error("Bad packet detected!"); }

        if (decodedPacket->session != session_) { ++invalidSessionPackets_; return; }

        if (expectedSequenceNumber_ < decodedPacket->sequenceNumber)
        {
            const auto missedMessages = decodedPacket->sequenceNumber - expectedSequenceNumber_;
            expectedSequenceNumber_ = decodedPacket->sequenceNumber; // Skip ahead for now
            throw std::runtime_error(std::format("Packet drop detected, missing {} messages. Increase buffer size or slow payback speed!", missedMessages));
        }

        if (decodedPacket->packetType == PacketType::Heartbeat) { return; }
        if (decodedPacket->packetType == PacketType::EndOfSession) { running_ = false; return; }

        std::size_t readOffset {};
        while (readOffset + itch::configs::kItchMessageOffset <= decodedPacket->bytes.size())
        {
            const auto msgLength = convertBLEndian<itch::MessageLength>(decodedPacket->bytes.data() + readOffset);
            if (msgLength == 0) { break; }
            if (readOffset + itch::configs::kItchMessageOffset + msgLength > decodedPacket->bytes.size()) { break; }

            // Dispatch to engine for decoding, processing, publishing
            engine_.onMessage(decodedPacket->bytes.subspan(readOffset + itch::configs::kItchMessageOffset, msgLength));
            readOffset += itch::configs::kItchMessageOffset + msgLength;

            ++expectedSequenceNumber_;
        }
        processedBytes_ += readOffset;
    }

    void printSummary() const noexcept
    {
        std::println("Finished handling feed!");
        std::println("Total bytes processed - {}", formatBytes(processedBytes_));
        std::println("Total bad packets detected - {}", badPackets_);
        std::println("Total invalid session packets detected - {}", invalidSessionPackets_);
    }

    static std::string formatBytes(const std::size_t bytes)
    {
        std::string byteString = std::to_string(bytes);

        for (std::size_t i = byteString.length() - 3; i > 0; i -= 3)
        {
            byteString.insert(i, ",");
            if (i <= 3) { break; }
        }

        return byteString;
    }

private:
    UdpReceiver receiver_;
    Engine& engine_;
    std::uint64_t expectedSequenceNumber_ { 1 };
    std::array<char, moldudp64::constants::kMoldSessionIdSize> session_ {'H', 'e', 'l', 'l', 'o', 'T', 'h', 'e', 'r', 'e'};
    std::size_t badPackets_ {};
    std::size_t invalidSessionPackets_ {};
    std::size_t processedBytes_ {};
    bool running_ { true };
};