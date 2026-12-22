# SPDX-FileCopyrightText: 2026 Kernora Developers
# SPDX-License-Identifier: GPL-3.0-or-later
from pathlib import Path
import subprocess
import sys
import tempfile


def run(generator, idl, directory, basename="kdp-protocol"):
    directory.mkdir()
    header = directory / f"{basename}.h"
    source = directory / f"{basename}.cpp"
    result = subprocess.run(
        [sys.executable, generator, idl, "--header", header, "--source", source],
        capture_output=True, check=False,
    )
    return result, header, source


def main():
    generator, idl = sys.argv[1:]
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        first, *first_files = run(generator, idl, root / "first")
        second, *second_files = run(generator, idl, root / "second", "another-name")
        assert first.returncode == second.returncode == 0, (first.stderr, second.stderr)
        for a, b in zip(first_files, second_files):
            assert a.read_bytes() == b.read_bytes() and a.stat().st_size

        invalid = (
            "request broken(title: string)",
            "request broken(title: utf8);",
            "request broken(id: new missing);",
            "request broken(id: u32, id: u32);",
            "request broken(a: fd, b: fd, c: fd, d: fd, e: fd);",
        )
        for index, line in enumerate(invalid):
            broken = root / f"broken-{index}.idl"
            broken.write_text(f"protocol kdp 1;\ninterface example {{\n{line}\n}}\n", encoding="utf-8")
            result, header, source = run(generator, broken, root / f"invalid-{index}")
            expected_line = 4 if index == 0 else 3
            assert result.returncode != 0, line
            assert f"{broken}:{expected_line}:".encode() in result.stderr, result.stderr
            assert not header.exists() and not source.exists()


if __name__ == "__main__":
    main()
