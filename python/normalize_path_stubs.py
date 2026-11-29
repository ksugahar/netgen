"""Keep the types of relocatable Netgen paths without recording their build values."""
from pathlib import Path
import re
import sys


PATH_ATTRIBUTES = re.compile(
    r"^(CMAKE_INSTALL_PREFIX|_netgen_bin_dir|_netgen_lib_dir):[ \t]*str[ \t]*=.*$",
    re.MULTILINE,
)


def main(stubs):
    for name in ("netgen/__init__.pyi", "netgen/config/__init__.pyi", "netgen/config/config.pyi"):
        stub = stubs / name
        if stub.is_file():
            original = stub.read_text(encoding="utf-8")
            normalized = PATH_ATTRIBUTES.sub(r"\1: str", original)
            if normalized != original:
                stub.write_text(normalized, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
