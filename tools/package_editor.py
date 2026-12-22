"""Makes the cutscene editor to download (TODO 5.42): dist/cutscene-editor-<commit>.zip, one program that knows no folder of
this PC, its README, and lists made from the game's files (numbers and names only). No game file and no part of OpenKH goes in.
Usage: py tools/package_editor.py"""
import pathlib
import re
import shutil
import subprocess
import zipfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
SRC, WORK = ROOT / "tools" / "scene_editor", ROOT / "build" / "editor_package"
NAME = "Cutscene editor"


def main():
    shutil.rmtree(WORK, ignore_errors=True)
    src, out = WORK / "src", WORK / NAME
    src.mkdir(parents=True)
    for f in [*SRC.glob("*.cs"), SRC / "SceneEditor.csproj"]:
        shutil.copy2(f, src)
    subprocess.run(["dotnet", "publish", src / "SceneEditor.csproj", "-c", "Release", "-r", "win-x64", "--self-contained", "false",
                    "-p:Packed=1", f"-p:AssemblyName={NAME}", "-p:OutputType=WinExe", "-p:PublishSingleFile=true", "-p:EnableSingleFileAnalyzer=false", "-p:DebugType=none",
                    "-p:PathMap=" + str(src) + "=editor", "-o", out, "-v", "quiet", "--nologo"], check=True)
    for f in ("rooms.txt", "overlaps.txt", "README.txt"):
        shutil.copy2(SRC / f, out)
    shutil.copy2(ROOT / "openkh_mod" / "cutscene_moves.txt", out / "cutscene_moves_start.txt")
    shutil.copy2(ROOT / "LICENSE", out / "LICENSE.txt")
    want = {f"{NAME}.exe", "rooms.txt", "overlaps.txt", "README.txt", "cutscene_moves_start.txt", "LICENSE.txt"}
    got = {str(p.relative_to(out)) for p in out.rglob("*") if p.is_file()}
    if got != want:
        raise SystemExit(f"not the files expected: {sorted(got ^ want)}")
    # nothing of this PC: its folders, the Windows user's name
    private = [str(ROOT), str(pathlib.Path.home()), pathlib.Path.home().name, "SteamLibrary\\steamapps\\common\\KINGDOM HEARTS openkh"]
    for f in out.iterdir():
        data = f.read_bytes().lower()
        for word in private:
            if any(re.search(rb"(?<![a-z])" + re.escape(word.lower().encode(code)), data) for code in ("utf-8", "utf-16-le")):
                raise SystemExit(f"{f.name} has something of this PC in it: package not made")
    commit = subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, capture_output=True, text=True, check=True).stdout.strip()
    if subprocess.run(["git", "status", "--porcelain", "--", SRC, ROOT / "openkh_mod" / "cutscene_moves.txt"], cwd=ROOT, capture_output=True, text=True).stdout:
        commit += "-uncommitted"
    (ROOT / "dist").mkdir(exist_ok=True)
    zipped = ROOT / "dist" / f"cutscene-editor-{commit}.zip"
    with zipfile.ZipFile(zipped, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(out.iterdir()):
            z.write(f, f"{NAME}/{f.name}")
    print(f"{zipped}  ({zipped.stat().st_size / 1024:.0f} KB)")


if __name__ == "__main__":
    main()
