#!/usr/bin/env python3
"""Make the manual pages man/*.1 from man/*.rst (make man).

The pages are committed, so that a build needs no docutils. This script
rewrites those that do not match their source; with --check it then fails, so
that CI and the pre-commit hook notice a page that was not made again. The
output differs between releases of docutils, so the one of
doc/requirements.txt is asked for.
"""

import re
import sys
from pathlib import Path

import docutils
import docutils.core

ROOT = Path(__file__).resolve().parent.parent
MAN = ROOT / "man"


def pinned_version():
    text = (ROOT / "doc" / "requirements.txt").read_text(encoding="utf-8")
    return re.search(r"^docutils==(\S+)$", text, re.MULTILINE).group(1)


def render(source):
    page = docutils.core.publish_string(
        source.read_text(encoding="utf-8"),
        source_path=str(source),
        writer_name="manpage",
        # the docutils.conf of the one who builds changes nothing
        settings_overrides={"halt_level": 2, "output_encoding": "unicode",
                            "_disable_config": True},
    )
    head = (f".\\\" Made from man/{source.name} by tools/build_man.py, "
            "do not edit.\n")
    # The indentation macros of docutils end with `.in` of a register that
    # current groff does not have, and what follows a list or a literal block
    # goes to the left margin; `.RE` before it restores the indentation
    page = re.sub(r"(?m)^\.in \\\\n\[rst2man-indent.*\n", "", page)
    # the release of docutils is not a part of the page
    page = re.sub(r"(?m)^\.\\\" by the Docutils .*\n", "", page)
    # the heading of the first section is written as the others are
    page = page.replace("\n.SH Name\n", "\n.SH NAME\n")
    # escapes instead of UTF-8: groff without preconv reads only ASCII
    page = re.sub(r"[^\x00-\x7f]", lambda m: f"\\[u{ord(m[0]):04X}]", page)
    lines = (line.rstrip() for line in (head + page).splitlines())
    return "\n".join(lines).rstrip("\n") + "\n"


def main():
    wanted = pinned_version()
    # a patch release (0.23.1 for 0.23) writes the same pages
    if docutils.__version__.split(".")[:2] != wanted.split(".")[:2]:
        print(f"build_man: docutils {wanted} is needed, not "
              f"{docutils.__version__} (pip install docutils=={wanted}; a new "
              "pin belongs to .pre-commit-config.yaml too)", file=sys.stderr)
        return 1
    changed = []
    for source in sorted(MAN.glob("*.rst")):
        target = source.with_suffix(".1")
        page = render(source)
        if not target.exists() or target.read_text(encoding="utf-8") != page:
            target.write_text(page, encoding="utf-8")
            changed.append(target.relative_to(ROOT))
    for target in changed:
        print(f"build_man: {target} was made again, commit it", file=sys.stderr)
    return 1 if changed and "--check" in sys.argv[1:] else 0


if __name__ == "__main__":
    sys.exit(main())
