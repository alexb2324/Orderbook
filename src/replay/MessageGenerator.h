#pragma once

#include <optional>
#include "parser/ItchFrameReader.h"

struct SourceMessage
{
    itch::Bytes bytes;
    itch::Timestamp timestamp;
};

class MessageGenerator
{
public:
    explicit MessageGenerator(itch::Bytes data)
    : reader_ { data }
    { }

    std::optional<SourceMessage> next()
    {
        if (reader_.empty()) return std::nullopt;
        const auto frame = reader_.next();
        validateMessage(frame.payload());
        return SourceMessage {frame.bytes, convertBLEndian48(frame.payload().data() + 5)};
    }

private:
    ItchFrameReader reader_;
};
