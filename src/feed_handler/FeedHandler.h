#pragma once

#include "book_engine/BookEngine.h"
#include "protocol/moldudp64/MoldUDP64Decoder.h"

class FeedHandler
{
public:
    explicit FeedHandler(BookEngine& engine)
    : engine_ { engine }
    { }

    // False signals an orderly end of session. Any protocol error is fatal.
    bool onDatagram(itch::Bytes datagram)
    {
        const auto packet = decodePacket(datagram);
        if (!packet) throw std::runtime_error("Malformed MoldUDP64 header");
        if (packet->session != moldudp64::constants::kSessionId)
        {
            ++ignored_;
            return true;
        }
        if (packet->sequenceNumber != expected_)
            throw std::runtime_error(std::format("Sequence error: expected {}, received {}",
                                                 expected_, packet->sequenceNumber));
        if (packet->packetType == PacketType::Heartbeat) return true;
        if (packet->packetType == PacketType::EndOfSession) return false;

        ItchFrameReader reader(packet->bytes);
        for (std::size_t i = 0; i < packet->messageCount; ++i)
        {
            if (reader.empty()) throw std::runtime_error("Missing MoldUDP64 messages");
            engine_.onMessage(reader.next().payload());
        }
        if (!reader.empty()) throw std::runtime_error("Trailing MoldUDP64 data");
        expected_ += packet->messageCount;
        return true;
    }

    [[nodiscard]] std::size_t ignoredPackets() const noexcept { return ignored_; }

private:
    BookEngine& engine_;
    std::uint64_t expected_ = 1;
    std::size_t ignored_ = 0;
};
