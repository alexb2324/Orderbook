#pragma once

#include "ItchFrameReader.h"
#include "market_state/MarketState.h"

inline void dispatch(itch::Bytes message, MarketState& state)
{
    validateMessage(message);
    switch (static_cast<MessageType>(message[0]))
    {
        case MessageType::StockDirectoryMessage:
            state.onStockDirectory(decodeStockDirectoryMessage(message));
            break;
        case MessageType::AddOrderMessage:
            state.onAddOrder(decodeAddOrderMessage(message));
            break;
        case MessageType::AddOrderMPIDMessage:
            state.onAddOrderMPID(decodeAddOrderMPIDMessage(message));
            break;
        case MessageType::OrderExecutedMessage:
            state.onOrderExecuted(decodeOrderExecutedMessage(message));
            break;
        case MessageType::OrderExecutedWithPriceMessage:
            state.onOrderExecutedWithPrice(decodeOrderExecutedWithPriceMessage(message));
            break;
        case MessageType::OrderCancelMessage:
            state.onOrderCancelled(decodeOrderCancelMessage(message));
            break;
        case MessageType::OrderDeleteMessage:
            state.onOrderDelete(decodeOrderDeleteMessage(message));
            break;
        case MessageType::OrderReplaceMessage:
            state.onOrderReplace(decodeOrderReplaceMessage(message));
            break;
        case MessageType::TradeMessage:
            state.onTrade(decodeTradeMessage(message));
            break;
        case MessageType::CrossTradeMessage:
            state.onCrossTrade(decodeCrossTradeMessage(message));
            break;
        case MessageType::BrokenTradeMessage:
            state.onBrokenTrade(decodeBrokenTradeMessage(message));
            break;
        default:
            // Recognised administrative messages only advance exchange time.
            break;
    }
    state.noteMessage(convertBLEndian48(message.data() + 5));
}
