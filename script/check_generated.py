"""List Atmel START generated files that differ from what START generated.

START stores an MD5 of every generated file in the .cproj. Run before and after code generation:
    python MS_module/script/check_generated.py [project.cproj]
Exits 1 if a file was changed or is missing. main.c is expected to differ (main.csrc is linked over it).
"""

import base64
import hashlib
import re
import sys
from pathlib import Path

EXPECTED = {"main.c"}
ENTRY = re.compile(
    r'<AcmeProjectActionInfo Action="File" Source="([^"]+)"[^>]*? Hash="([^"]+)"'
)


def md5_variants(data: bytes) -> set[bytes]:
    """MD5 of the file as it is and with LF or CRLF line ends, since git may convert them."""
    lf = data.replace(b"\r\n", b"\n")
    return {hashlib.md5(d).digest() for d in (data, lf, lf.replace(b"\n", b"\r\n"))}


def find_file(root: Path, source: str) -> Path | None:
    """START writes config/..., the folder is Config/ (matters on case-sensitive disks)."""
    for name in (source, re.sub(r"^config/", "Config/", source)):
        if (root / name).is_file():
            return root / name
    return None


def check(cproj: Path) -> tuple[int, list[str]]:
    """Number of files listed in the project, and the ones that are changed or missing."""
    entries = ENTRY.findall(cproj.read_text(encoding="utf-8-sig"))
    problems = []
    for source, digest in entries:
        path = find_file(cproj.parent, source)
        if path is None:
            problems.append(f"missing: {source}")
        elif source in EXPECTED:
            continue
        elif base64.b64decode(digest + "==") not in md5_variants(path.read_bytes()):
            problems.append(f"changed: {source}")
    return len(entries), problems


def main() -> int:
    """Check the given .cproj, or the one next to MS_module."""
    if len(sys.argv) > 1:
        cproj = Path(sys.argv[1])
    else:
        found = list(Path(__file__).resolve().parents[2].glob("*.cproj"))
        if len(found) != 1:
            print(
                f"expected one .cproj next to MS_module, found {len(found)}; pass its path"
            )
            return 2
        cproj = found[0]
    count, problems = check(cproj)
    if count == 0:
        print(f"no Atmel START file list in {cproj}")
        return 2
    print("\n".join(problems) or f"all {count} generated files unchanged")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
