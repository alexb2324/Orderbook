#pragma once

#include <format>
#include <stdexcept>
#include <vector>
#include <absl/container/flat_hash_map.h>

#include "configs/MarketConfigs.h"
#include "orderbook/Order.h"
#include "orderbook/Orderbook.h"

class Market
{
    using Orders = absl::flat_hash_map<market::OrderId, Order>;

public:
    Market() : books_(market::configs::kStockDirectoryMaxSize)
    {
        orderTable_.reserve(market::configs::kOrderTableReserveDailyOrderCount);
    }

    void registerStock(itch::StockLocate locate) { books_[locate].reserveLevels(); }

    void add(market::OrderId id, market::Price price, market::Quantity quantity, market::Side side, itch::StockLocate locate)
    {
        if (!quantity || (side != market::Side::Buy && side != market::Side::Sell)) [[unlikely]]
        {
            throw std::runtime_error("Invalid add quantity or side");
        }

        if (!orderTable_.try_emplace(id, quantity, price, side, locate).second) [[unlikely]]
        {
            throw std::runtime_error(std::format("Duplicate order {}", id));
        }
        books_[locate].addOrder(side, price, quantity);
    }

    Order reduce(market::OrderId id, market::Quantity quantity, itch::StockLocate locate)
    {
        const auto it = find(id, locate);

        if (!quantity || quantity > it->second.quantity) [[unlikely]]
        {
            throw std::runtime_error(std::format("Invalid reduction of {} for order {}", quantity, id));
        }
        return reduceOrder(it, quantity);
    }

    void remove(market::OrderId id, itch::StockLocate locate)
    {
        const auto it = find(id, locate);
        reduceOrder(it, it->second.quantity);
    }

    void replace(market::OrderId oldId, market::OrderId newId, market::Price price, market::Quantity quantity, itch::StockLocate locate)
    {
        const auto it = find(oldId, locate);

        if (!quantity || orderTable_.contains(newId)) [[unlikely]]
        {
            throw std::runtime_error(std::format("Invalid replacement {} -> {}", oldId, newId));
        }

        // Insertion may rehash the table. Finish using the old iterator first.
        const auto old = reduceOrder(it, it->second.quantity);
        add(newId, price, quantity, old.side, locate);
    }

    [[nodiscard]] const Orderbook& orderbook(itch::StockLocate locate) const { return books_[locate]; }
    [[nodiscard]] std::size_t liveOrders() const noexcept { return orderTable_.size(); }

private:
    Orders::iterator find(market::OrderId id, itch::StockLocate locate)
    {
        const auto it = orderTable_.find(id);

        if (it == orderTable_.end() || it->second.stockLocate != locate) [[unlikely]]
        {
            throw std::runtime_error(std::format("Unknown order {} for stock {}", id, locate));
        }
        return it;
    }

    Order reduceOrder(Orders::iterator it, market::Quantity quantity)
    {
        const Order order = it->second;
        it->second.quantity -= quantity;
        const bool orderRemoved = it->second.quantity == 0;

        books_[order.stockLocate].reduce(
            order.side,
            order.price,
            quantity,
            orderRemoved
        );

        if (orderRemoved)
        {
            orderTable_.erase(it);
        }

        return order;
    }

    Orders orderTable_;
    std::vector<Orderbook> books_;
};
