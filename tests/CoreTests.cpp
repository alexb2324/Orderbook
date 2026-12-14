#include <algorithm>
#include <stdexcept>
#include <string_view>

#include "feed_handler/FeedHandler.h"
#include "orderbook/MapOrderbook.h"
#include "orderbook/VectorOrderbook.h"
#include "protocol/moldudp64/MoldUDP64Encoder.h"
#include "replay/MessageGenerator.h"
#include "replay/Pacer.h"
#include "replay/TimeUtil.h"
#include "snapshot/SnapshotPublisher.h"

#define CHECK(expr) do { if (!(expr)) throw std::logic_error(#expr); } while (false)

void testMarket()
{
    Market market;
    market.add(1, 150, 100, market::Side::Buy, 1);
    market.add(2, 150, 200, market::Side::Buy, 1);
    market.add(3, 149, 50, market::Side::Buy, 1);
    const auto& book = market.orderbook(1);
    CHECK(book.bestBids().front().totalShares == 300);
    market.reduce(1, 40, 1);
    market.remove(2, 1);
    CHECK(book.bestBids().front().totalShares == 60);
    market.replace(1, 4, 148, 30, 1);
    CHECK(book.bestBids().front().price == 149);
    CHECK(market.liveOrders() == 2);
}

void rejects(auto operation)
{
    try { operation(); }
    catch (const std::runtime_error&) { return; }
    throw std::logic_error("Expected rejection");
}

void testInvalidOrders()
{
    Market market;
    market.add(1, 100, 50, market::Side::Sell, 65535);
    market.add(2, 101, 10, market::Side::Sell, 65535);
    rejects([&] { market.add(1, 99, 1, market::Side::Buy, 1); });
    rejects([&] { market.remove(3, 65535); });
    rejects([&] { market.reduce(1, 0, 65535); });
    rejects([&] { market.reduce(1, 51, 65535); });
    rejects([&] { market.reduce(1, 10, 12); });
    rejects([&] { market.replace(1, 2, 98, 20, 65535); });
    CHECK(market.liveOrders() == 2);
    CHECK(market.orderbook(65535).bestAsks().front().totalShares == 50);
}

void testBooks()
{
    MapOrderbook map;
    VectorOrderbook vector;
    for (auto side : {market::Side::Buy, market::Side::Sell})
    {
        for (auto price : {103, 107, 102, 103, 104, 109, 101})
        {
            map.addOrder(side, price, 100);
            vector.addOrder(side, price, 100);
            CHECK(std::ranges::equal(map.bestBids(), vector.bestBids()));
            CHECK(std::ranges::equal(map.bestAsks(), vector.bestAsks()));
        }
        for (auto price : {103, 109, 101, 104})
        {
            map.reduce(side, price, 100, true);
            vector.reduce(side, price, 100, true);
            CHECK(std::ranges::equal(map.bestBids(), vector.bestBids()));
            CHECK(std::ranges::equal(map.bestAsks(), vector.bestAsks()));
        }
    }
}

void testSnapshot()
{
    BookEngine engine;
    SnapshotPublisher publisher("ABC");
    std::array<std::byte, 39> directory {std::byte{'R'}, {}, std::byte{1}};
    std::memcpy(directory.data() + 11, "ABC     ", 8);
    engine.onMessage(directory);
    engine.onMessage(directory);
    CHECK(engine.marketState().stockDirectory().size() == 1);
    directory[11] = std::byte{'Z'};
    rejects([&] { engine.onMessage(directory); });
    std::array<std::byte, 36> add {std::byte{'A'}, {}, std::byte{1}};
    add[10] = std::byte{42};
    add[18] = std::byte{5};
    add[19] = std::byte{'B'};
    add[23] = std::byte{50};
    add[34] = std::byte{1};
    engine.onMessage(add);
    publisher.tryPublish(engine.marketState(), true);
    CHECK(publisher.load().bids[0].price == 256);
    CHECK(publisher.load().exchangeTime == 42);

    std::array<std::byte, 31> execution {std::byte{'E'}, {}, std::byte{1}};
    execution[18] = std::byte{5};
    execution[22] = std::byte{50};
    execution[30] = std::byte{7};
    engine.onMessage(execution);
    publisher.tryPublish(engine.marketState(), true);
    CHECK(publisher.load().bids[0].orderCount == 0);
    CHECK(publisher.load().recentTrades[0].price == 256);

    std::array<std::byte, 19> broken {std::byte{'B'}, {}, std::byte{1}};
    broken[18] = std::byte{7};
    engine.onMessage(broken);
    publisher.tryPublish(engine.marketState(), true);
    CHECK(engine.marketState().tradeBook().trades().front().broken);
    CHECK(publisher.load().recentTrades[0].shares == 0);
}

void testProtocol()
{
    std::array<std::byte, 14> frame {std::byte{}, std::byte{12}, std::byte{'S'}};
    frame[12] = std::byte{123};
    MessageGenerator source(frame);
    CHECK(source.next()->timestamp == 123);
    CHECK(!source.next());
    rejects([&] { ItchFrameReader(itch::Bytes(frame).first(1)).next(); });
    rejects([&] { ItchFrameReader(itch::Bytes(frame).first(13)).next(); });
    rejects([] { validateMessage({}); });
    rejects([] {
        std::array<std::byte, 2> empty {};
        ItchFrameReader(empty).next();
    });
    for (auto [type, size] : itch::configs::kMessageTypes)
    {
        std::vector<std::byte> payload(size);
        payload[0] = static_cast<std::byte>(type);
        if (type == 'C') payload[31] = std::byte{'Y'};
        validateMessage(payload);
        rejects([&] { validateMessage(itch::Bytes(payload).first(size - 1)); });
    }
    rejects([&] { validateMessage(frame); });
    rejects([&] { validateMessage(itch::Bytes(frame).subspan(2, 11)); });

    BookEngine engine;
    FeedHandler feed(engine);
    MoldUDP64Encoder encoder;
    CHECK(feed.onDatagram(encoder.heartBeat()));
    CHECK(encoder.tryAddMessage(frame));
    CHECK(encoder.tryAddMessage(frame));
    const auto packet = encoder.finish();
    auto bytes = std::vector<std::byte>(packet.begin(), packet.end());
    bytes[0] = std::byte{'?'};
    CHECK(feed.onDatagram(bytes));
    CHECK(feed.ignoredPackets() == 1);
    rejects([&] { feed.onDatagram(packet.first(19)); });
    CHECK(feed.onDatagram(packet));
    CHECK(engine.marketState().messageCount() == 2);
    rejects([&] { feed.onDatagram(packet); });
    CHECK(feed.onDatagram(encoder.heartBeat()));
    CHECK(!feed.onDatagram(encoder.endOfSession()));

    bytes[0] = packet[0];
    storeBigEndian<std::uint64_t>(bytes.data() + 10, 4);
    rejects([&] { feed.onDatagram(bytes); });
    storeBigEndian<std::uint64_t>(bytes.data() + 10, 3);
    for (auto count : {0, 65535, 1, 3})
    {
        storeBigEndian<std::uint16_t>(bytes.data() + 18, count);
        rejects([&] { feed.onDatagram(bytes); });
    }
}

void testReplay()
{
    using namespace std::chrono_literals;
    CHECK(parseTimeOfDay("12:34") == 45'240'000'000'000ull);
    for (auto text : {"", "24:00", "01:60", "12a00", "xx:00"}) CHECK(!parseTimeOfDay(text));
    const auto now = std::chrono::steady_clock::now();
    Pacer normal(2, 0);
    CHECK(normal.dueAt(100, now) == now);
    CHECK(normal.dueAt(200, now) == now + 50ns);
    Pacer fast(2, 1100);
    CHECK(fast.dueAt(100, now) == now);
    CHECK(fast.dueAt(1200, now) == now + 51ns);

    const auto cutoff = *parseTimeOfDay("16:05");
    Pacer session(10, cutoff - 2'000'000'000);
    CHECK(session.dueAt(cutoff - 3'000'000'000, now) == now);
    CHECK(session.dueAt(cutoff - 1'000'000'000, now) == now + 101ms);
    CHECK(session.dueAt(cutoff, now) == now + 201ms);
    CHECK(session.dueAt(cutoff + 1'000'000'000, now) == now + 202ms);

    Pacer late(2, 0);
    CHECK(late.dueAt(cutoff + 100, now) == now);
    CHECK(late.dueAt(cutoff + 1100, now) == now + 1ns);
}

void testTrades()
{
    Tradebook tape;
    CHECK(tape.findTrade(1) == nullptr);
    tape.recordTrade({.matchNumber = 30});
    tape.recordTrade({.matchNumber = 100});
    tape.recordTrade({.matchNumber = 120});
    CHECK(tape.findTrade(30) == &tape.trades().front());
    CHECK(tape.findTrade(100) == &tape.trades()[1]);
    CHECK(tape.findTrade(120) == &tape.trades().back());
    CHECK(tape.findTrade(121) == nullptr);
    rejects([&] { tape.recordTrade({.matchNumber = 99}); });
    CHECK(tape.findTrade(44) == nullptr);
}

int main(int argc, char** argv)
{
    if (argc != 2) return 1;
    const std::string_view name = argv[1];
    if (name == "Market") testMarket();
    else if (name == "InvalidOrders") testInvalidOrders();
    else if (name == "Books") testBooks();
    else if (name == "Snapshot") testSnapshot();
    else if (name == "Protocol") testProtocol();
    else if (name == "Replay") testReplay();
    else if (name == "Trades") testTrades();
    else return 1;
}
