#pragma once
// Reliable events (TODO 6.3, the network work): numbered messages, sent again until the other game confirms them,
// duplicates dropped. Pure logic, no sockets and no game reads: avatar_link.cpp carries the numbers (a wrapper
// packet) and the confirmations (in its pose packet, sent every frame); tests/reliable_test.cpp runs it under heavy
// loss. Unordered by default: a message is handed over as soon as it first arrives. A message pushed on a stream
// (1..kStreams-1) names the one before it in that stream, and Orderer holds it until that one was handed over.
#include <cstdint>
#include <cstring>

namespace kh2coop::reliable {

constexpr int kMaxPayload = 1200;
constexpr int kWindow = 128;     // messages in flight at most; a full window means the link is gone
constexpr int kRecvBits = 256;   // the receiver's duplicate window past its base (more than kWindow)
constexpr int kStreams = 4;      // 0 = unordered; 1..3 ordered (avatar_link.hpp names them)
constexpr int kWaitSlots = 160;  // messages waiting for room in a full window (TODO 1.353), in push order
constexpr int kEventSlots = 32;  // the waiting line's last places, for one-time events only (TODO 1.453)
constexpr int kLetGoSlots = 8;   // the last of those, which a grab's ordinary calls leave to its let go (TODO 1.472)
constexpr int kSmall = 256;      // a message this small (a hit, an RC press) is resent before the big ones
constexpr int kPromoteBytes = 1200;  // waiting messages let into the window per Pump: a stall's backlog goes out metered

// A receiver's confirmation: every number <= base arrived, and bit i = base + 1 + i arrived too.
struct Ack {
    std::uint32_t epoch = 0, base = 0, bits = 0;
};

inline bool After(std::uint32_t a, std::uint32_t b) { return static_cast<std::int32_t>(a - b) > 0; }

class Sender {
public:
    // epoch: nonzero, new for each run of the game, so the other side knows to start over.
    void Start(std::uint32_t epoch) {
        for (Slot& s : slots_) s.live = false;
        epoch_ = epoch;
        next_ = oldest_ = 1;
        std::memset(last_, 0, sizeof(last_));
        waitHead_ = waitCount_ = 0;
    }
    std::uint32_t Epoch() const { return epoch_; }
    std::uint32_t Oldest() const { return oldest_; }  // older numbers are confirmed or given up
    int InFlight() const { return static_cast<int>(next_ - oldest_); }
    int Waiting() const { return waitCount_; }

    // Resends after a message's first one share bytesPerSec (0 = no limit, every due resend goes), saved up to burst
    // bytes. First sends and first resends never wait for it. Small messages, those with their own give-up and the
    // window's first 32 may borrow down to -debt bytes; the others go oldest first while the balance is above 0.
    // TODO 1.351: a fixed 50 ms resend of a full window was ~2.6 MB/s, ten times what Steam sends (L2181).
    // Messages with a shorter give-up of their own (an RC press, a motion batch) share ownBytesPerSec instead, so neither
    // kind can hold the other's resends back (the advisor's case in reliable_test).
    void Budget(std::uint32_t bytesPerSec, std::int32_t burst, std::int32_t debt, std::uint32_t ownBytesPerSec) {
        rate_ = bytesPerSec;
        ownRate_ = ownBytesPerSec;
        burst_ = tokens_ = ownTokens_ = burst;
        debt_ = debt;
    }

    // false: empty, too big, no Start yet, no such stream, or the waiting line is full too (counted in refused).
    // A full window, or anything already waiting, puts the message in the waiting line (counted in waited); its
    // give-up time counts from now. giveUpMs: this message's own give-up time, for an event that's wrong late (0 =
    // Pump's). stream: handed over in push order with the others on it (0 = as it comes). spare: places of the waiting
    // line this message leaves free.
    bool Push(const void* data, int len, std::uint32_t giveUpMs = 0, int stream = 0, int spare = 0) {
        if (!epoch_ || len <= 0 || len > kMaxPayload || stream < 0 || stream >= kStreams) {
            ++refused;
            return false;
        }
        if (!waitCount_ && InFlight() < kWindow) {
            Enter(data, len, giveUpMs, stream, false, 0);
            return true;
        }
        if (waitCount_ >= kWaitSlots - spare) DropLate();
        if (waitCount_ >= kWaitSlots - spare) {
            ++refused;
            return false;
        }
        Wait& w = wait_[(waitHead_ + waitCount_++) % kWaitSlots];
        w.sinceMs = lastPumpMs_;  // pushes come between Pumps on one thread: at most a frame early
        w.giveUpMs = giveUpMs;
        w.stream = stream;
        w.len = len;
        std::memcpy(w.data, data, static_cast<std::size_t>(len));
        ++waited;
        return true;
    }

    // emit(seq, prev, data, len) for each message never sent, or sent resendMs ago and not confirmed yet, within the
    // budget (a due resend it holds back is counted in deferred). A message still unconfirmed giveUpMs after its first
    // send (or its push, if it waited) is dropped (counted in givenUp).
    template <typename Emit>
    void Pump(std::uint32_t nowMs, std::uint32_t resendMs, std::uint32_t giveUpMs, Emit emit) {
        lastPumpMs_ = nowMs;
        lastGiveUpMs_ = giveUpMs;
        Refill(nowMs);
        Promote(nowMs, giveUpMs);
        for (int pass = 0; pass < 2; ++pass) {  // first sends and urgent resends, then the others
            for (std::uint32_t seq = oldest_; seq != next_; ++seq) {
                Slot& s = slots_[seq % kWindow];
                if (!s.live) continue;
                if (s.sent && nowMs - (s.waited ? s.sinceMs : s.firstMs) >= (s.giveUpMs ? s.giveUpMs : giveUpMs)) {
                    s.live = false;
                    ++givenUp;
                    continue;
                }
                // the window's first 32 count as urgent: a missing one there holds every confirmation after it (the
                // ack's 32 bits), and small resends behind it took the whole budget (review 2026-11-30)
                const bool own = s.giveUpMs && s.giveUpMs < giveUpMs;  // one kept longer than usual has no such hurry
                bool urgent = own || s.len <= kSmall || seq - oldest_ < 32;
                if (!s.sent) {
                    s.sent = true;
                    s.again = false;
                    s.firstMs = nowMs;
                    ++sent;
                } else {
                    // its first resend is free, as before the budget: one lost copy still costs only resendMs
                    if ((urgent || !s.again) != (pass == 0) || nowMs - s.lastMs < (s.again && !own && laterMs > resendMs ? laterMs : resendMs)) continue;
                    if (s.again) {
                        std::int32_t& bucket = own ? ownTokens_ : tokens_;
                        if ((own ? ownRate_ : rate_) && bucket <= (urgent ? -debt_ : 0)) {
                            ++deferred;
                            continue;
                        }
                        bucket -= s.len;
                    }
                    s.again = true;
                    ++resent;
                }
                s.lastMs = nowMs;
                emit(s.seq, s.prev, s.data, s.len);
            }
        }
        Advance();
    }

    void OnAck(const Ack& a) {
        if (!epoch_ || a.epoch != epoch_) return;  // confirms another run of ours
        for (std::uint32_t seq = oldest_; seq != next_; ++seq) {
            Slot& s = slots_[seq % kWindow];
            if (!s.live) continue;
            std::uint32_t d = seq - a.base - 1;
            if (!After(seq, a.base) || (d < 32 && ((a.bits >> d) & 1))) {
                s.live = false;
                ++confirmed;
            }
        }
        Advance();
    }

    std::uint32_t laterMs = 0;  // resends after a message's first one wait at least this long (0 = Pump's resendMs); not those
                                // with their own give-up: an RC press has 1 s to arrive
    std::uint32_t sent = 0, resent = 0, confirmed = 0, givenUp = 0, refused = 0, waited = 0, deferred = 0;

private:
    struct Slot {
        std::uint32_t seq = 0, prev = 0, firstMs = 0, lastMs = 0, giveUpMs = 0;  // prev: the one before in its stream
        std::uint32_t sinceMs = 0;  // its push, if it waited (its give-up counts from it)
        int len = 0;
        bool live = false, sent = false, waited = false, again = false;  // again: its free first resend went
        char data[kMaxPayload];
    };
    struct Wait {
        std::uint32_t sinceMs, giveUpMs;
        int stream, len;
        char data[kMaxPayload];
    };
    // A number, and its place in its stream, are given here: a waiting message keeps its push order.
    void Enter(const void* data, int len, std::uint32_t giveUpMs, int stream, bool fromLine, std::uint32_t sinceMs) {
        Slot& s = slots_[next_ % kWindow];
        s.seq = next_++;
        s.len = len;
        s.giveUpMs = giveUpMs;
        s.prev = stream ? last_[stream] : 0;
        if (stream) last_[stream] = s.seq;
        s.live = true;
        s.sent = false;
        s.waited = fromLine;
        s.sinceMs = sinceMs;
        std::memcpy(s.data, data, static_cast<std::size_t>(len));
    }
    void Promote(std::uint32_t nowMs, std::uint32_t giveUpMs) {
        int bytes = 0;
        while (waitCount_) {
            Wait& w = wait_[waitHead_];
            bool late = nowMs - w.sinceMs >= (w.giveUpMs ? w.giveUpMs : giveUpMs);
            if (!late && (InFlight() >= kWindow || (bytes && bytes + w.len > kPromoteBytes))) return;
            waitHead_ = (waitHead_ + 1) % kWaitSlots;
            --waitCount_;
            if (late) {  // never numbered: the receiver has nothing to skip
                ++givenUp;
                continue;
            }
            Enter(w.data, w.len, w.giveUpMs, w.stream, true, w.sinceMs);
            bytes += w.len;
        }
    }
    // The line is full: what waited past its give-up leaves it wherever it stands. Promote looks at the head only, and a
    // message kept longer than the others can stand there (TODO 1.456).
    void DropLate() {
        int kept = 0;
        for (int i = 0; i < waitCount_; ++i) {
            const Wait& w = wait_[(waitHead_ + i) % kWaitSlots];
            if (lastPumpMs_ - w.sinceMs >= (w.giveUpMs ? w.giveUpMs : lastGiveUpMs_)) {
                ++givenUp;
                continue;
            }
            if (kept != i) wait_[(waitHead_ + kept) % kWaitSlots] = w;
            ++kept;
        }
        waitCount_ = kept;
    }
    void Refill(std::uint32_t nowMs) {
        std::uint32_t dt = nowMs - refillMs_;
        refillMs_ = nowMs;
        if (dt > 1000) dt = 1000;
        std::int32_t add = static_cast<std::int32_t>(dt * rate_ / 1000), own = static_cast<std::int32_t>(dt * ownRate_ / 1000);
        tokens_ = tokens_ + add < burst_ ? tokens_ + add : burst_;
        ownTokens_ = ownTokens_ + own < burst_ ? ownTokens_ + own : burst_;
    }
    void Advance() {
        while (oldest_ != next_ && !slots_[oldest_ % kWindow].live) ++oldest_;
    }
    Slot slots_[kWindow];
    Wait wait_[kWaitSlots];
    int waitHead_ = 0, waitCount_ = 0;
    std::uint32_t epoch_ = 0, next_ = 1, oldest_ = 1;
    std::uint32_t last_[kStreams] = {};  // each stream's newest number
    std::uint32_t rate_ = 0, ownRate_ = 0, refillMs_ = 0, lastPumpMs_ = 0, lastGiveUpMs_ = 0xFFFFFFFFu;
    std::int32_t burst_ = 0, debt_ = 0, tokens_ = 0, ownTokens_ = 0;
};

class Receiver {
public:
    // true: a new message, hand it over; false: a duplicate (or beyond the window, which a sender never does).
    // oldest = the sender's Oldest() when it sent this: everything before it is confirmed or given up.
    bool Accept(std::uint32_t epoch, std::uint32_t seq, std::uint32_t oldest) {
        if (epoch != epoch_) {  // the other game started (again): its numbers start over
            epoch_ = epoch;
            base_ = 0;
            std::memset(w_, 0, sizeof(w_));
        }
        SkipTo(oldest - 1);
        if (!After(seq, base_)) return false;
        std::uint32_t d = seq - base_ - 1;
        if (d >= kRecvBits || Get(d)) return false;
        w_[d / 64] |= 1ull << (d % 64);
        while (Get(0)) Shift();
        return true;
    }
    Ack Current() const { return {epoch_, base_, static_cast<std::uint32_t>(w_[0])}; }
    // seq arrived, or the sender gave it up: it won't come (again) as new.
    bool Has(std::uint32_t seq) const {
        std::uint32_t d = seq - base_ - 1;
        return !After(seq, base_) || (d < static_cast<std::uint32_t>(kRecvBits) && Get(d));
    }

private:
    bool Get(std::uint32_t d) const { return (w_[d / 64] >> (d % 64)) & 1; }
    void Shift() {  // base + 1 arrived (or was given up): the window moves one on
        ++base_;
        for (int i = 0; i < 4; ++i) w_[i] = (w_[i] >> 1) | (i < 3 ? w_[i + 1] << 63 : 0);
    }
    void SkipTo(std::uint32_t newBase) {
        if (!After(newBase, base_)) return;
        if (newBase - base_ > static_cast<std::uint32_t>(kRecvBits)) {
            base_ = newBase;
            std::memset(w_, 0, sizeof(w_));
            return;
        }
        while (After(newBase, base_)) Shift();
        while (Get(0)) Shift();
    }
    std::uint64_t w_[4] = {};  // bit i = base_ + 1 + i arrived
    std::uint32_t epoch_ = 0, base_ = 0;
};

// Each stream's messages in push order: one whose previous message (prev) hasn't been handed over waits here until
// it has, or the sender gave it up, or capMs passed (a give-up the receiver never heard of: no message came after it).
class Orderer {
public:
    // A message Receiver::Accept just took as new. true: hand it over now; false: kept, Next gives it later.
    bool Offer(const Receiver& r, std::uint32_t seq, std::uint32_t prev, const void* data, int len, std::uint32_t nowMs) {
        Sync(r);
        if (Done(r, prev)) return true;
        if (count_ == kWindow || len <= 0 || len > kMaxPayload) {  // can't happen inside the sender's window
            ++overflow;
            return true;
        }
        Held& h = held_[count_++];
        h.seq = seq;
        h.prev = prev;
        h.sinceMs = nowMs;
        h.len = len;
        std::memcpy(h.data, data, static_cast<std::size_t>(len));
        ++kept;
        return false;
    }
    // A kept message whose turn came, copied to out (room for kMaxPayload bytes): its length, 0 = none.
    int Next(const Receiver& r, std::uint32_t nowMs, std::uint32_t capMs, void* out) {
        Sync(r);
        int pick = -1;
        bool late = false;
        for (int i = 0; i < count_ && pick < 0; ++i) {
            if (Done(r, held_[i].prev)) pick = i;
            else if (nowMs - held_[i].sinceMs >= capMs) late = true;
        }
        if (pick < 0 && late) {  // the oldest kept goes first, so every stream stays in order
            pick = 0;
            for (int i = 1; i < count_; ++i)
                if (After(held_[pick].seq, held_[i].seq)) pick = i;
            ++overCap;
        }
        if (pick < 0) return 0;
        int len = held_[pick].len;
        std::memcpy(out, held_[pick].data, static_cast<std::size_t>(len));
        if (pick != --count_) held_[pick] = held_[count_];
        return len;
    }
    int Count() const { return count_; }
    std::uint32_t kept = 0, overCap = 0, overflow = 0;

private:
    struct Held {
        std::uint32_t seq, prev, sinceMs;
        int len;
        char data[kMaxPayload];
    };
    void Sync(const Receiver& r) {  // the other game started again: what we kept was for its old run
        if (r.Current().epoch == epoch_) return;
        epoch_ = r.Current().epoch;
        count_ = 0;
    }
    bool Holds(std::uint32_t seq) const {
        for (int i = 0; i < count_; ++i)
            if (held_[i].seq == seq) return true;
        return false;
    }
    bool Done(const Receiver& r, std::uint32_t prev) const { return !prev || (r.Has(prev) && !Holds(prev)); }
    Held held_[kWindow];
    int count_ = 0;
    std::uint32_t epoch_ = 0;
};

}  // namespace kh2coop::reliable
