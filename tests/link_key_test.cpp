// Self-test of src/dll/link_key.hpp, no game needed: run build/Release/link_key_test.exe (exit 0 = PASS).
#include <chrono>
#include <cstdio>
#include <string>

#include "../src/dll/link_key.hpp"

using namespace kh2coop::link_key;

namespace {

int g_failures = 0;
void Check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_failures;
}

Session Game(const char* code, bool host) {
    Session s;
    Check(s.Start(code, host), host ? "a Host starts" : "a Client starts");
    return s;
}

Hello Say(const Session& s) { return s.Say(1, 2); }

// A Hello of `from` reaches `to`, which does as avatar_link.cpp's OnHello; its answer goes back, and so on.
int g_joins = 0;
void Tell(Session& to, Session& from, Hello h, int depth = 0) {
    const Heard heard = to.Check(h);
    if (depth > 8) return Check(false, "the Hellos come to an end");
    if (heard == Heard::kNotProven) return Tell(from, to, to.Answer(1, 2, h), depth + 1);
    if (heard != Heard::kPeer) return;
    to.Accept(h);
    ++g_joins;
    Tell(from, to, Say(to), depth + 1);
}

struct Packet {
    char bytes[64] = "KH2A: a pose";
    int n = 0;
};
Packet Sealed(Session& from) {
    Packet p;
    p.n = from.Seal(p.bytes, 12);
    return p;
}

}  // namespace

bool Passes(Session& to, const Packet& p) { return to.Open(p.bytes, p.n) == 12; }
bool Talk(Session& a, Session& b) { return Passes(a, Sealed(b)) && Passes(b, Sealed(a)); }

int main() {
    Session host = Game("two words 42", true), client = Game("two words 42", false);
    Check(!host.Ready() && host.Open("KH2A: a pose, unsigned.....", 27) == 0, "nothing passes before anyone joined");
    const Hello first = Say(client);
    Check(host.Check(first) == Heard::kNotProven, "the Client's first Hello alone proves nothing");
    Tell(host, client, first);
    Check(g_joins == 2 && Talk(host, client), "the same code: both are in, and packets pass both ways");

    Packet a = Sealed(client), b = Sealed(client), c = Sealed(client);
    Check(Passes(host, a), "the Client's packet passes, its trailer gone");
    Check(Passes(host, c) && Passes(host, b), "two that crossed on the way both pass");
    Check(!Passes(host, b), "the same packet again is refused");
    Check(!Passes(host, Sealed(host)), "our own packet sent back to us is refused");
    Packet changed = Sealed(client);
    changed.bytes[5] ^= 1;
    Check(!Passes(host, changed), "a changed packet is refused");
    changed.bytes[5] ^= 1;
    Check(Passes(host, changed), "... and doesn't use up the real one");
    Check(host.Open(a.bytes, kTrailer) == 0 && host.Open(a.bytes, 3) == 0, "a packet too short is refused");
    Packet late = Sealed(client), lost = Sealed(client);
    bool all = true;
    for (int i = 0; i < 900; ++i) all = Passes(host, Sealed(client)) && all;
    Check(all && Passes(host, late), "900 packets in a row pass, and one that comes 900 late");
    for (int i = 0; i < 200; ++i) all = Passes(host, Sealed(client)) && all;
    Check(all && !Passes(host, lost), "one never had is refused more than 1024 packets later");

    Session stranger = Game("two words 43", false);
    Check(host.Check(Say(stranger)) == Heard::kWrongCode, "another code is refused");
    Hello forged = Say(client);
    forged.nonce[0] ^= 1;
    Check(host.Check(forged) == Heard::kWrongCode, "a changed Hello is refused");
    Check(host.Check(first) == Heard::kOld, "the Client's first Hello, recorded, is refused");
    Session twin = Game("two words 42", true);
    Check(host.Check(Say(twin)) == Heard::kSameRole, "two Hosts don't join");
    const Hello keep = Say(client);
    Check(host.Check(keep) == Heard::kSame && host.Check(keep) == Heard::kSame, "the Client's next Hellos change nothing");

    // The Host goes to the title and reads nothing; a stranger records what the friend sends meanwhile.
    const Packet unread = Sealed(client);
    host.Forget();
    Check(!Passes(host, unread), "back from the title: a packet it never read is refused");
    Check(host.Check(keep) == Heard::kNotProven, "... and so is a Hello it never read: it has to answer a new number");
    Tell(host, client, Say(client));
    Check(Talk(host, client) && !Passes(host, unread), "the friend is back by itself, the recording still refused");

    Session again = Game("two words 42", false);  // the Client's game was started again
    const Packet old = Sealed(client);
    Tell(host, again, Say(again));
    Check(Talk(host, again), "the Client is back after a restart");
    Check(!Passes(host, old), "packets of its earlier start are refused");
    Check(host.Check(keep) == Heard::kNotProven, "a recorded Hello of it starts nothing");
    Session host2 = Game("two words 42", true);  // then the Host's
    Tell(host2, again, Say(again));
    Check(Talk(host2, again), "the Client finds the Host after the Host's restart");
    Session other = Game("two words 42", false);  // the friend was silent long, someone else with the code came and left
    Tell(host2, other, Say(other));
    Tell(host2, again, Say(again));
    Check(Talk(host2, again), "the friend can come back after someone else with the code had the place");

    // Both ask at once, and Hellos get lost: it settles as they repeat them.
    Session h3 = Game("two words 42", true), c3 = Game("two words 42", false);
    const Hello hs = Say(h3), cs = Say(c3);
    Tell(h3, c3, cs);
    Tell(c3, h3, hs);
    Check(Talk(h3, c3), "both asked at the same time: they talk");
    Session h4 = Game("two words 42", true), c4 = Game("two words 42", false);
    const Hello answer = h4.Answer(1, 2, Say(c4));
    Check(c4.Check(answer) == Heard::kPeer && c4.Accept(answer) && !h4.Ready(), "the Client is in, its Hello to the Host lost");
    Tell(h4, c4, Say(c4));
    Check(Talk(h4, c4), "its next Hello lets the Host in too");

    char big[1300] = {};
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 2000; ++i)
        if (c4.Open(big, h4.Seal(big, 1200)) != 1200) Check(false, "2000 big packets pass");
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 2000;
    std::printf("      %.1f us to sign and check a 1200 byte packet\n", us);
    std::printf("%s (%d failed)\n", g_failures ? "FAIL" : "PASS", g_failures);
    return g_failures != 0;
}
