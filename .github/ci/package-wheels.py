"""Package the CI-built runtime pair with a source-bound local version."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import sys

from packaging.utils import parse_wheel_filename


def wheel_command(*args):
    subprocess.run([sys.executable, "-m", "wheel", *map(str, args)], check=True)


def unpack(wheel, scratch):
    dist, version, _, _ = parse_wheel_filename(wheel.name)
    wheel_command("unpack", wheel, "--dest", scratch)
    return scratch / f"{dist.replace('-', '_')}-{version}"


def pack(tree, suffix, output, dependencies=None):
    info, = tree.glob("*.dist-info")
    metadata = info / "METADATA"
    contents = metadata.read_text(encoding="utf-8")
    headers, sep, body = contents.partition("\n\n")
    version = re.search(r"^Version: (\S+)$", headers, flags=re.MULTILINE)
    if not version or "+" in version[1]:
        raise ValueError(f"Expected an unlabelled version in {info.name}")
    labelled = version[1] + suffix
    headers = re.sub(r"^Version: .*$", f"Version: {labelled}", headers, flags=re.MULTILINE)
    if dependencies is not None:
        headers = re.sub(r"^Requires-Dist: (?:netgen-mesher|ngsolve-openblas)\b.*\n?",
                         "", headers, flags=re.MULTILINE)
        headers = headers.rstrip("\n") + "".join(f"\nRequires-Dist: {item}" for item in dependencies)
    metadata.write_text(headers + sep + body, encoding="utf-8", newline="\n")
    info.rename(info.with_name(info.name.replace(f"-{version[1]}.dist-info", f"-{labelled}.dist-info")))
    wheel_command("pack", tree, "--dest-dir", output)
    return labelled


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("netgen", "ngsolve", "plugin", "scratch", "output"):
        parser.add_argument(name, type=Path)
    parser.add_argument("sha")
    args = parser.parse_args()
    if not re.fullmatch(r"[0-9a-f]{40}", args.sha):
        raise ValueError("Expected the complete Netgen source SHA")
    suffix = f"+geometryrefit.{args.sha[:12]}"
    root = unpack(args.netgen, args.scratch)
    for name in ("cubit_to_netgen", "_netgen_curving"):
        module, = args.plugin.glob(f"{name}.*.pyd")
        shutil.copyfile(module, root / module.name)
    netgen_version = pack(root, suffix, args.output)
    pack(unpack(args.ngsolve, args.scratch), suffix, args.output, [
        f"netgen-mesher=={netgen_version}",
        "mkl==2025.3.1",
    ])


if __name__ == "__main__":
    main()
