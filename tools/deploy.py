"""Build kh2coop.dll and install it as the "KH2 Coop" OpenKH mod.

Usage: py tools/deploy.py

The mod's own files (package_friend.py's mod_files: the DLL, the tool that makes the game's files, mod.yml...) go to two places:
  1. <openkh>/mods/kh2/KH2-Coop/      the mod source; Mods Manager "Build" copies it from here
  2. <openkh>/mod/kh2/                the built output Panacea loads from, so a change works on the next game start without a
                                      Build
Then that tool (tools/make_roxas/Prepare.cs) runs here as at a player's first start: it makes Roxas, the label pictures and
the motion sets from the game's extracted files, when it or they changed, and puts them in the built output.
openkh_mod/cmd_other_sora.yml (TODO 3.17's two target-row commands) is a patch of the game's 03system.bin: only a
Mods Manager Build makes it, so the built output can't get it from here (a reminder is printed when it's missing).
"""
import hashlib
import pathlib
import shutil
import subprocess

from package_friend import NAME, mod_files

ROOT = pathlib.Path(__file__).resolve().parent.parent
OPENKH = pathlib.Path(r"D:\SteamLibrary\steamapps\common\KINGDOM HEARTS openkh")
CMAKE = pathlib.Path(r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
                     r"\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe")

subprocess.run([CMAKE, "-S", ROOT, "-B", ROOT / "build", "-G", "Visual Studio 17 2022", "-A", "x64"],
               check=True, stdout=subprocess.DEVNULL)
subprocess.run([CMAKE, "--build", ROOT / "build", "--config", "Release"], check=True)
dll = ROOT / "build" / "Release" / "kh2coop.dll"
# This build's symbols, kept by its hash (the F3 panel's "build", the log and INSTALL.txt have it): they fit no other build.
symbols = ROOT / "build" / "symbols" / hashlib.sha256(dll.read_bytes()).hexdigest()[:12]
symbols.mkdir(parents=True, exist_ok=True)
shutil.copy2(dll, symbols / dll.name)
shutil.copy2(dll.with_suffix(".pdb"), symbols / "kh2coop.pdb")

subprocess.run(["dotnet", "build", ROOT / "tools" / "make_roxas", "-c", "Release", "-v", "q", "--nologo"], check=True, stdout=subprocess.DEVNULL)

mods, built = OPENKH / "mods" / "kh2", OPENKH / "mod" / "kh2"
# KH2-Coop: the folder the zip's install makes. "KH2 Coop": the one copied by hand before 2026-12-25, as long as only that is there.
mod_src = mods / ("KH2 Coop" if (mods / "KH2 Coop").is_dir() and not (mods / NAME).is_dir() else NAME)
files = mod_files()
for rel, src in files.items():
    (mod_src / rel).parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, mod_src / rel)
print(f"mod source -> {mod_src} ({len(files)} files)")

if built.is_dir():
    for rel, src in files.items():  # where mod.yml puts them; the others are for a Build
        folder = "coop_prepare" if rel.startswith("prepare/") else "dll" if rel in ("kh2coop.dll", "kh2coop.ini", "cutscene_moves.txt") else ""
        if not folder:
            continue
        (built / folder).mkdir(exist_ok=True)
        try:
            shutil.copy2(src, built / folder / src.name)
        except PermissionError:
            raise SystemExit(f"built output: {src.name} is in use (game running?); close the game and deploy again")
    print(f"built output -> {built}")
    ready = built / "coop_prepare/ready.txt"
    listed = lambda: {l.split(" ", 1)[1] for l in ready.read_text(encoding="utf-8").splitlines()} if ready.exists() else set()
    before = listed()
    ready.unlink(missing_ok=True)  # as a Build does: with it the tool stops at "all in place", even a changed tool
    subprocess.run(["dotnet", built / "coop_prepare/PrepareFiles.dll", "prepare", built], check=True)
    if after := listed():
        for name in before - after:  # made by the version before, not by this one; a Build starts from an empty folder
            (built / name).unlink(missing_ok=True)
            print(f"no longer ours, removed: {name}")
    print(f"game files -> {len(ready.read_text().splitlines())} in place")
    patch = ROOT / "openkh_mod" / "cmd_other_sora.yml"
    system = built / "03system.bin"
    if not system.exists() or system.stat().st_mtime < patch.stat().st_mtime:
        print("REMINDER: Mods Manager > Build once: the other Sora's target row needs KH2 Coop's 03system.bin patch")
