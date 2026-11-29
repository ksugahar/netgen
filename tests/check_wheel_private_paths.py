"""Scan unpacked wheel members for reviewed private names and build roots."""

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath, PureWindowsPath
import re
import sys
from urllib.parse import quote
import zipfile


RULES_SHA256 = "08019894d2a840682ff78b6a7015a29c14a82549b3337a638ed0f131b31fbbdc"


def load_rules():
    raw = Path(os.environ["RADIA_PUBLIC_NAME_RULES_FILE"]).read_bytes()
    if hashlib.sha256(raw).hexdigest() != RULES_SHA256:
        raise ValueError("unreviewed rules")
    rules = json.loads(raw)
    if rules["schema"] != "radia.private-public-name-rules.v1" or rules["flags"] != ["IGNORECASE"]:
        raise ValueError("unsupported rules")
    if not rules["patterns"] or not all(rules["patterns"]):
        raise ValueError("empty rules")
    return [re.compile(pattern, re.IGNORECASE) for pattern in rules["patterns"]]


def root_rules(roots):
    patterns = set()
    for root in roots:
        for form in (root, os.path.realpath(root)):
            forward = form.replace("\\", "/").rstrip("/")
            backward = forward.replace("/", "\\")
            patterns.update((forward, backward, backward.replace("\\", "\\\\"),
                             quote(forward, safe=""), quote(forward, safe="/")))
    return [re.compile(re.escape(pattern), re.IGNORECASE) for pattern in sorted(patterns)]


def has_match(data, rules):
    decodings = (
        data.decode("latin-1"),
        data.decode("utf-8", errors="replace"),
        *(data[offset:].decode(encoding, errors="replace")
          for encoding in ("utf-16-le", "utf-16-be") for offset in (0, 1)),
    )
    return any(rule.search(decoded) for decoded in decodings for rule in rules)


def scan(path, rules, *, roots_only):
    inspected = affected = 0
    with zipfile.ZipFile(path) as wheel:
        for member in wheel.infolist():
            inspected += 1
            name_hit = any(rule.search(member.filename) for rule in rules)
            content_hit = not member.is_dir() and has_match(wheel.read(member), rules)
            affected += name_hit or content_hit
    if not inspected:
        raise ValueError("empty wheel")
    with path.open("rb") as stream:
        digest = hashlib.file_digest(stream, "sha256").hexdigest()
    return {"wheel_sha256": digest, "rules_sha256": None if roots_only else RULES_SHA256,
            "members": inspected, "affected_members": affected, "pass": not affected}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--roots-only", action="store_true",
                        help="Intermediate build check only; excludes the private name policy.")
    parser.add_argument("--root", action="append", required=True)
    parser.add_argument("wheels", nargs="+", type=Path)
    args = parser.parse_args()
    try:
        if any(not (PurePosixPath(root).is_absolute() or PureWindowsPath(root).is_absolute()) or len(root.rstrip("/\\")) < 4 for root in args.root):
            raise ValueError("invalid roots")
        rules = root_rules(args.root)
        if not args.roots_only:
            rules.extend(load_rules())
        results = [scan(wheel, rules, roots_only=args.roots_only) for wheel in args.wheels]
    except (KeyError, OSError, RuntimeError, ValueError, re.error, zipfile.BadZipFile):
        print("Wheel privacy scan could not complete; check reviewed input and archive access.", file=sys.stderr)
        return 2
    for result in results:
        print(json.dumps(result, sort_keys=True))
    return 0 if all(result["pass"] for result in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
