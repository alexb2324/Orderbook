#pragma once

#include <memory>
#include "parser/Dispatch.h"

class BookEngine
{
public:
    void onMessage(itch::Bytes message) { dispatch(message, *state_); }
    [[nodiscard]] const MarketState& marketState() const noexcept { return *state_; }

private:
    std::unique_ptr<MarketState> state_ = std::make_unique<MarketState>();
};
