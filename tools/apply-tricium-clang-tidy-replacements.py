#!/usr/bin/env python3
# Copyright 2026 The Dawn & Tint Authors
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are met:
#
# 1. Redistributions of source code must retain the above copyright notice, this
#    list of conditions and the following disclaimer.
#
# 2. Redistributions in binary form must reproduce the above copyright notice,
#    this list of conditions and the following disclaimer in the documentation
#    and/or other materials provided with the distribution.
#
# 3. Neither the name of the copyright holder nor the names of its
#    contributors may be used to endorse or promote products derived from
#    this software without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
# AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
# DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
# FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
# DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
# SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
# CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
# OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
# OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

# For info about this script, see docs/clang-tidy.md.

import argparse
import json
import sys
from collections import defaultdict, namedtuple
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
DAWN_ROOT = SCRIPT_DIR.parent


def fail(message: str) -> None:
    print(message, file=sys.stderr)
    sys.exit(1)


def is_generated_file(file_path: Path) -> bool:
    return file_path.is_relative_to(DAWN_ROOT / 'out')


def main():
    if Path.cwd().resolve() != DAWN_ROOT.resolve():
        fail('Error: must be run from the Dawn root directory.')

    parser = argparse.ArgumentParser(
        description=
        'Apply Tricium clang-tidy replacements to Dawn source files.',
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )

    parser.add_argument(
        '--checks',
        required=True,
        help="Comma-separated list of check names to apply, or '*' for all.")
    parser.add_argument(
        '--findings',
        required=True,
        action='append',
        help=
        'Path to a Tricium clang-tidy findings JSON file. May be specified multiple times to "merge" multiple findings files (e.g. from cross-compilation).'
    )

    source_group = parser.add_mutually_exclusive_group(required=True)
    source_group.add_argument(
        '--all',
        action='store_true',
        help='Apply all replacements in the findings file.')
    source_group.add_argument(
        'files',
        nargs='*',
        help='Apply replacements only to the specified files.')

    args = parser.parse_args()

    if args.all:
        is_target_file = lambda file_path: not is_generated_file(file_path)
    else:
        enabled_files = set(DAWN_ROOT / f for f in args.files)
        is_target_file = lambda file_path: file_path in enabled_files

    if args.checks == '*':
        check_is_enabled = lambda check: True
    else:
        enabled_checks = {c.strip() for c in args.checks.split(',')}
        check_is_enabled = lambda check: check in enabled_checks

    Replacement = namedtuple(
        'Replacement',
        ['start_offset', 'end_offset', 'start_line', 'new_text'])

    replacements_by_file = defaultdict(set)
    for findings_path_str in args.findings:
        findings_path = Path(findings_path_str)
        if not findings_path.is_file():
            fail(f'Findings file not found: {findings_path}')

        with open(findings_path) as findings_file:
            findings = json.load(findings_file)
            for diagnostic in findings.get('diagnostics', []):
                file_path = DAWN_ROOT / diagnostic['file_path']
                diag_name = diagnostic['diag_name']

                if (not is_target_file(file_path)
                        or not check_is_enabled(diag_name)):
                    continue

                for r in diagnostic.get('replacements', []):
                    replacements_by_file[file_path].add(
                        Replacement(r['start_offset'], r['end_offset'],
                                    r['start_line'], r['new_text']))

    if not replacements_by_file:
        print('No matching replacements to apply.')
        return

    for file_path, suggested_replacements in replacements_by_file.items():
        abs_file_path = DAWN_ROOT / file_path
        assert abs_file_path.is_file()

        with open(abs_file_path, 'rb') as f:
            content = f.read()

        suggested_replacements = sorted(suggested_replacements)
        replacements = []
        last_end_offset = -1
        for r in suggested_replacements:
            if r.start_offset < last_end_offset:
                # Avoid overlapping replacements so we don't have to remap after
                # each replacement.
                print(
                    f"Warning: Discarding overlapping replacement at {file_path}:{r.start_line}",
                    file=sys.stderr)
                continue
            replacements.append(r)
            last_end_offset = max(last_end_offset, r.end_offset)

        # Process replacements in reverse order so they don't affect the
        # positions of later replacements.
        for r in reversed(replacements):
            content = (content[:r.start_offset] + r.new_text.encode() +
                       content[r.end_offset:])

        with open(abs_file_path, 'wb') as f:
            f.write(content)
        print(f"Applied {len(replacements)} replacements to {file_path}")


if __name__ == '__main__':
    main()
