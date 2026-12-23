"""Reads a crash line's address in our DLL as a function, a file and a line.

Usage: py tools/crash_symbol.py <build> <address> [<address> ...]
  build    the start of the build's hash: the log's "kh2coop.dll sha256 ..." or the F3 panel's "Build" (8 digits do)
  address  kh2coop.dll+0x11D10, +0x11D10 or 0x11D10, as the log writes it
Only builds made by tools/deploy.py since 2026-12-23 have symbols (build/symbols/<hash>/).
"""
import ctypes
import pathlib
import sys
from ctypes import wintypes as wt

SYMBOLS = pathlib.Path(__file__).resolve().parent.parent / "build" / "symbols"
BASE = 0x180000000


class SymbolInfo(ctypes.Structure):
    _fields_ = [("SizeOfStruct", wt.ULONG), ("TypeIndex", wt.ULONG), ("Reserved", ctypes.c_uint64 * 2),
                ("Index", wt.ULONG), ("Size", wt.ULONG), ("ModBase", ctypes.c_uint64), ("Flags", wt.ULONG),
                ("Value", ctypes.c_uint64), ("Address", ctypes.c_uint64), ("Register", wt.ULONG), ("Scope", wt.ULONG),
                ("Tag", wt.ULONG), ("NameLen", wt.ULONG), ("MaxNameLen", wt.ULONG), ("Name", ctypes.c_char * 512)]


class Line(ctypes.Structure):
    _fields_ = [("SizeOfStruct", wt.DWORD), ("Key", ctypes.c_void_p), ("LineNumber", wt.DWORD),
                ("FileName", ctypes.c_char_p), ("Address", ctypes.c_uint64)]


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    build = sys.argv[1].lower().rstrip(".")
    found = [d for d in SYMBOLS.glob("*") if d.name.startswith(build) or build.startswith(d.name)]
    if len(found) != 1:
        raise SystemExit(f"{len(found)} builds with symbols match {build!r} in {SYMBOLS}")
    dbg, me = ctypes.WinDLL("dbghelp", use_last_error=True), wt.HANDLE(1)
    dbg.SymLoadModuleEx.restype = ctypes.c_uint64
    dbg.SymLoadModuleEx.argtypes = [wt.HANDLE, wt.HANDLE, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_uint64, wt.DWORD,
                                    ctypes.c_void_p, wt.DWORD]
    dbg.SymFromAddr.argtypes = [wt.HANDLE, ctypes.c_uint64, ctypes.POINTER(ctypes.c_uint64), ctypes.POINTER(SymbolInfo)]
    dbg.SymGetLineFromAddr64.argtypes = [wt.HANDLE, ctypes.c_uint64, ctypes.POINTER(wt.DWORD), ctypes.POINTER(Line)]
    dbg.SymSetOptions(0x2 | 0x10)  # undecorated names, line numbers
    folder = str(found[0]).encode()
    if not dbg.SymInitialize(me, folder, False) or not dbg.SymLoadModuleEx(
            me, None, folder + b"\\kh2coop.dll", None, BASE, 0, None, 0):
        raise SystemExit(f"the symbols in {found[0]} cannot be read (error {ctypes.get_last_error()})")
    for text in sys.argv[2:]:
        rva = int(text.rsplit("+", 1)[-1], 16)
        info, line = SymbolInfo(), Line()
        info.SizeOfStruct, info.MaxNameLen, line.SizeOfStruct = 88, 511, ctypes.sizeof(Line)
        past, column = ctypes.c_uint64(), wt.DWORD()
        name = (f"{info.Name.decode()}+0x{past.value:X}"
                if dbg.SymFromAddr(me, BASE + rva, ctypes.byref(past), ctypes.byref(info)) else "?")
        where = (f"{pathlib.Path(line.FileName.decode()).name}:{line.LineNumber}"
                 if dbg.SymGetLineFromAddr64(me, BASE + rva, ctypes.byref(column), ctypes.byref(line)) else "no line")
        print(f"+0x{rva:X}  {name}  {where}")


if __name__ == "__main__":
    main()
