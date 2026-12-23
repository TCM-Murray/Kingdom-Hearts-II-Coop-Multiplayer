#pragma once
// Who may talk to us over UDP (PEER=local: Radmin VPN or a LAN; Steam has its own check). Both players write the same
// JOIN_CODE in kh2coop.ini. It's never sent: each game sends a random number (Hello), signed with the code, and has to
// get its own back signed too. The two numbers and the code make this session's key, and every packet after that
// carries a counter and a signature made with it (Seal / Open). A number is good for one session only, so nothing
// recorded before, delivered or not, starts or enters a later one. A stranger can't join, can't slip a packet in from
// the friend's address, and can't send an old one again. Packets are signed, not hidden; someone who sits between the
// two PCs can still hold them back or pass them on from an address of his own, unchanged.
// Pure logic, no sockets and no game reads: tests/link_key_test.cpp.
#include <windows.h>

#include <bcrypt.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <string>

namespace kh2coop::link_key {

constexpr std::uint32_t kHelloMagic = 0x2332484B;  // "KH2#"
constexpr int kMinCode = 6;                        // a shorter code is guessed too fast
using Nonce = std::array<std::uint8_t, 16>;

#pragma pack(push, 1)
struct Hello {
    std::uint32_t magic;
    std::uint16_t version;  // the link's version and build, where every packet of ours has them
    std::uint32_t build;
    std::uint8_t fromHost;
    Nonce nonce;            // the sender's number
    Nonce echo;             // ours, as the sender heard it (0 = not yet)
    std::uint8_t tag[16];
};
struct Trailer {            // after every other packet
    std::uint32_t counter;
    std::uint8_t fromHost;  // signed too: our own packets sent back to us don't pass as the peer's
    std::uint8_t tag[8];
};
#pragma pack(pop)
constexpr int kTrailer = static_cast<int>(sizeof(Trailer));

enum class Heard {
    kWrongCode,  // not signed with our code
    kSameRole,   // our code, but both games are the Host, or both the Client
    kOld,        // from before this session, by its peer: nothing to do
    kNotProven,  // our code, but maybe a recording: Answer it, and only the live game can send our new number back
    kSame,       // this session's peer, still there
    kPeer,       // it sent our new number back: live, Accept starts a session with it
};

class Session {
public:
    // False = Windows gave no random number or no hash: no link then.
    bool Start(const std::string& code, bool host) {
        host_ = host;
        static constexpr char kSalt[] = "kh2coop join code";
        // Slow on purpose (a fraction of a second, once): a short code can't be guessed fast from a recorded Hello.
        return Random(next_) &&
               BCRYPT_SUCCESS(BCryptDeriveKeyPBKDF2(
                   BCRYPT_HMAC_SHA256_ALG_HANDLE, reinterpret_cast<PUCHAR>(const_cast<char*>(code.data())),
                   static_cast<ULONG>(code.size()), reinterpret_cast<PUCHAR>(const_cast<char*>(kSalt)),
                   sizeof(kSalt) - 1, 200000, code_.data(), static_cast<ULONG>(code_.size()), 0));
    }

    bool Ready() const { return ready_; }

    // The Hello to repeat: this session's, or the question for a first one.
    Hello Say(std::uint16_t version, std::uint32_t build) const {
        return ready_ ? Make(version, build, ours_, theirs_) : Make(version, build, next_, {});
    }
    // The answer to a kNotProven's: our number for the next session. The running one goes on meanwhile.
    Hello Answer(std::uint16_t version, std::uint32_t build, const Hello& to) const {
        return Make(version, build, next_, to.nonce);
    }

    // Changes nothing: the caller decides whether a kPeer may take the link (Accept).
    Heard Check(const Hello& h) const {
        if (!Same(Sign(code_, &h, offsetof(Hello, tag)), h.tag, sizeof(h.tag))) return Heard::kWrongCode;
        if ((h.fromHost != 0) == host_) return Heard::kSameRole;
        if (h.echo == next_) return Heard::kPeer;
        if (ready_ && h.nonce == theirs_) return h.echo == ours_ ? Heard::kSame : Heard::kOld;
        return Heard::kNotProven;
    }

    // A kPeer's Hello: a new session. False = Windows gave no new number: none starts.
    bool Accept(const Hello& h) {
        const Nonce used = next_;
        if (!Random(next_)) return false;
        ours_ = used;
        theirs_ = h.nonce;
        std::uint8_t both[1 + 2 * sizeof(Nonce)] = {'S'};
        std::memcpy(both + 1, (host_ ? ours_ : theirs_).data(), sizeof(Nonce));
        std::memcpy(both + 1 + sizeof(Nonce), (host_ ? theirs_ : ours_).data(), sizeof(Nonce));
        key_ = Sign(code_, both, sizeof(both));
        sent_ = 0;
        newest_ = 0;
        seen_.fill(0);
        return ready_ = true;
    }

    // Packets of the running session went by unread (co-op off at the title): it ends, so none of them counts later.
    void Forget() { ready_ = false; }

    // Adds the trailer after buf's `len` bytes (room for kTrailer more): the new length.
    int Seal(char* buf, int len) {
        // Counted with a lock: a packet sent from another thread than the frame's must not get a number twice.
        Trailer t {static_cast<std::uint32_t>(InterlockedIncrement(&sent_)), static_cast<std::uint8_t>(host_), {}};
        std::memcpy(buf + len, &t, sizeof(t));
        const Hash h = Sign(key_, buf, len + offsetof(Trailer, tag));
        std::memcpy(buf + len + offsetof(Trailer, tag), h.data(), sizeof(t.tag));
        return len + kTrailer;
    }

    // The length without the trailer of a packet the peer signed in this session and we haven't had yet; else 0.
    int Open(const char* buf, int n) {
        const int len = n - kTrailer;
        if (!ready_ || len <= 0) return 0;
        Trailer t;
        std::memcpy(&t, buf + len, sizeof(t));
        std::uint32_t& last = seen_[t.counter % seen_.size()];
        // Had before (its place holds the last counter seen there), or later than the newest by more than we remember.
        if ((t.fromHost != 0) == host_ || t.counter <= last ||
            static_cast<std::uint64_t>(t.counter) + seen_.size() <= newest_ ||
            !Same(Sign(key_, buf, len + offsetof(Trailer, tag)), t.tag, sizeof(t.tag)))
            return 0;
        last = t.counter;
        if (t.counter > newest_) newest_ = t.counter;
        return len;
    }

private:
    using Hash = std::array<std::uint8_t, 32>;
    static bool Random(Nonce& n) {
        return BCRYPT_SUCCESS(BCryptGenRandom(nullptr, n.data(), static_cast<ULONG>(n.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG));
    }
    Hello Make(std::uint16_t version, std::uint32_t build, const Nonce& mine, const Nonce& theirs) const {
        Hello h {kHelloMagic, version, build, static_cast<std::uint8_t>(host_), mine, theirs, {}};
        const Hash t = Sign(code_, &h, offsetof(Hello, tag));
        std::memcpy(h.tag, t.data(), sizeof(h.tag));
        return h;
    }
    static Hash Sign(const Hash& key, const void* data, std::size_t len) {
        Hash out {};
        if (!BCRYPT_SUCCESS(BCryptHash(BCRYPT_HMAC_SHA256_ALG_HANDLE, const_cast<PUCHAR>(key.data()),
                                       static_cast<ULONG>(key.size()),
                                       static_cast<PUCHAR>(const_cast<void*>(data)), static_cast<ULONG>(len), out.data(),
                                       static_cast<ULONG>(out.size()))))
            BCryptGenRandom(nullptr, out.data(), static_cast<ULONG>(out.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
        return out;  // no hash: a random one, which matches nothing
    }
    static bool Same(const Hash& a, const std::uint8_t* b, std::size_t len) {
        std::uint8_t differ = 0;
        for (std::size_t i = 0; i < len; ++i) differ |= a[i] ^ b[i];
        return differ == 0;
    }

    bool host_ = false, ready_ = false;
    Nonce ours_ {}, theirs_ {};  // this session's numbers
    Nonce next_ {};              // ours for the next one
    Hash code_ {}, key_ {};
    volatile LONG sent_ = 0;
    std::uint32_t newest_ = 0;
    std::array<std::uint32_t, 1024> seen_ {};  // over a second of a busy host's packets (about 600 a second)
};

}  // namespace kh2coop::link_key
