# Nasdaq ITCH order book engine

A C++23 market data engine that reconstructs the visible order book for every symbol in a Nasdaq TotalView-ITCH 5.0 session. It tracks individual orders, aggregates shares and order counts by price, and records executions and reported trades.

| Mode | What it does |
| --- | --- |
| [Benchmarking](#benchmarking) | Processes the full file on one CPU thread. The vector implementation reached a median **14.92 million messages/s**. |
| [Live replay](#live-replay) | Replays the same session over UDP and displays a selected symbol’s order book and recent trades. |

[How it works](#how-it-works) · [Build and test](#build-and-test) · [Download the dataset](#full-day-dataset) · [UDP tuning](#udp-tuning)

## How it works

```text
Historical ITCH file
  ├─ BENCHMARK ── memory-mapped frames ───────────────────────┐
  └─ FeedReplay ── exchange clock ── MoldUDP64 over UDP       │
                                       │                     │
                         LIVE ── sequence checks             │
                                       └──────────┬──────────┘
                                              BookEngine
                                                  │
                                      ITCH decode and dispatch
                                                  │
                                             MarketState
                                      ┌───────────┼───────────┐
                               symbol directory   │       trade tape
                                           order ID table
                                           per-symbol books
                                                  │
                                    LIVE ── snapshot ── terminal
```

- **[FeedReplay](apps/feed_sim.cpp)** reads a historical session, groups length-prefixed messages into [MoldUDP64](https://www.nasdaqtrader.com/content/technicalsupport/specifications/dataproducts/moldudp64.pdf) datagrams and sends them over IPv4 UDP. It emits heartbeats during idle periods and an end-of-session packet at EOF.
- **[OrderbookEngine](apps/engine.cpp)** accepts the replay in `LIVE` mode or processes a file directly in `BENCHMARK` mode. The same [BookEngine](src/book_engine/BookEngine.h) handles both paths. The symbol argument only selects the display.
- **[Market](src/market_state/Market.h)** indexes active orders by reference number in an Abseil flat hash map. The stock locate indexes a per-symbol book. Executing 40 shares of a 100-share order removes 40 shares from the level. Its order count falls only when the remaining 60 shares leave the book.
- **[MarketState](src/market_state/MarketState.cpp)** applies adds, cancellations, deletions, replacements and executions. It records printable executions, trade reports and crosses, and flags broken trades by match number.

### C++ design choices

| Decision | Implementation |
| --- | --- |
| Avoid copying each input message | [RAII file mapping](src/data_source/filesource/FileSource.h) and [`std::span<const std::byte>` frames](src/parser/ItchFrameReader.h) keep byte views tied to the input buffer. |
| Validate before reading fixed offsets | A [`constexpr` length table](include/configs/ItchConfigs.h) checks the message type and size. [Decoders](src/parser/Decode.h) use `memcpy` and `std::byteswap` for big-endian fields. |
| Keep best prices easy to access | [Sorted vectors](src/orderbook/VectorOrderbook.h) store the best levels at the back and expose reverse views. The [map alternative](src/orderbook/MapOrderbook.h) orders keys by side. CMake selects the type at compile time. |
| Separate rendering from book updates | One thread owns market state. The [publisher](src/snapshot/SnapshotPublisher.h) builds a snapshot and uses `std::try_to_lock`. A busy renderer can cost a display update. The engine still processes every feed event in sequence. A `std::jthread` renders the copied data. |
| Measure without always paying for timing | [`if constexpr`](benchmarks/BenchmarkRunner.h) compiles the per-message timestamp reads and histogram updates out of throughput runs. |

## Build and test

Use **Linux on x86-64**, CMake 3.31.6 or newer, Git, a build tool such as Make, and a C++23 compiler and standard library with `<print>`. The reference build used GCC 15.2. The project uses Linux socket APIs, thread affinity and x86 timestamp counters. Abseil is a Git submodule.

```bash
git clone --recurse-submodules https://github.com/alexb2324/TradingSystem.git
cd TradingSystem
cmake -S . -B build-vector -DCMAKE_BUILD_TYPE=Release -DORDERBOOK_TYPE=VECTOR
cmake --build build-vector -j4
ctest --test-dir build-vector --output-on-failure
```

For an existing checkout, run `git submodule update --init --recursive` before configuring. The [seven test suites](tests/CoreTests.cpp) use synthetic data and cover order lifecycle, invalid updates, map/vector equivalence, snapshots, packet validation, replay timing and trade lookup.

**CLion users** can substitute the selected profile directory, such as `cmake-build-relwithdebinfo`, for `build-vector` in both the build and run commands. Each directory has its own binaries.

## Full-day dataset

Both modes use the same historical file. Run these commands from the repository root.

The reference input is the January 30, 2019 session from [Nasdaq's historical ITCH directory](https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/). The archive is about 4.76 GB and expands to 11,245,883,092 bytes. Allow space for both files. The engine expects the **uncompressed binary** with two-byte big-endian message lengths.

```bash
mkdir -p res
curl -fL 'https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/01302019.NASDAQ_ITCH50.gz' \
  -o res/01302019.NASDAQ_ITCH50.gz
gzip -dk res/01302019.NASDAQ_ITCH50.gz
wc -c res/01302019.NASDAQ_ITCH50
```

Check the logical CPUs available to your process with `taskset -pc $$`. Replace CPU IDs `1` and `2` in the examples if needed.

## Benchmarking

`BENCHMARK` reads the memory-mapped file as fast as possible. It runs in one terminal and requires no UDP setup. The final integer selects the processing CPU.

### Throughput

```bash
./build-vector/OrderbookEngine BENCHMARK res/01302019.NASDAQ_ITCH50 1
```

The engine reports elapsed time, messages per second, MB/s and average time per message. For the reference session, expect **368,366,634 messages, zero live orders and 9,592,913 recorded trades**.

### Per-message latency

```bash
./build-vector/OrderbookEngine BENCHMARK res/01302019.NASDAQ_ITCH50 1 --latency
```

This run reports overall and per-message-type latency percentiles. Timing each message adds overhead, so use the first command for throughput comparisons.

### Performance

The sorted vector processed **368,366,634 messages in 24.691 seconds** (14.92 million messages/s) on an AMD Ryzen 7 7800X3D. Its median throughput was **48% higher** than the `std::map` implementation on the same January 30, 2019 session.

![Median throughput and p99 dispatch latency for vector and map order books](benchmarks/reference/comparison.svg)

These are single-threaded, in-process measurements. Throughput is the median of three full-file runs per build, including framing, decoding and state updates. A separate instrumented run measures dispatch latency. Both paths exclude UDP and terminal rendering.

[Benchmark report, per-message latency and raw runs](benchmarks/README.md) · [Reproduce the comparison](benchmarks/README.md#reproduce-the-comparison)

## Live replay

`LIVE` receives UDP packets from `FeedReplay`. Check [UDP tuning](#udp-tuning) before starting. Open two terminals in the repository root and start the sender within **10 seconds** of the receiver starting to listen.

### Terminal 1 · Start the receiver

```bash
./build-vector/OrderbookEngine LIVE 127.0.0.1 6969 AAPL 1 2
```

The engine binds to `127.0.0.1:6969`, processes the full market on CPU 1 and renders `AAPL` on CPU 2.

The terminal shows up to ten levels on each side and ten recent unbroken trades for the selected symbol. To bound snapshot work, it searches only the last 50,000 trade records across all symbols. A quiet symbol may show fewer trades or a zero last price.

### Terminal 2 · Start the sender

```bash
./build-vector/FeedReplay res/01302019.NASDAQ_ITCH50 127.0.0.1 6969 10 09:30
```

The [pacer](src/replay/Pacer.h) uses timestamps in exchange time. This example replays the pre-open at 1000× to build the book, switches to 10× from 09:30 until 16:05, then returns to 1000×. The middle interval alone takes 39 minutes 30 seconds at that speed. Omitting the start time applies the requested speed from the first message until 16:05.

### UDP tuning

Fast-forward can deliver a large burst before the receiver drains its queue. The [receiver](src/network/UdpReceiver.h) requests **32 MiB** via `SO_RCVBUF`. Linux caps the request at `net.core.rmem_max` and [doubles the reported value for bookkeeping](https://man7.org/linux/man-pages/man7/socket.7.html). A 4 MiB cap therefore appears as 8 MiB at startup.

```bash
sysctl net.core.rmem_max
# Optional, only if the current cap is lower and you administer this host
sudo sysctl -w net.core.rmem_max=33554432
```

This changes the system-wide ceiling until reset or reboot. Record the previous value first. Restart the receiver after changing it. A successful 32 MiB request normally prints `Actual socket receive buffer: 67108864 bytes`. The offline benchmark needs no socket tuning.

If the engine reports a sequence gap, compare `nstat -az UdpRcvbufErrors` before and after a run. This counter is host-wide. A rising value suggests receive queue overflow. Try separate physical cores, a Release build and a lower playback speed during the regular session. The 1000× sections remain fixed. Larger buffers absorb bursts but cannot compensate for a sustained processing deficit.

## Scope and limits

- This is a historical market data reconstruction project. It does not submit orders, match incoming orders or simulate fills.
- The receiver expects the simulator's session ID and sequence numbers starting at one. It ignores foreign sessions and stops on missing, duplicate or out-of-order messages. Restart both processes from the beginning after a gap. There is no retransmission or snapshot recovery.
- The [dispatcher](src/parser/Dispatch.h) validates recognised [ITCH 5.0](https://www.nasdaqtrader.com/content/technicalsupport/specifications/dataproducts/NQTVITCHSpecification.pdf) messages. Administrative messages outside the implemented handlers advance the timestamp and count only.
- The [trade tape](src/tradebook/Tradebook.h) assumes nondecreasing match numbers and rejects a decrease. The engine keeps the session's trades in memory. Full-file benchmarks also prepopulate the file mapping, so memory pressure can affect results.
