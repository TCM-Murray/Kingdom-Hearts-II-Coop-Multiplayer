"""Make the small update zip between two packages: only the files that changed (about 1 MB instead of 73).

Usage: py tools/package_update.py <old kh2-coop-release zip> <new kh2-coop-release zip>

Writes kh2-coop-update-<old>-to-<new>.zip beside the new one, with its own HOW TO UPDATE.txt: INSTALL.txt says to delete
the old folder first, which with this zip would lose every file it doesn't hold. The host's save is never in it.
"""
import pathlib
import re
import sys
import zipfile

HOW_TO = """KH2 Coop: small update from {old} to {new}
=====================================================================

Only for a PC that has {old} now (F3 in the game shows the version). With any other
version, or for a first install, use the full package: kh2-coop-release-{new}.zip.

1. Close the game.
2. Copy the "KH2 Coop" folder from here into <OpenKH folder>\\mods\\kh2\\ and let Windows
   replace the files. Do NOT delete the old folder first: this zip holds only the files
   that changed.
3. {ini}
4. In Mods Manager keep "KH2 Coop" ticked and at the top of the list, then click Build.
5. Start the game as usual. F3 now shows {new}, the same on both PCs.

"""
INI = {True: 'Copy kh2coop.ini over the old one next to "KINGDOM HEARTS II FINAL MIX.exe". It\n'
             "   connects through Steam; for Radmin VPN set PEER=local, LOCAL_IP and JOIN_CODE in it again.",
       False: "Your kh2coop.ini stays as it is: the settings didn't change."}


def files(path):
    """The zip's files by their path under its one top folder: {path: (CRC, size)}."""
    with zipfile.ZipFile(path) as z:
        return {i.filename.split("/", 1)[1]: (i.CRC, i.file_size) for i in z.infolist() if not i.is_dir()}


def left_out(name):
    return name == "INSTALL.txt" or name.startswith("host-save/")


def make(old_zip, new_zip):
    old_v, new_v = (re.fullmatch(r"kh2-coop-release-(.+)\.zip", p.name)[1] for p in (old_zip, new_zip))
    old, new = files(old_zip), files(new_zip)
    gone = sorted(n for n in old if n not in new and not left_out(n))
    if gone:
        raise SystemExit(f"no small update: {new_v} no longer has {gone}, and copying over can't remove them. Send the full package.")
    changed = sorted(n for n in new if old.get(n) != new[n] and not left_out(n))
    name = f"kh2-coop-update-{old_v}-to-{new_v}"
    out = new_zip.with_name(name + ".zip")
    with zipfile.ZipFile(new_zip) as src, zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        top = f"kh2-coop-release-{new_v}/"
        install = src.read(top + "INSTALL.txt").decode("utf-8").replace("\r\n", "\n")
        news = install[install.index("New in this version"):install.index("Your own settings (")]
        how_to = HOW_TO.format(old=old_v, new=new_v, ini=INI["kh2coop.ini" in changed]) + news
        z.writestr(f"{name}/HOW TO UPDATE.txt", how_to.replace("\n", "\r\n"))
        for n in changed:
            z.writestr(f"{name}/{n}", src.read(top + n))
    got = files(out)
    got.pop("HOW TO UPDATE.txt")
    keep = lambda d: {n: v for n, v in d.items() if not left_out(n)}
    assert keep({**old, **got}) == keep(new), "old package + update isn't the new package"
    print(f"{out} {out.stat().st_size / 1e6:.2f} MB: {changed}")
    with zipfile.ZipFile(out) as z:
        if "kh2coop.ini" in changed and re.search(rb"^(STEAM_ID|LOCAL_IP)=\S", z.read(f"{name}/kh2coop.ini"), re.M):
            print("its kh2coop.ini holds a connection: only for the other player")
    return out


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    make(pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]))
