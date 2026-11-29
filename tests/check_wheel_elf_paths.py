"""Check ELF loader search paths in final Linux wheels without loading binaries."""
import argparse
import posixpath
import re
import struct
import zipfile


def loader_paths(data):
    if data[4:6] != b"\x02\x01":
        raise ValueError("expected little-endian ELF64")
    phoff = struct.unpack_from("<Q", data, 32)[0]
    phsize, count = struct.unpack_from("<HH", data, 54)
    headers = [
        struct.unpack_from("<II6Q", data, phoff + i * phsize)
        for i in range(count)
    ]
    for kind, _, offset, _, _, size, _, _ in headers:
        if kind != 2:  # PT_DYNAMIC
            continue
        entries = []
        for tag, value in struct.iter_unpack("<qQ", data[offset:offset + size]):
            if tag == 0:
                break
            entries.append((tag, value))
        paths = [(tag, value) for tag, value in entries if tag in (15, 29)]
        if not paths:
            continue
        strings = next(value for tag, value in entries if tag == 5)  # DT_STRTAB
        length = next(value for tag, value in entries if tag == 10)  # DT_STRSZ
        load = next(
            ph for ph in headers
            if ph[0] == 1 and ph[3] <= strings and strings + length <= ph[3] + ph[5]
        )
        start = load[2] + strings - load[3]
        for tag, value in paths:
            if value >= length:
                raise ValueError("invalid dynamic string offset")
            end = data.index(b"\0", start + value, start + length)
            yield ("RPATH" if tag == 15 else "RUNPATH", data[start + value:end])


def invalid_entry(member, entry):
    if not entry:
        return "empty entry"
    if entry.startswith(b"/"):
        return "absolute entry"
    match = re.fullmatch(rb"(?:\$ORIGIN|\$\{ORIGIN\})(?:/([A-Za-z0-9._/-]*))?", entry)
    if not match:
        return "entry is not a literal ORIGIN-relative path"
    target = posixpath.normpath(
        posixpath.join(posixpath.dirname(member), (match[1] or b"").decode("ascii"))
    )
    if target.startswith(("../", "/")) or target == "..":
        return "entry escapes the wheel layout"
    return None


def check_wheel(wheel):
    elf_count = 0
    failures = []
    with zipfile.ZipFile(wheel) as archive:
        for member in archive.infolist():
            with archive.open(member) as binary:
                magic = binary.read(4)
                if magic != b"\x7fELF":
                    continue
                elf_count += 1
                try:
                    for tag, path in loader_paths(magic + binary.read()):
                        for entry in path.split(b":"):
                            reason = invalid_entry(member.filename, entry)
                            if reason:
                                failures.append(f"{member.filename}: {tag}: {reason}")
                except (ValueError, struct.error, StopIteration):
                    failures.append(f"{member.filename}: malformed or unsupported ELF")
    if not elf_count:
        failures.append("no ELF members found")
    print(f"{wheel.name}: {elf_count} ELF, {len(failures)} violations", flush=True)
    for failure in failures:
        print(f"  {failure}")
    return not failures


def main():
    from pathlib import Path

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("wheel", type=Path, nargs="+")
    args = parser.parse_args()
    results = [check_wheel(wheel) for wheel in args.wheel]
    return 0 if all(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
