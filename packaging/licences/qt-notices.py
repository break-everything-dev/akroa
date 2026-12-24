#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Writes qt-third-party.txt: the notices of the code inside Qt's libraries.

Qt keeps them as qt_attribution.json files next to the code. Run this when
the Qt version of the release builds changes (QT_VERSION in
.github/workflows/ci.yml; CI compares the two):

    packaging/licences/qt-notices.py 6.12.1 <work directory>

It clones the Qt repositories below at that version into the work directory
and reads them; nothing from them is run.
"""

import json
import pathlib
import re
import subprocess
import sys
import textwrap

REPOSITORIES = ["qtbase", "qtdeclarative", "qtmultimedia", "qtsvg", "qtshadertools"]
# Modules no Akroa build contains.
SKIP_MODULES = {"qttestlib", "qttestinternals_private", "qtspatialaudio"}
SKIP_IDS = {"dejayvu", "cocoa-platform-plugin", "qeventdispatcher_cf"}  # WebAssembly, macOS
# Which licence is used where Qt's authors offer a choice.
CHOICE = {
    "FTL OR GPL-2.0-only": "FTL",
    "AFL-2.1 OR GPL-2.0-or-later": "AFL-2.1",
    "CC0-1.0 OR Apache-2.0": "CC0-1.0",
    "Apache-2.0 OR MIT": "Apache-2.0",
}
# Long texts that ship as files of their own, next to this one.
OWN_FILE = {
    "Apache-2.0": "Apache-2.0.txt",
    "LGPL-2.1-or-later": "LGPL-2.1.txt",
    "MPL-2.0": "MPL-2.0.txt",
}
RULE = "=" * 78


def run(*command, cwd=None, **options):
    return subprocess.run(command, cwd=cwd, check=True, text=True, **options)


def checkout(name, version, work):
    """The attribution folders and licence texts of one Qt repository."""
    where = work / name
    if not where.exists():
        run("git", "clone", "-q", "--depth", "1", "--filter=blob:none", "--no-checkout",
            "-b", f"v{version}", f"https://github.com/qt/{name}", str(where))
    files = run("git", "ls-tree", "-r", "--name-only", "HEAD", cwd=where,
                stdout=subprocess.PIPE).stdout.splitlines()
    folders = {"LICENSES", "src/3rdparty/wayland/protocols"}
    folders |= {str(pathlib.PurePosixPath(f).parent) for f in files
                if f.endswith("/qt_attribution.json")}
    folders = [f for f in sorted(folders) if any(x.startswith(f + "/") for x in files)]
    run("git", "sparse-checkout", "set", "--no-cone", *[f"/{f}/" for f in folders], cwd=where)
    run("git", "checkout", "-q", cwd=where)
    return where


def entries(repository):
    for path in sorted(repository.rglob("qt_attribution.json")):
        data = json.loads(path.read_text(encoding="utf-8"), strict=False)
        for entry in data if isinstance(data, list) else [data]:
            if ("libs" in entry.get("QtParts", ["libs"])
                    and entry.get("QDocModule") not in SKIP_MODULES
                    and entry["Id"] not in SKIP_IDS):
                yield path.parent, entry


def as_text(value):
    return "\n".join(value) if isinstance(value, list) else (value or "")


def copyright_of(folder, entry):
    text = as_text(entry.get("Copyright"))
    if not text and entry.get("CopyrightFile"):
        text = (folder / entry["CopyrightFile"]).read_text(encoding="utf-8")
    return textwrap.dedent(text).strip()


def texts_of(folder, entry, repositories):
    """(name, text) for every licence text that goes with an entry."""
    expression = CHOICE.get(entry["LicenseId"], entry["LicenseId"])
    names = entry.get("LicenseFiles") or [entry.get("LicenseFile")]
    if expression == entry["LicenseId"] and expression not in OWN_FILE and names[0]:
        for name in names:
            path = folder / name
            if not path.exists():  # some paths are relative to the parent folder
                path = next(p / pathlib.PurePath(name).name for p in folder.parents
                            if (p / pathlib.PurePath(name).name).exists())
            yield entry["LicenseId"], path.read_text(encoding="utf-8")
        return
    for identifier in re.split(r" AND | OR ", expression.replace("(", "").replace(")", "")):
        if identifier in OWN_FILE:
            yield identifier, f"The text is in {OWN_FILE[identifier]}, next to this file."
            continue
        short = identifier.removeprefix("LicenseRef-")
        places = [folder / f"LICENSE.{identifier}.txt"]
        places += [r / "LICENSES" / f"{n}.txt" for r in repositories for n in (identifier, short)]
        path = next((p for p in places if p.exists()), None)
        if path is None:
            sys.exit(f"no text for {identifier} ({entry['Id']})")
        yield identifier, path.read_text(encoding="utf-8")


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    version, work = sys.argv[1], pathlib.Path(sys.argv[2])
    work.mkdir(parents=True, exist_ok=True)
    repositories = [checkout(name, version, work) for name in REPOSITORIES]

    groups = {}  # licence text -> the components that use it, in order
    for repository in repositories:
        for folder, entry in entries(repository):
            for identifier, text in texts_of(folder, entry, repositories):
                body = "\n".join(line.rstrip() for line in text.strip("\n").splitlines())
                groups.setdefault((identifier, body), []).append(
                    (as_text(entry["Name"]).strip(), as_text(entry.get("Version")).strip(),
                     as_text(entry.get("Homepage")).strip(), copyright_of(folder, entry)))

    lines = [f"Third-party code inside Qt {version}", "",
             "Qt's libraries, which Akroa ships unmodified, contain the components below.",
             "Collected by qt-notices.py from the qt_attribution.json files of " +
             ", ".join(REPOSITORIES[:-1]) + f" and {REPOSITORIES[-1]}.", ""]
    for (identifier, body), components in groups.items():
        lines += [RULE, ""]
        for name, number, home, owner in components:
            lines.append(" ".join(p for p in (name, number, f"<{home}>" if home else "") if p))
            lines += [f"  {line.strip()}" for line in owner.splitlines() if line.strip()]
        lines += ["", f"Licence: {identifier}", "", body, ""]
    out = pathlib.Path(__file__).with_name("qt-third-party.txt")
    out.write_text("\n".join(lines), encoding="utf-8")
    print(f"{out}: {sum(map(len, groups.values()))} notices, {len(groups)} licence texts")


if __name__ == "__main__":
    main()
