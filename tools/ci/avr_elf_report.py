#!/usr/bin/env python3
"""Report AVR ELF Flash/SRAM sections without host avr-size dependencies."""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path


def sections(path: Path) -> dict[str, tuple[int, int, int]]:
    data = path.read_bytes()
    if len(data) < 52 or data[:4] != b"\x7fELF":
        raise ValueError(f"{path}: not an ELF file")
    if data[4] != 1 or data[5] != 1:
        raise ValueError(f"{path}: expected ELF32 little-endian AVR output")
    shoff = struct.unpack_from("<I", data, 32)[0]
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 46)
    if shentsize < 40 or shnum == 0 or shstrndx >= shnum:
        raise ValueError(f"{path}: invalid ELF section table")
    headers = []
    for i in range(shnum):
        off = shoff + i * shentsize
        if off + 40 > len(data):
            raise ValueError(f"{path}: truncated section table")
        headers.append(struct.unpack_from("<IIIIIIIIII", data, off))
    names_hdr = headers[shstrndx]
    names = data[names_hdr[4]:names_hdr[4] + names_hdr[5]]
    result = {}
    for h in headers:
        name_off, section_type, flags, _addr, _offset, size, *_ = h
        if name_off >= len(names):
            continue
        end = names.find(b"\0", name_off)
        if end < 0:
            continue
        name = names[name_off:end].decode("ascii", errors="replace")
        result[name] = (size, flags, section_type)
    return result


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--sram", type=int, default=8192)
    parser.add_argument("--limit", type=int, default=6144)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("elfs", nargs="+")
    args = parser.parse_args()
    lines = []
    failed = False
    elf_inputs = [Path(item) for item in args.elfs if item.endswith(".elf")]
    if not elf_inputs:
        parser.error("no .elf input was provided")
    for path in elf_inputs:
        sec = sections(path)
        size = {name: sec.get(name, (0, 0, 0))[0] for name in
                (".text", ".data", ".bss", ".noinit", ".rodata", ".eeprom")}
        non_flash = {".eeprom", ".fuse", ".lock", ".signature"}
        flash = sum(
            section_size
            for name, (section_size, flags, section_type) in sec.items()
            if flags & 0x2 and section_type == 1 and name not in non_flash
        )
        static_sram = size[".data"] + size[".bss"] + size[".noinit"]
        lines.extend([
            f"ELF: {path.name}",
            f"Flash bytes (all allocated PROGBITS sections): {flash}",
            f"Static SRAM bytes (.data + .bss + .noinit): {static_sram} / {args.sram}",
            f"SRAM remaining before stack/heap: {args.sram - static_sram}",
            "Sections: " + ", ".join(f"{k}={v}" for k, v in size.items()),
            "",
        ])
        if static_sram > args.limit:
            lines.append(f"ERROR: static SRAM {static_sram} exceeds limit {args.limit}")
            failed = True
    args.output.write_text("\n".join(lines), encoding="utf-8")
    sys.stdout.write("\n".join(lines))
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
