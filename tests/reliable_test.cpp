// Self-test of src/dll/reliable.hpp, no game or Python needed: run build/Release/reliable_test.exe (exit 0 = PASS).
// A sender and a receiver over a simulated link: loss, duplicates and reordering both ways; the confirmations ride
// on a "pose" sent every 16 ms, as in avatar_link.cpp. The receiver hands messages over through an Orderer, as
// avatar_link.cpp does.
#include <algorithm>
#include <cstdio>
#include <random>
#include <vector>

#include "../src/dll/reliable.hpp"

using namespace kh2coop::reliable;

namespace {

constexpr std::uint32_t kRate = 48000;  // avatar_link.cpp's resend budget (TODO 1.351)
constexpr std::uint32_t kOwnRate = 16000;  // and its share for messages with their own give-up
constexpr std::int32_t kBurst = 4096, kDebt = 8192;

int g_failures = 0;
void Check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_failures;
}

struct Wire {  // one direction: packets due at a time; lost, doubled, delayed at random
    struct Packet {
        std::uint32_t due;
        std::vector<char> bytes;
    };
    std::vector<Packet> inFlight;
    std::mt19937 rng;
    int lossPct, dupPct, minMs, maxMs;
    bool down = false;
    std::uint32_t downUntil = 0;  // a stall: nothing gets through before this time
    Wire(unsigned seed, int loss, int dup, int lo, int hi) : rng(seed), lossPct(loss), dupPct(dup), minMs(lo), maxMs(hi) {}
    void Send(std::uint32_t now, const void* data, int len) {
        if (down || static_cast<std::int32_t>(now - downUntil) < 0) return;
        int copies = static_cast<int>(rng() % 100) < dupPct ? 2 : 1;
        for (int i = 0; i < copies; ++i) {
            if (static_cast<int>(rng() % 100) < lossPct) continue;
            std::uint32_t delay = minMs + rng() % (maxMs - minMs + 1);
            const char* p = static_cast<const char*>(data);
            inFlight.push_back({now + delay, std::vector<char>(p, p + len)});
        }
    }
    template <typename F>
    void Deliver(std::uint32_t now, F f) {
        for (std::size_t i = 0; i < inFlight.size();) {
            if (static_cast<std::int32_t>(now - inFlight[i].due) >= 0) {
                f(inFlight[i].bytes);
                inFlight[i] = inFlight.back();
                inFlight.pop_back();
            } else {
                ++i;
            }
        }
    }
};

struct Message {  // what the wrapper packet carries
    std::uint32_t epoch, seq, oldest, prev;
    std::uint32_t id;  // the test's payload: a message number
};

Sender g_sender;  // big (the slots): kept out of the stack
Orderer g_orderer;
std::vector<std::uint32_t> g_delays;   // each message's push to its first hand-over, ms (Run adds them)
std::vector<std::uint64_t> g_perSec;   // bytes the sender put on the wire in each second of the last Run

// Pushes `count` messages of `size` bytes (every bigEvery-th one 1000 B instead) over a link with these settings;
// returns how many times each id arrived. stream: as Sender::Push; order: every id in the order it was handed over.
std::uint32_t g_pressesIn = 0;            // Run's RC-press-like messages handed over (pressEvery)
std::vector<std::uint32_t> g_pressDelays;  // and each one's push to hand-over, ms

// pressEvery: also a 40 B message with a 1 s give-up on no stream every pressEvery frames (an RC press, a motion batch).
std::vector<int> Run(Sender& s, Receiver& r, Wire& out, Wire& back, int count, std::uint32_t& now,
                     std::uint32_t untilMs, std::uint32_t idBase = 0, int stream = 0,
                     std::vector<std::uint32_t>* order = nullptr, int size = 4, int bigEvery = 0, int pressEvery = 0) {
    std::vector<int> seen(count, 0);
    std::vector<std::uint32_t> pushAt(count, 0);
    int pushed = 0, frame = 0;
    std::mt19937 rng(7);
    std::uint32_t start = now;
    g_perSec.assign((untilMs - now) / 1000 + 1, 0);
    auto take = [&](std::uint32_t id) {
        if (id >= 0x80000000u) {
            ++g_pressesIn;
            g_pressDelays.push_back(now - (start + (id - 0x80000000u) * 16));
            return;
        }
        if (id >= idBase && id - idBase < static_cast<std::uint32_t>(count) && !seen[id - idBase]++)
            g_delays.push_back(now - pushAt[id - idBase]);
        if (order) order->push_back(id);
    };
    for (; now < untilMs; now += 16, ++frame) {
        if (pressEvery && frame % pressEvery == 0 && pushed < count) {
            char press[40] = {};
            std::uint32_t id = 0x80000000u + static_cast<std::uint32_t>(frame);
            std::memcpy(press, &id, sizeof(id));
            s.Push(press, sizeof(press), 1000, 0);
        }
        // a few messages a frame at random, as game events come
        while (pushed < count && rng() % 3 == 0) {
            char buf[kMaxPayload] = {};
            std::uint32_t id = idBase + pushed;
            std::memcpy(buf, &id, sizeof(id));
            if (!s.Push(buf, bigEvery && pushed % bigEvery == 0 ? 1000 : size, 0, stream)) break;
            pushAt[pushed++] = now;
        }
        s.Pump(now, 50, 10000, [&](std::uint32_t seq, std::uint32_t prev, const char* data, int len) {
            Message m {s.Epoch(), seq, s.Oldest(), prev, 0};
            std::memcpy(&m.id, data, sizeof(m.id));
            out.Send(now, &m, sizeof(m));
            g_perSec[(now - start) / 1000] += static_cast<std::uint64_t>(len);
        });
        out.Deliver(now, [&](const std::vector<char>& b) {
            Message m;
            std::memcpy(&m, b.data(), sizeof(m));
            if (r.Accept(m.epoch, m.seq, m.oldest) && g_orderer.Offer(r, m.seq, m.prev, &m.id, sizeof(m.id), now))
                take(m.id);
        });
        char kept[kMaxPayload];
        while (g_orderer.Next(r, now, 10000, kept) > 0) {
            std::uint32_t id;
            std::memcpy(&id, kept, sizeof(id));
            take(id);
        }
        Ack a = r.Current();  // the pose every frame
        back.Send(now, &a, sizeof(a));
        back.Deliver(now, [&](const std::vector<char>& b) {
            Ack got;
            std::memcpy(&got, b.data(), sizeof(got));
            s.OnAck(got);
        });
    }
    return seen;
}

bool AllOnce(const std::vector<int>& seen) {
    for (int n : seen)
        if (n != 1) return false;
    return true;
}

bool Rising(const std::vector<std::uint32_t>& order) {
    for (std::size_t i = 1; i < order.size(); ++i)
        if (order[i] <= order[i - 1]) return false;
    return true;
}

// One message straight to the receiver side, as avatar_link.cpp's DrainReceive: true = handed over now.
bool Arrive(Receiver& r, const Message& m, std::uint32_t now) {
    return r.Accept(m.epoch, m.seq, m.oldest) && g_orderer.Offer(r, m.seq, m.prev, &m.id, sizeof(m.id), now);
}
struct Delays {
    std::uint32_t mean = 0, p99 = 0, max = 0;
};
Delays Measure() {
    Delays d;
    if (g_delays.empty()) return d;
    std::vector<std::uint32_t> v = g_delays;
    std::sort(v.begin(), v.end());
    std::uint64_t sum = 0;
    for (std::uint32_t x : v) sum += x;
    d.mean = static_cast<std::uint32_t>(sum / v.size());
    d.p99 = v[v.size() * 99 / 100];
    d.max = v.back();
    return d;
}
std::uint64_t PeakPerSec() {
    std::uint64_t most = 0;
    for (std::uint64_t b : g_perSec) most = b > most ? b : most;
    return most;
}

// A full window of `size`-byte messages and no confirmation (the other game stalled): the bytes a second the resends
// take, over the last 2 of 3 s (TODO 1.351).
std::uint64_t Unconfirmed(std::uint32_t rate, int size) {
    g_sender.Budget(rate, kBurst, kDebt, rate ? kOwnRate : 0);
    g_sender.Start(0xA000u + static_cast<std::uint32_t>(size));
    char buf[kMaxPayload] = {};
    for (int i = 0; i < kWindow; ++i) g_sender.Push(buf, size);
    std::uint64_t bytes = 0;
    for (std::uint32_t t = 0; t < 3000; t += 16)
        g_sender.Pump(t, 50, 10000, [&](std::uint32_t, std::uint32_t, const char*, int len) {
            if (t >= 1000) bytes += static_cast<std::uint64_t>(len);
        });
    return bytes / 2;
}

std::vector<std::uint32_t> Drain(Receiver& r, std::uint32_t now, std::uint32_t capMs = 10000) {
    std::vector<std::uint32_t> out;
    char kept[kMaxPayload];
    while (g_orderer.Next(r, now, capMs, kept) == sizeof(std::uint32_t)) {
        std::uint32_t id;
        std::memcpy(&id, kept, sizeof(id));
        out.push_back(id);
    }
    return out;
}

}  // namespace

int main() {
    std::uint32_t now = 0;
    {
        Receiver r;
        g_sender.Start(0x1234);
        Wire out(1, 30, 5, 20, 220), back(2, 30, 5, 20, 220);
        auto seen = Run(g_sender, r, out, back, 3000, now, 200000);
        Check(AllOnce(seen), "30% loss, 5% doubled, 20-220 ms each way: every message arrives exactly once");
        Check(g_sender.InFlight() == 0, "every message confirmed at the end");
        Check(g_sender.givenUp == 0, "nothing given up");
        std::printf("      sent %u, resent %u, confirmed %u, refused (window full) %u\n", g_sender.sent,
                    g_sender.resent, g_sender.confirmed, g_sender.refused);

        // the other game's link goes away for 15 s: its messages are given up, then the stream carries on
        Wire deadOut(3, 0, 0, 20, 40), deadBack(4, 0, 0, 20, 40);
        deadOut.down = deadBack.down = true;
        std::uint32_t before = g_sender.givenUp;
        Run(g_sender, r, deadOut, deadBack, 20, now, now + 15000, 100000);
        Check(g_sender.givenUp > before, "messages unconfirmed for 10 s are given up");
        Wire out2(5, 30, 5, 20, 220), back2(6, 30, 5, 20, 220);
        auto after = Run(g_sender, r, out2, back2, 500, now, now + 60000, 200000);
        Check(AllOnce(after), "after the outage, new messages still arrive exactly once (the receiver skips the given-up ones)");
    }
    {
        // the sender's game restarts: a new epoch, numbers from 1 again
        Receiver r;
        g_sender.Start(0x1111);
        Wire out(7, 10, 0, 10, 50), back(8, 10, 0, 10, 50);
        Run(g_sender, r, out, back, 200, now, now + 20000);
        g_sender.Start(0x2222);
        Wire out2(9, 10, 0, 10, 50), back2(10, 10, 0, 10, 50);
        auto seen = Run(g_sender, r, out2, back2, 200, now, now + 20000, 300000);
        Check(AllOnce(seen), "after the sender restarts (new epoch), its new messages arrive exactly once");
        Ack stale {0x1111, 500, 0};
        int inFlight = g_sender.InFlight();
        std::uint32_t id = 1;
        g_sender.Push(&id, sizeof(id));
        g_sender.OnAck(stale);
        Check(g_sender.InFlight() == inFlight + 1, "a confirmation for the old run confirms nothing");
    }
    {
        // a message with its own give-up time (an RC press: wrong late) goes alone; the next keeps the default
        g_sender.Start(0x3333);
        std::uint32_t id = 7, before = g_sender.givenUp;
        g_sender.Push(&id, sizeof(id), 100);
        g_sender.Push(&id, sizeof(id));
        for (std::uint32_t t = 0; t <= 208; t += 16)
            g_sender.Pump(t, 50, 10000, [](std::uint32_t, std::uint32_t, const char*, int) {});
        Check(g_sender.givenUp == before + 1 && g_sender.InFlight() == 1, "a message's own give-up time drops it alone");
    }
    {
        // an ordered stream under the same loss: each message once, in push order, though they arrive in any order
        Receiver r;
        g_sender.Start(0x5555);
        Wire out(11, 30, 5, 20, 220), back(12, 30, 5, 20, 220);
        std::vector<std::uint32_t> order;
        std::uint32_t keptBefore = g_orderer.kept;
        auto seen = Run(g_sender, r, out, back, 2000, now, now + 150000, 0, 1, &order);
        Check(AllOnce(seen) && Rising(order), "an ordered stream at 30% loss: every message once, in push order");
        Check(g_orderer.Count() == 0 && g_orderer.overCap == 0, "nothing left kept, nothing let go by the cap");
        std::printf("      kept back for order %u of 2000\n", g_orderer.kept - keptBefore);
    }
    {
        // A (give-up 100 ms) lost, B and C after it on the same stream: kept until the sender's give-up of A reaches
        // the receiver; a message on another stream or on none never waits for them
        Receiver r;
        g_sender.Start(0x6666);
        std::uint32_t ids[] = {1, 2, 3, 4, 5};
        g_sender.Push(&ids[0], 4, 100, 1);
        g_sender.Push(&ids[1], 4, 0, 1);
        g_sender.Push(&ids[2], 4, 0, 1);
        std::vector<Message> wire;
        auto pump = [&](std::uint32_t t) {
            wire.clear();
            g_sender.Pump(t, 50, 10000, [&](std::uint32_t seq, std::uint32_t prev, const char* data, int) {
                Message m {g_sender.Epoch(), seq, g_sender.Oldest(), prev, 0};
                std::memcpy(&m.id, data, 4);
                wire.push_back(m);
            });
        };
        pump(0);
        bool c = Arrive(r, wire[2], 10), b = Arrive(r, wire[1], 20);
        Check(!c && !b && Drain(r, 30).empty(), "B and C kept while A is missing");
        g_sender.Push(&ids[3], 4, 0, 2);
        g_sender.Push(&ids[4], 4, 0, 0);
        pump(40);  // only the two new ones: A, B and C aren't due again yet
        Check(wire.size() == 2 && Arrive(r, wire[0], 50) && Arrive(r, wire[1], 50),
              "messages on another stream and on none: at once");
        pump(120);  // A given up; Advance moves oldest after this Pump
        pump(180);
        Check(!Arrive(r, wire[0], 190), "B again is a duplicate");  // but it carries oldest past A
        auto got = Drain(r, 190);
        Check(got.size() == 2 && got[0] == 2 && got[1] == 3, "A given up: B then C handed over");

        // the receiver never hears the missing one was given up (nothing came after it): the cap lets the next go
        g_sender.Start(0x7777);
        g_sender.Push(&ids[0], 4, 0, 1);
        g_sender.Push(&ids[1], 4, 0, 1);
        pump(0);
        std::uint32_t capped = g_orderer.overCap;
        Check(!Arrive(r, wire[1], 1000) && Drain(r, 1000 + 1999, 2000).empty(), "kept under the cap");
        got = Drain(r, 1000 + 2000, 2000);
        Check(got.size() == 1 && got[0] == 2 && g_orderer.overCap == capped + 1, "let go at the cap");

        g_sender.Start(0x8888);
        g_sender.Push(&ids[0], 4, 0, 1);
        g_sender.Push(&ids[1], 4, 0, 1);
        pump(0);
        Arrive(r, wire[1], 0);
        g_sender.Start(0x9999);
        g_sender.Push(&ids[2], 4, 0, 1);
        pump(10);
        Check(Arrive(r, wire[0], 20) && Drain(r, 20000).empty(),
              "a new run of the sender drops what was kept for its old one");
    }
    {
        // TODO 1.351, the resend budget. Each case runs without it (today's 50 ms for all) and with it.
        std::uint64_t bigOld = Unconfirmed(0, 1200), bigNew = Unconfirmed(kRate, 1200);
        std::printf("      128 x 1200 B unconfirmed: resends %llu B/s without the budget, %llu with it\n",
                    static_cast<unsigned long long>(bigOld), static_cast<unsigned long long>(bigNew));
        Check(bigNew <= kRate + (kBurst + 1200) / 2, "a full window of big messages: resends within the budget");
        std::uint64_t smallOld = Unconfirmed(0, 40), smallNew = Unconfirmed(kRate, 40);
        std::printf("      128 x 40 B unconfirmed: %llu B/s without, %llu with\n",
                    static_cast<unsigned long long>(smallOld), static_cast<unsigned long long>(smallNew));
        Check(smallNew <= kRate + (kBurst + kDebt + 40) / 2, "a full window of small messages: within the budget too");

        // normal volume, small messages, 30% loss: the budget never binds, so every delay is today's
        Delays d[2];
        std::uint32_t deferred[2];
        for (int i = 0; i < 2; ++i) {
            Receiver r;
            g_sender.Budget(i ? kRate : 0, kBurst, kDebt, i ? kOwnRate : 0);
            g_sender.Start(0xB000u + i);
            std::uint32_t before = g_sender.deferred;
            Wire out(21, 30, 5, 20, 220), back(22, 30, 5, 20, 220);
            g_delays.clear();
            auto seen = Run(g_sender, r, out, back, 1000, now, now + 80000, 0, 0, nullptr, 40);
            Check(AllOnce(seen), i ? "small, 30% loss, with the budget: all once" : "small, 30% loss: all once");
            d[i] = Measure();
            deferred[i] = g_sender.deferred - before;
        }
        std::printf("      small at 30%% loss, delay mean / p99 / max: %u / %u / %u ms without, %u / %u / %u with\n",
                    d[0].mean, d[0].p99, d[0].max, d[1].mean, d[1].p99, d[1].max);
        Check(deferred[1] == 0 && d[1].mean == d[0].mean && d[1].max == d[0].max,
              "small messages at normal volume: the budget never holds one back, the same delays");

        // where it binds: an ordered stream of ~31 big messages a second, 280-320 ms each way, 10% loss
        std::uint64_t bytes[2];
        std::uint32_t capped[2], givenUp[2];
        for (int i = 0; i < 2; ++i) {
            Receiver r;
            g_sender.Budget(i ? kRate : 0, kBurst, kDebt, i ? kOwnRate : 0);
            g_sender.Start(0xC000u + i);
            std::uint32_t capBefore = g_orderer.overCap, upBefore = g_sender.givenUp, before = g_sender.deferred;
            Wire out(31, 10, 0, 280, 320), back(32, 10, 0, 280, 320);
            std::vector<std::uint32_t> order;
            g_delays.clear();
            auto seen = Run(g_sender, r, out, back, 600, now, now + 40000, 0, 3, &order, 1000);
            Check(AllOnce(seen) && Rising(order),
                  i ? "big ordered, 300 ms, with the budget: all once, in order" : "big ordered, 300 ms: all once, in order");
            d[i] = Measure();
            bytes[i] = 0;
            for (std::uint64_t b : g_perSec) bytes[i] += b;
            capped[i] = g_orderer.overCap - capBefore;
            givenUp[i] = g_sender.givenUp - upBefore;
            deferred[i] = g_sender.deferred - before;
        }
        std::printf("      big ordered at 300 ms: delay mean / p99 / max %u / %u / %u ms without, %u / %u / %u with; "
                    "%llu / %llu B/s; let go at the cap %u / %u; given up %u / %u; held back %u\n",
                    d[0].mean, d[0].p99, d[0].max, d[1].mean, d[1].p99, d[1].max,
                    static_cast<unsigned long long>(bytes[0] / 40), static_cast<unsigned long long>(bytes[1] / 40),
                    capped[0], capped[1], givenUp[0], givenUp[1], deferred[1]);
        Check(capped[1] == 0 && givenUp[1] == 0, "big ordered with the budget: nothing let go at the cap or given up");

        // a 6 s stall (nothing gets through), then the link comes back: the window fills, the rest wait and go after it
        // in push order; the busiest second stays metered
        std::uint64_t peak[2];
        for (int i = 0; i < 2; ++i) {
            Receiver r;
            g_sender.Budget(i ? kRate : 0, kBurst, kDebt, i ? kOwnRate : 0);
            g_sender.Start(0xD000u + i);
            std::uint32_t waitedBefore = g_sender.waited, upBefore = g_sender.givenUp;
            Wire out(41, 0, 0, 40, 60), back(42, 0, 0, 40, 60);
            out.downUntil = back.downUntil = now + 6000;
            std::vector<std::uint32_t> order;
            auto seen = Run(g_sender, r, out, back, 300, now, now + 20000, 0, 3, &order, 1000);
            Check(AllOnce(seen) && Rising(order) && g_sender.waited > waitedBefore && g_sender.givenUp == upBefore,
                  i ? "a 6 s stall with the budget: the ones that waited arrive once, in order"
                    : "a 6 s stall: the ones that waited arrive once, in order");
            peak[i] = PeakPerSec();
        }
        std::printf("      a 6 s stall: the busiest second %llu B without the budget, %llu with\n",
                    static_cast<unsigned long long>(peak[0]), static_cast<unsigned long long>(peak[1]));
        Check(peak[1] <= 160000, "a 6 s stall with the budget: no second over 160 KB");

        // review 2026-11-30: small and big messages on one stream, a 2 s stall, 140-160 ms each way. A big one lost in
        // the stall must still be resent: the small ones' resends spent the whole budget and held it back until its
        // 10 s give-up, and the stream behind it with it (the window, then the waiting line, filled)
        {
            Receiver r;
            g_sender.Budget(kRate, kBurst, kDebt, kOwnRate);
            g_sender.Start(0xD100u);
            std::uint32_t upBefore = g_sender.givenUp, refusedBefore = g_sender.refused, capBefore = g_orderer.overCap;
            Wire out(43, 0, 0, 140, 160), back(44, 0, 0, 140, 160);
            out.downUntil = back.downUntil = now + 2000;
            std::vector<std::uint32_t> order;
            g_delays.clear();
            auto seen = Run(g_sender, r, out, back, 400, now, now + 30000, 0, 3, &order, 120, 4);
            Delays m = Measure();
            std::printf("      mixed sizes after a 2 s stall: delay mean / p99 / max %u / %u / %u ms; given up %u, refused "
                        "%u, let go at the cap %u\n", m.mean, m.p99, m.max, g_sender.givenUp - upBefore,
                        g_sender.refused - refusedBefore, g_orderer.overCap - capBefore);
            Check(AllOnce(seen) && Rising(order) && g_sender.givenUp == upBefore && g_sender.refused == refusedBefore &&
                      g_orderer.overCap == capBefore,
                  "mixed sizes after a 2 s stall: nothing given up, refused or let go at the cap");
        }

        // advisor 2026-11-30: the window's first 32 now borrow too; RC-press-like messages (40 B, 1 s give-up) pushed
        // beside the big ordered stream at 300 ms and 10% loss must arrive as often and as soon as without the budget.
        // ('Given up' isn't the measure: a press past the ack's 32 bits behind a missing one is never confirmed, though
        // it arrived.)
        {
            std::uint32_t lost[2], in[2];
            Delays pd[2];
            for (int i = 0; i < 2; ++i) {
                Receiver r;
                g_sender.Budget(i ? kRate : 0, kBurst, kDebt, i ? kOwnRate : 0);
                g_sender.Start(0xD200u + i);
                std::uint32_t upBefore = g_sender.givenUp, inBefore = g_pressesIn;
                Wire out(45, 10, 0, 280, 320), back(46, 10, 0, 280, 320);
                std::vector<std::uint32_t> order;
                g_pressDelays.clear();
                auto seen = Run(g_sender, r, out, back, 600, now, now + 40000, 0, 3, &order, 1000, 0, 6);
                Check(AllOnce(seen) && Rising(order), i ? "presses beside big ordered, with the budget: the stream all once"
                                                        : "presses beside big ordered: the stream all once");
                lost[i] = g_sender.givenUp - upBefore;  // only the presses have a give-up this short
                in[i] = g_pressesIn - inBefore;
                g_delays.swap(g_pressDelays);
                pd[i] = Measure();
                g_delays.swap(g_pressDelays);
            }
            std::printf("      RC-press-like messages beside big ordered at 300 ms: handed over %u / %u, delay mean / p99 / "
                        "max %u / %u / %u -> %u / %u / %u ms, sender gave up %u / %u (without / with the budget)\n",
                        in[0], in[1], pd[0].mean, pd[0].p99, pd[0].max, pd[1].mean, pd[1].p99, pd[1].max, lost[0], lost[1]);
            Check(in[1] >= in[0] && pd[1].max <= pd[0].max + 50,
                  "presses beside a big ordered stream: all arrive, no later than without the budget (+50 ms)");
        }

        // the waiting line: its give-up counts from the push, and a full line refuses
        g_sender.Budget(0, 0, 0, 0);
        // a jammed link (TODO 1.569): the first resend after 50 ms as ever, the later ones only every laterMs
        g_sender.Start(0xDFF0);
        g_sender.laterMs = 500;
        std::vector<std::uint32_t> at;
        g_sender.Push("late", 4);
        for (std::uint32_t t = 0; t <= 1200; t += 10)
            g_sender.Pump(t, 50, 10000, [&](std::uint32_t, std::uint32_t, const char*, int) { at.push_back(t); });
        g_sender.laterMs = 0;
        Check(at == std::vector<std::uint32_t>{0, 50, 550, 1050}, "a jammed link: resends after the first one wait longer");
        g_sender.Start(0xE000);
        char buf[kMaxPayload] = {};
        for (int i = 0; i < kWindow; ++i) g_sender.Push(buf, 4);
        g_sender.Pump(0, 50, 10000, [](std::uint32_t, std::uint32_t, const char*, int) {});
        std::uint32_t upBefore = g_sender.givenUp, refusedBefore = g_sender.refused;
        g_sender.Push(buf, 4, 100);  // an RC press, wrong 100 ms late
        for (int i = 1; i < kWaitSlots; ++i) g_sender.Push(buf, 4);
        Check(g_sender.Waiting() == kWaitSlots && !g_sender.Push(buf, 4) && g_sender.refused == refusedBefore + 1,
              "a full waiting line refuses");
        g_sender.Pump(120, 50, 10000, [](std::uint32_t, std::uint32_t, const char*, int) {});
        Check(g_sender.givenUp == upBefore + 1 && g_sender.Waiting() == kWaitSlots - 1,
              "a waiting message past its own give-up is dropped from the line");
        // the mirrors leave the line's last places to the one-time events (TODO 1.453)
        g_sender.Start(0xE080);
        int mirrors = 0;
        while (g_sender.Push(buf, 4, 0, 3, kEventSlots)) ++mirrors;
        Check(mirrors == kWindow + kWaitSlots - kEventSlots && g_sender.Push(buf, 4),
              "a line full of mirrors still takes an event");
        // ... and a grab's ordinary calls, which leave room for its let go (TODO 1.472)
        g_sender.Start(0xE081);
        while (g_sender.Push(buf, 4, 0, 3, kEventSlots)) {}
        int grabs = 0;
        while (g_sender.Push(buf, 4, 0, 1, kLetGoSlots)) ++grabs;
        Check(grabs == kEventSlots - kLetGoSlots && g_sender.Push(buf, 4, 60000, 1),
              "a line full of mirrors still takes a grab's calls, then its let go");
        // ... and one that must arrive outlives a stall that gives up everything else (TODO 1.456)
        g_sender.Start(0xE101);
        g_sender.Pump(0, 50, 10000, [](std::uint32_t, std::uint32_t, const char*, int) {});  // the clock starts at 0 again
        while (g_sender.Push(buf, 4, 0, 3, kEventSlots)) {}
        const char must[8] = "must";
        g_sender.Push(must, sizeof(must), 60000, 3);
        bool came = false;
        int others = 0;
        for (std::uint32_t t = 0; t <= 25000; t += 100) {
            came = false, others = 0;
            g_sender.Pump(t, 50, 10000, [&](std::uint32_t, std::uint32_t, const char* d, int len) {
                len == sizeof(must) && !std::memcmp(d, must, sizeof(must)) ? came = true : ++others != 0;
            });
        }
        Check(came && !others && g_sender.InFlight() == 1, "after 25 s of silence only the one that must arrive is still sent");
        // ... and one kept at the head of a full line doesn't hold places for expired ones behind it
        while (g_sender.InFlight() < kWindow) g_sender.Push(buf, 4, 60000);
        g_sender.Push(must, sizeof(must), 60000);
        while (g_sender.Push(buf, 4)) {}
        const int full = g_sender.Waiting();
        g_sender.Pump(36000, 50, 10000, [](std::uint32_t, std::uint32_t, const char*, int) {});
        Check(full == kWaitSlots && g_sender.Waiting() == full && g_sender.Push(buf, 4) && g_sender.Waiting() == 2,
              "a full line lets go of what expired behind one that is kept");
        // ... and once in the window its give-up still counts from the push
        auto nop = [](std::uint32_t, std::uint32_t, const char*, int) {};
        g_sender.Start(0xE100);
        for (int i = 0; i < kWindow; ++i) g_sender.Push(buf, 4);
        g_sender.Pump(0, 50, 10000, nop);
        upBefore = g_sender.givenUp;
        g_sender.Push(buf, 4, 200);                // waits from 0
        g_sender.OnAck({g_sender.Epoch(), 1, 0});  // number 1 confirmed: room for one
        g_sender.Pump(160, 50, 10000, nop);        // let in and sent at 160
        g_sender.Pump(208, 50, 10000, nop);        // 208 ms from its push, 48 from its first send
        Check(g_sender.givenUp == upBefore + 1, "a message that waited is given up by its push time, in the window too");
        g_sender.Budget(0, 0, 0, 0);
    }
    {
        Receiver r;
        Check(r.Accept(5, 1, 1) && !r.Accept(5, 1, 1), "a duplicate is refused");
        Check(r.Accept(5, 3, 1) && r.Current().base == 1 && r.Current().bits == 2, "out of order: base 1, bit for 3");
        Check(r.Accept(5, 2, 1) && r.Current().base == 3 && r.Current().bits == 0, "the gap filled: base 3");
        Check(!r.Accept(5, 3 + kRecvBits + 1, 1), "far beyond the window: refused");
        Check(r.Accept(5, 50, 50) && r.Current().base == 50, "the sender's oldest moves the base past given-up ones");
    }
    std::printf("%s (%d failed)\n", g_failures ? "FAIL" : "PASS", g_failures);
    return g_failures ? 1 : 0;
}
