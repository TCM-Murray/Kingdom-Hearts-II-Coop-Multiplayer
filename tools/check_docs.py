#!/usr/bin/env python3
"""Check that the project's documents keep their shape.

Run from anywhere:  py tools/check_docs.py  (add --strict to turn warnings into errors)

Errors (exit 1): a broken table, a duplicate or badly marked TODO item, README counts that
don't match TODO.md, a VERIFIED_OFFSETS lead out of its form or without 'Source:' / 'To verify:',
an entry that ends with a cut mark.  Warnings (exit 0): files over their size budget, TODO items or
VERIFIED_OFFSETS cells and entries that run long, run details in an entry (log names, timestamps,
DLL hashes), 'reaction command', code constants with no entry in VERIFIED_OFFSETS.md.
"""
import re, sys, glob
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# VERIFIED_OFFSETS: one file that grows with the findings (user, 2026-11-10); the per-entry limits are the rule, this
# budget only flags unusual growth (the short rewrite left it at ~460 KB for ~740 entries)
BUDGET_KB = {"README.md": 15, "TODO.md": 60, "VERIFIED_OFFSETS.md": 600}
TODO_ITEM_MAX = 500          # characters per item line (about four rendered lines)
VO_CELL_MAX = 300            # characters per cell in the keyed sections
NOT_ADDRESSES = {"kPoolSize", "kLine"}  # sizes that look like exe offsets (event_block.cpp, form_look.cpp)
# sections 5 and 6 (CLAUDE.md entry format, 2026-11-10): only the field-layout limits are checked, since a script can't
# tell a layout from a long entry; the 300 / 450 limit for the rest is the writer's job (user's pick, 2026-11-10)
ENTRY_MAX = {"finding": 600, "how verified": 100, "lead": 700}
CUT_MARK = re.compile("\u2026[*`)\\]'\"]*\\s*$")
RUN_DETAILS = [(re.compile(r"kh2coop_\d+"), "a log file name"), (re.compile(r"\b\d\d:\d\d:\d\d\b"), "a timestamp"),
               (re.compile(r"`[0-9a-f]{12}`"), "a DLL hash"), (re.compile(r"(?i)\breaction command"), "'reaction command' (say RC)")]
WEIGHT = {"P0": 3, "P1": 2, "P2": 1}

errors, warnings = [], []

def read(name):
    return (ROOT / name).read_text(encoding="utf-8")

def cells(line):
    """Split a markdown table row, honouring backticks and escaped pipes."""
    out, cur, tick, i = [], [], False, 0
    while i < len(line):
        ch = line[i]
        if ch == "\\" and i + 1 < len(line) and line[i + 1] == "|":
            cur.append("|"); i += 2; continue
        if ch == "`": tick = not tick
        if ch == "|" and not tick: out.append("".join(cur).strip()); cur = []
        else: cur.append(ch)
        i += 1
    out.append("".join(cur).strip())
    return out[1:-1]

def check_tables(name, text):
    expect = None
    for n, line in enumerate(text.split("\n"), 1):
        if line.startswith("|---"):
            expect = len(cells(text.split("\n")[n - 2])); continue
        if line.startswith("|") and expect is not None:
            if len(cells(line)) != expect:
                errors.append("%s:%d: table row has %d cells, header has %d" % (name, n, len(cells(line)), expect))
        elif not line.startswith("|"):
            expect = None

def check_sizes():
    for name, kb in BUDGET_KB.items():
        size = (ROOT / name).stat().st_size / 1024
        if size > kb:
            warnings.append("%s is %.0f KB, budget %d KB: time to trim (snapshot to docs/ first)" % (name, size, kb))

def todo_counts(text):
    counts = {p: {"done": 0, "built": 0, "open": 0} for p in WEIGHT}
    done_w = total_w = 0.0
    seen = set()
    for n, line in enumerate(text.split("\n"), 1):
        m = re.match(r"^\s*- \[(.)\] (~~)?\*\*(\d+\.\d+[a-z]?)\s*(P0|P1|P2|P0/P1)?", line)
        if not m:
            if re.match(r"^\s*- \[", line):
                errors.append("TODO.md:%d: item line doesn't follow '- [ ] **N.N P0. Title.**'" % n)
            continue
        mark, struck, num, pri = m.groups()
        if mark not in " x~":
            errors.append("TODO.md:%d: marker '[%s]' is not one of [ ] [~] [x]" % (n, mark))
        if num in seen:
            errors.append("TODO.md:%d: item %s appears twice" % (n, num))
        seen.add(num)
        if len(line) > TODO_ITEM_MAX:
            warnings.append("TODO.md:%d: item %s is %d characters (max %d): move the story to MODLOG / TODO_HISTORY" % (n, num, len(line), TODO_ITEM_MAX))
        if struck or not pri:
            continue
        pri = "P0" if pri == "P0/P1" else pri
        state = {" ": "open", "x": "done", "~": "built"}[mark]
        counts[pri][state] += 1
        total_w += WEIGHT[pri]
        done_w += WEIGHT[pri] * {"done": 1, "built": 0.5, "open": 0}[state]
    return counts, (100 * done_w / total_w if total_w else 0)

def check_readme(counts, pct):
    text = read("README.md")
    for pri, label in (("P0", "P0 (blocks"), ("P1", "P1 (needed"), ("P2", "P2 (polish")):
        m = re.search(r"^\| " + re.escape(label) + r"[^|]*\| *(\d+) *\| *(\d+) *\| *(\d+) *\|", text, re.M)
        if not m:
            errors.append("README.md: no progress-table row starting with '%s'" % label); continue
        got = tuple(int(x) for x in m.groups())
        want = (counts[pri]["done"], counts[pri]["built"], counts[pri]["open"])
        if got != want:
            errors.append("README.md: %s row says %s, TODO.md counts %s (done / built / open)" % (pri, got, want))
    m = re.search(r"\*\*Progress: about (\d+)%\*\*", text)
    if m and abs(int(m.group(1)) - round(pct)) > 1:
        errors.append("README.md: progress says %s%%, TODO.md weighs %.0f%%" % (m.group(1), pct))

def check_entries(text):
    """Sections 5 and 6 in the short form: a broken entry is an error, a long one or a run detail a warning."""
    section = ""
    for n, line in enumerate(text.split("\n"), 1):
        if line.startswith("## "):
            section = line[:5]; continue
        if section == "## 5." and re.match(r"^\| F\d+ \|", line):
            c = cells(line)
            if len(c) != 4: continue   # check_tables reports it
            key, parts = c[0], [("finding", c[1]), ("how verified", c[2])]
        elif section == "## 6." and line.startswith("- "):
            m = re.match(r"^- \*\*.+?:\*\* \((L\d+)\): (.+)$", line)
            if not m:
                errors.append("VERIFIED_OFFSETS.md:%d: a lead not in the form '- **<title>:** (L<n>): <claim>. Source: ... To verify: ...'" % n); continue
            key, parts = m.group(1), [("lead", m.group(2))]
            if not m.group(2).startswith("Confirmed") and ("Source:" not in m.group(2) or "To verify:" not in m.group(2)):
                errors.append("VERIFIED_OFFSETS.md:%d: %s has no 'Source:' or no 'To verify:'" % (n, key))
        else:
            continue
        for kind, s in parts:
            if CUT_MARK.search(s):
                errors.append("VERIFIED_OFFSETS.md:%d: %s ends with a cut mark: write it in full from the history" % (n, key))
            if len(s) > ENTRY_MAX[kind]:
                warnings.append("VERIFIED_OFFSETS.md:%d: %s's %s is %d characters (max %d)" % (n, key, kind, len(s), ENTRY_MAX[kind]))
        for rx, what in RUN_DETAILS:
            hit = rx.search(line)
            if hit:
                warnings.append("VERIFIED_OFFSETS.md:%d: %s has %s (%s): run details go to MODLOG" % (n, key, what, hit.group(0)))

def check_offsets():
    text = read("VERIFIED_OFFSETS.md")
    check_tables("VERIFIED_OFFSETS.md", text)
    check_entries(text)
    # long cells in the keyed sections (1 to 4)
    section = ""
    for n, line in enumerate(text.split("\n"), 1):
        if line.startswith("## "): section = line
        if section[:5] in ("## 1.", "## 2.", "## 3.", "## 4.") and line.startswith("| ") and not line.startswith("| Address") and not line.startswith("| Field") and not line.startswith("| Item"):
            for c in cells(line):
                if len(c) > VO_CELL_MAX:
                    warnings.append("VERIFIED_OFFSETS.md:%d: a cell is %d characters (max %d): keep the fact, point to the history" % (n, len(c), VO_CELL_MAX)); break
    # every exe+ constant the DLL names must have an entry: a keyed row, a mention in sections 1 to 6,
    # or an address-index row that points at entries ("Mentioned in" not "none"). Index rows that say
    # "none" and the Gaps list are made from the code's constants and don't count.
    head, _, tail = text.partition("\n## 7. Address index")
    tail = tail.split("\n## Gaps")[0]
    text = head + "\n" + "\n".join(l for l in tail.split("\n") if l.startswith("| ") and not l.rstrip().endswith("| none |"))
    for f in sorted(glob.glob(str(ROOT / "src" / "dll" / "*.cpp")) + glob.glob(str(ROOT / "src" / "dll" / "*.hpp"))):
        src = Path(f).read_text(encoding="utf-8", errors="replace")
        # every name a declaration gives, 'constexpr T kA = 0x41F768, kB = 0x42EE60;' included (it missed those lines)
        decls = re.finditer(r"constexpr\s+[\w:<>\s\*]+?\b(k\w+\s*=[^;{]*);", src)
        for m in (n for d in decls for n in re.finditer(r"\b(k\w+)\s*=\s*0x([0-9A-Fa-f]{5,7})\s*(?=,|$)", d.group(1))):
            addr = int(m.group(2), 16)
            if addr < 0x100000 or m.group(1) in NOT_ADDRESSES: continue
            if not re.search(r"exe\s*\+\s*0x0*%X\b" % addr, text, re.I):
                warnings.append("VERIFIED_OFFSETS.md: no entry for exe+0x%X (%s in %s)" % (addr, m.group(1), Path(f).name))

def main():
    strict = "--strict" in sys.argv
    check_sizes()
    todo = read("TODO.md")
    check_tables("TODO.md", todo)
    counts, pct = todo_counts(todo)
    check_tables("README.md", read("README.md"))
    check_readme(counts, pct)
    check_offsets()
    for w in warnings: print("warning:", w)
    for e in errors: print("ERROR:", e)
    print("TODO counts: " + ", ".join("%s %d/%d/%d" % (p, c["done"], c["built"], c["open"]) for p, c in counts.items()) + " (done/built/open), %.0f%% weighted" % pct)
    bad = errors or (strict and warnings)
    print("check_docs: %s (%d errors, %d warnings)" % ("FAIL" if bad else "OK", len(errors), len(warnings)))
    sys.exit(1 if bad else 0)

if __name__ == "__main__":
    main()
