"""Picks the benches of a category, a subcategory or a change, and runs them (docs/BENCHES.md; the rows are in tools/benches.txt).

Usage (from the repo root):
  py tools/bench_sets.py show                         every category: its benches, their minutes, how many are proven
  py tools/bench_sets.py pick rc story/scenes         what those would run; 'rc/grabs+' = with every variant
  py tools/bench_sets.py pick --since v0.1.2          what the changes in src/dll since then call for (the working tree too)
  py tools/bench_sets.py pick --fixes 1.572,1.574     the round for those bugs: the tests of their categories
  py tools/bench_sets.py pick --fixes 1.572 --since v0.1.2   those first, then what the changed code can touch besides
  py tools/bench_sets.py bugs                         every open bug by category, and how many tests that has
  py tools/bench_sets.py pick shared                  the cross-section: the first bench of every subcategory
  py tools/bench_sets.py pick all                     everything (all+ = every variant too)
  ... --run [--dll build/Release/kh2coop.dll] [--pairs 3] [--out build/bench/sets/<time>]     runs them (bench_batch.py)
  py tools/bench_sets.py check                        the rows and the code map are sound; no game
The basics come with every pick. --waiting: the benches not trusted yet too; --films: those for the eye.
"""
import argparse
import fnmatch
import os
import re
import signal
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROWS = os.path.join(ROOT, "tools", "benches.txt")


def load(path=ROWS):
    """(benches, code): benches as dicts; code as (file, function patterns, keys), a key 'shared' or 'none' too."""
    benches, code = [], []
    with open(path, encoding="utf-8") as fh:
        for n, line in enumerate(fh, 1):
            if not line.strip() or line.startswith(("#", "bugs | ")):
                continue
            c = [x.strip() for x in line.rstrip("\n").split(" | ")]
            if c[0] == "code" and len(c) == 4:
                code.append((c[1], c[2].split(), c[3].split()))
            elif c[0] in ("proven", "standing", "waiting", "looks") and len(c) == 7:
                benches.append(dict(proof=c[0], key=c[1].split()[0], keys=c[1].split(), label=c[2], secs=int(c[3]),
                                    std="std" in c[4], solo="solo" in c[4], cmd=c[5], shows=c[6]))
            else:
                raise SystemExit(f"{path}:{n}: not a row: {line.strip()[:100]}")
    return benches, code


def bug_keys(path=ROWS):
    """{TODO number: [its categories]}, from the rows 'bugs | category | numbers'."""
    out = {}
    with open(path, encoding="utf-8") as fh:
        for line in fh:
            if line.startswith("bugs | "):
                _, key, numbers = line.split(" | ")
                for n in numbers.split():
                    out.setdefault(n, []).append(key.strip())
    return out


def open_bugs():
    """{TODO number: (' ' open or '~' built, 'P1', title)}"""
    with open(os.path.join(ROOT, "TODO.md"), encoding="utf-8") as fh:
        return {m[2]: (m[1], m[3], m[4]) for m in re.finditer(r"^- \[([ ~])\] \*\*([\d.]+) (P\d)\. (.*?)(?:\*\*|$)", fh.read(), re.M)}


def show_bugs(benches):
    titles, by = open_bugs(), {}
    for n, keys in bug_keys().items():
        for k in keys:
            by.setdefault(k, []).append(n)
    for k, numbers in by.items():
        tests = sum(b["key"] == k and b["std"] and b["proof"] in ("proven", "standing") for b in benches)
        print(f"\n{k}: {len(numbers)} bugs, {tests or 'NO'} tests")
        for n in numbers:
            if n in titles:
                state, p, title = titles[n]
                print(f"  {n} {p} {'open ' if state == ' ' else 'built'} {title[:120]}")


def pick(benches, wanted, also=()):
    """The std benches of the wanted keys ('+' behind one: its variants too) and the basics; the longest first, so the pairs end
    together. A key no bench has as its own (link/lag): those that name it second. shared: the first of every subcategory. also: the proofs that don't run by themselves (waiting, looks)."""
    ready = [b for b in benches if b["proof"] in ("proven", "standing", *also)]
    own = {b["key"] for b in ready}
    first = {}
    for b in ready:
        if b["std"]:
            first.setdefault(b["key"], b["label"])

    def asked(b):
        for w in [*wanted, "basics"]:
            name = w.rstrip("+")
            if name == "shared":
                if first.get(b["key"]) == b["label"]:
                    return True
            elif (name in ("all", b["key"], b["key"].split("/")[0]) or name not in own and name in b["keys"]) and (b["std"] or w.endswith("+")):
                return True
        return False

    return sorted((b for b in ready if asked(b)), key=lambda b: (b["solo"], -b["secs"]))


def touched(diff):
    """{(file, function)} of a `git diff -U0`: the function git names for a hunk, or the one the changed lines start. Hunks that
    only change comments or empty lines are left out."""
    out, name, func = set(), None, ""
    head = re.compile(r"([A-Za-z_]\w*)\(")
    for line in diff.splitlines():
        if line.startswith(("+++ ", "--- ")):
            if line[4:] != "/dev/null":
                name = line.split("/")[-1]
        elif line.startswith("@@"):
            m = head.search(line.split("@@", 2)[2])
            func = m[1] if m else ""
        elif line[:1] in "+-" and line[1:].strip() and not line[1:].lstrip().startswith("//"):
            if re.match(r"[+-][A-Za-z_]", line):  # at the margin: a function starts, or a constant, table or struct (the file's own row)
                m = None if line.split("//")[0].rstrip().endswith(";") else head.search(line)
                func = m[1] if m else ""
            out.add((name, func))
    return out


def keys_of(changes, code):
    """({key: [what asks for it]}, [files the map doesn't know]). A row for the function wins over the file's own row."""
    keys, unknown = {}, []
    for name, func in sorted(changes):
        rows = [r for r in code if fnmatch.fnmatch(name, r[0])]
        best = [r for r in rows if r[1] != ["*"] and func and any(fnmatch.fnmatchcase(func, p) for p in r[1])] or [r for r in rows if r[1] == ["*"]]
        if not best:
            unknown.append(name)
        for _, _, ks in best:
            for k in ks:
                if k != "none":
                    keys.setdefault(k, []).append(f"{name}:{func}" if func else name)
    return keys, sorted(set(unknown))


def minutes(rows, pairs):
    side, alone = ([b["secs"] for b in rows if b["solo"] == x] for x in (False, True))
    return (max([sum(side) / pairs, *side]) + sum(alone)) / 60


def learn(secs, path=ROWS):
    """The seconds of runs that passed, into their rows, so the next estimate is right."""
    with open(path, encoding="utf-8") as fh:
        lines = fh.read().split("\n")
    for i, line in enumerate(lines):
        c = line.split(" | ")
        if len(c) == 7 and not line.startswith("#") and c[2] in secs:
            lines[i] = " | ".join([*c[:3], secs[c[2]], *c[4:]])
    with open(path, "w", encoding="utf-8", newline="\n") as fh:
        fh.write("\n".join(lines))


def show(benches):
    for cat in dict.fromkeys(b["key"].split("/")[0] for b in benches):
        rows = [b for b in benches if b["key"].split("/")[0] == cat]
        std, more = ([b for b in rows if b["proof"] in ("proven", "standing") and b["std"] >= least] for least in (True, False))
        print(f"\n{cat}: {len(std)} runs, about {minutes(std, 3):.0f} min on three pairs ({sum(b['proof'] == 'proven' for b in std)} proven); "
              f"with variants {len(more)}, {minutes(more, 3):.0f} min; waiting {sum(b['proof'] == 'waiting' and b['std'] for b in rows)}")
        for key in dict.fromkeys(b["key"] for b in rows):
            print(f"  {key}: " + ", ".join(b["label"] + ("" if b["proof"] == "proven" else f" ({b['proof']})") for b in rows if b["key"] == key and b["std"]))


def check(benches, code):
    """Every row can run and every source file has a place in the map."""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    argv, sys.argv = sys.argv, ["check"]
    import test_extra_copy as t, test_issue11, test_issue11b  # noqa: E401, F401  (the last two add their scenarios to t's)
    sys.argv = argv
    bad, labels, keys = [], [b["label"] for b in benches], {k for b in benches for k in b["keys"]}
    bad += [f"{x}: label used twice" for x in sorted({x for x in labels if labels.count(x) > 1})]
    for b in benches:
        script, *rest = b["cmd"].split()
        if not os.path.exists(os.path.join(ROOT, script)):
            bad.append(f"{b['label']}: no {script}")
        elif re.search(r"test_(extra_copy|issue11b?)\.py$", script) and (not rest or rest[0] not in t.SCENARIOS):
            bad.append(f"{b['label']}: no scenario {rest[:1]}")
        bad += [f"{b['label']}: {k} is no category/subcategory" for k in b["keys"] if k.count("/") != 1]
    src = os.path.join(ROOT, "src", "dll")
    files = [f for f in os.listdir(src) if f.endswith((".cpp", ".hpp", ".inc"))]
    bad += [f"{f}: not in the code map" for f in files if not any(fnmatch.fnmatch(f, r[0]) and r[1] == ["*"] for r in code)]
    bad += [f"code map, {r[0]}: no bench has {k}" for r in code for k in r[2] if k not in ("shared", "none") and k not in keys]
    for name, funcs, _ in code:
        if funcs != ["*"]:
            with open(os.path.join(src, name), encoding="utf-8", errors="replace") as fh:
                words = set(re.findall(r"\w+", fh.read()))
            bad += [f"code map, {name}: no {f} in it" for f in funcs if not fnmatch.filter(words, f)]
    bad += [f"code map: {k} picks nothing" for k in {k for r in code for k in r[2]} - {"none"}
            if not k.startswith("basics/") and len(pick(benches, [k])) == len(pick(benches, []))]
    bugs, todo = bug_keys(), open_bugs()
    bad += [f"TODO {n} has no category (a 'bugs' row in tools/benches.txt)" for n in todo if n not in bugs]
    fake = "+++ b/src/dll/a.cpp\n@@ -1 +1 @@ void Foo(int x) {\n+  y();\n@@ -5 +5 @@ int Z() {\n+  // words\n@@ -9 +9 @@\n+bool Bar() {\n+  z();\n@@ -20 +20 @@ int Z() {\n+constexpr int kA = 1;\n"
    assert touched(fake) == {("a.cpp", "Foo"), ("a.cpp", "Bar"), ("a.cpp", "")}, touched(fake)  # the parser's own tests
    assert keys_of({("a.cpp", "Foo"), ("a.cpp", "Z"), ("b.cpp", "")}, [("a.cpp", ["*"], ["x/1"]), ("a.cpp", ["Q", "Fo*"], ["x/2"])]) == (
        {"x/2": ["a.cpp:Foo"], "x/1": ["a.cpp:Z"]}, ["b.cpp"])
    print("\n".join(bad) or f"OK: {len(benches)} benches, {len(code)} rows in the code map, {len(todo)} open bugs sorted")
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=("show", "bugs", "pick", "check"))
    ap.add_argument("keys", nargs="*"), ap.add_argument("--since"), ap.add_argument("--fixes", default="", help="TODO numbers, with commas between")
    ap.add_argument("--waiting", action="store_true"), ap.add_argument("--films", action="store_true")
    ap.add_argument("--run", action="store_true"), ap.add_argument("--pairs", type=int, default=3)
    ap.add_argument("--dll", default=os.path.join(ROOT, "build", "Release", "kh2coop.dll")), ap.add_argument("--out")
    a = ap.parse_args()
    benches, code = load()
    if a.what == "check":
        return check(benches, code)
    if a.what == "show":
        return show(benches)
    if a.what == "bugs":
        return show_bugs(benches)
    wanted = list(a.keys)
    own, bugs, of_bugs = {b["key"] for b in benches}, bug_keys(), []
    for n in a.fixes.replace(",", " ").split():
        if n not in bugs:
            raise SystemExit(f"{n} has no category: add it to a 'bugs' row in tools/benches.txt")
        print(f"{n}: {', '.join(k + ('' if k in own else ' (no test yet)') for k in bugs[n])}")
        of_bugs += [k for k in bugs[n] if k in own]
    wanted += of_bugs
    if a.since:
        diff = subprocess.run(["git", "diff", "-U0", "--no-renames", a.since, "--", "src/dll"], cwd=ROOT, capture_output=True, text=True,
                              encoding="utf-8", errors="replace", check=True).stdout
        new = subprocess.run(["git", "ls-files", "-o", "--exclude-standard", "--", "src/dll"], cwd=ROOT, capture_output=True, text=True,
                             check=True).stdout.split("\n")
        changes = touched(diff) | {(f.split("/")[-1], "") for f in new if f}
        why, unknown = keys_of(changes, code)
        for k, froms in sorted(why.items()):
            print(f"{k}: because of {', '.join(froms[:6])}{' ...' if len(froms) > 6 else ''}")
        if unknown:
            print(f"NOT IN THE CODE MAP, so the cross-section: {', '.join(unknown)}")
        quiet = {f"{n}:{f}" if f else n for n, f in changes if n not in unknown} - {x for froms in why.values() for x in froms}
        if quiet:
            print(f"asks for no bench (is that right?): {', '.join(sorted(quiet))}")
        wanted += list(why) + (["shared"] if unknown else [])
    known = {k for b in benches for k in (*b["keys"], b["key"].split("/")[0])} | {"all", "shared"}
    wrong = [k for k in wanted if k.rstrip("+") not in known]
    if wrong or not (wanted or a.since or a.fixes):
        raise SystemExit(f"no such category: {', '.join(wrong)}" if wrong else "nothing to pick: name a category, or --since a version")
    rows = pick(benches, wanted, ["waiting"] * a.waiting + ["looks"] * a.films)
    ahead = {b["label"] for b in pick(benches, of_bugs)} if a.fixes else set()  # what a test zip waits for
    rows.sort(key=lambda b: (b["solo"], b["label"] not in ahead))  # stable: the longest first in each part; the batch plays solo last
    for b in rows:
        print(f"  {b['label']:24} {b['secs']:4} s  {'' if b['proof'] == 'proven' else '(' + b['proof'] + ') '}{b['shows'][:150]}")
    print(f"{len(rows)} runs, about {minutes(rows, a.pairs):.0f} min on {a.pairs} pair(s)")
    if 0 < len(ahead) < len(rows):
        print(f"first the bugs' own categories: {len(ahead)} runs, about {minutes([b for b in rows if b['label'] in ahead], a.pairs):.0f} min")
    if not a.run:
        return 0
    if a.dll == ap.get_default("dll"):  # another --dll is an old version on purpose
        import package_friend
        if old := package_friend.stale():
            raise SystemExit(f"build first (py tools/deploy.py --build-only): {old}")
    out = a.out or os.path.join(ROOT, "build", "bench", "sets", time.strftime("%m%d_%H%M"))
    os.makedirs(out, exist_ok=True)
    stem = os.path.splitext(os.path.basename(a.dll))[0]
    with open(os.path.join(out, "_list.txt"), "w", encoding="utf-8") as fh:
        fh.writelines(f"{stem} | {b['label']} | {b['cmd']}{' | solo' * b['solo']}\n" for b in rows)
    print(f"results in {out}", flush=True)
    done = {}
    batch = subprocess.Popen([sys.executable, os.path.join(ROOT, "tools", "bench_batch.py"), os.path.join(out, "_list.txt"),
                              os.path.dirname(os.path.abspath(a.dll)), out, "--pairs", str(a.pairs)], cwd=ROOT, stdout=subprocess.PIPE, text=True)
    signal.signal(signal.SIGINT, signal.SIG_IGN)  # Ctrl+C is the batch's: it ends its runs and puts the DLL back; we read on
    for line in batch.stdout:
        print(line, end="", flush=True)
        m = re.match(r"\S+ (\S+): exit (\S+) \((\d+) s", line)
        if m:
            done[m[1]] = (m[2], m[3])
    batch.wait()
    learn({k: secs for k, (code_, secs) in done.items() if code_ == "0"})
    failed = [k for k, (code_, _) in done.items() if code_ != "0"]
    print(f"{len(done) - len(failed)} of {len(rows)} passed" + (f"; look at: {', '.join(failed)}" if failed else ""))
    return 1 if failed or len(done) < len(rows) else batch.returncode


if __name__ == "__main__":
    sys.exit(main())
