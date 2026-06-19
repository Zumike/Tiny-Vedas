#!/usr/bin/env python3
# Copyright (c) 2025 Siliscale Consulting, LLC
# SPDX-License-Identifier: Apache-2.0
#
# tools/instr_profiler.py
#
# Counts how many times each instruction (mnemonic) is called for a
# given test.  Two input modes:
#
#   --mode iss   (default)
#       Reads  work/<test>/iss.log  — execution trace from the ISS.
#       Each line: pc;encoding;mnemonic;register_effects...
#       This counts instructions that were ACTUALLY EXECUTED, including
#       loop iterations, so it reflects true dynamic frequency.
#
#   --mode dump
#       Reads  work/<test>/test.dump  — objdump disassembly.
#       Counts instructions that appear in the binary (static count).
#       Useful before running the simulation, or to inspect code size.
#
# Usage examples:
#   python3 tools/instr_profiler.py -n c.conv1d
#   python3 tools/instr_profiler.py -n c.conv1d --mode dump
#   python3 tools/instr_profiler.py -n c.conv1d --top 10
#   python3 tools/instr_profiler.py -n c.conv1d --csv results.csv
#   python3 tools/instr_profiler.py -n c.conv1d --elf work/c.conv1d/test.elf
#
# Output:
#   A ranked table printed to stdout, optional CSV export.

import argparse
import csv
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

def _work_path(test: str, filename: str) -> Path:
    """Return work/<test>/<filename> resolved from the repo root."""
    return Path("work") / test / filename


def _strip_mnemonic(raw: str) -> str:
    """
    Normalise a mnemonic coming from objdump or the ISS.

    objdump decorates some instructions:
      - Width suffixes kept as-is  (lb, lh, lw, sb, sh, sw)
      - Pseudo-instructions kept   (li, mv, ret, nop …)
      - Trailing whitespace stripped
    """
    return raw.strip().split()[0].lower()


# ---------------------------------------------------------------------------
# Source parsers
# ---------------------------------------------------------------------------

def parse_iss_log(path: Path) -> Counter:
    """
    Parse work/<test>/iss.log.

    Line format (semicolon-separated):
        <pc>;<hex_encoding>;<mnemonic>[operands];<effect>;...

    The mnemonic field may include operands separated by spaces/commas —
    we only want the first token.
    """
    counts: Counter = Counter()
    with open(path, "r", encoding="utf-8") as fh:
        for lineno, line in enumerate(fh, 1):
            line = line.strip()
            if not line:
                continue
            parts = line.split(";")
            if len(parts) < 3:
                print(f"  [warn] iss.log line {lineno} malformed: {line!r}",
                      file=sys.stderr)
                continue
            mnemonic = _strip_mnemonic(parts[2])
            if mnemonic:
                counts[mnemonic] += 1
    return counts


def parse_objdump(path: Path) -> Counter:
    """
    Parse a file produced by:
        riscv64-unknown-elf-objdump -D test.elf > test.dump

    Relevant lines look like:
        <hex_addr>:  <hex_bytes>    <mnemonic>  <operands>

    We skip section headers, symbol labels, and data words.
    """
    # Pattern: optional spaces, hex address, colon, hex bytes, mnemonic
    insn_re = re.compile(
        r"^\s*[0-9a-f]+:\s+[0-9a-f]+\s+([a-z][a-z0-9_.]*)"
    )
    counts: Counter = Counter()
    with open(path, "r", encoding="utf-8") as fh:
        for line in fh:
            m = insn_re.match(line)
            if m:
                mnemonic = _strip_mnemonic(m.group(1))
                if mnemonic:
                    counts[mnemonic] += 1
    return counts


def parse_elf_via_objdump(elf_path: Path) -> Counter:
    """
    Run objdump on an ELF file directly (no pre-existing dump file needed).
    Requires riscv64-unknown-elf-objdump on PATH.
    """
    try:
        result = subprocess.run(
            ["riscv64-unknown-elf-objdump", "-d", str(elf_path)],
            capture_output=True,
            text=True,
            check=True,
        )
    except FileNotFoundError:
        sys.exit("Error: riscv64-unknown-elf-objdump not found on PATH.")
    except subprocess.CalledProcessError as exc:
        sys.exit(f"Error: objdump failed:\n{exc.stderr}")

    # Write to a temp-like stream by splitting output lines
    insn_re = re.compile(
        r"^\s*[0-9a-f]+:\s+[0-9a-f]+\s+([a-z][a-z0-9_.]*)"
    )
    counts: Counter = Counter()
    for line in result.stdout.splitlines():
        m = insn_re.match(line)
        if m:
            mnemonic = _strip_mnemonic(m.group(1))
            if mnemonic:
                counts[mnemonic] += 1
    return counts


# ---------------------------------------------------------------------------
# Display
# ---------------------------------------------------------------------------

def print_table(counts: Counter, test: str, mode: str, top: int) -> None:
    total = sum(counts.values())
    ranked = counts.most_common(top if top > 0 else None)

    title = f"Instruction Profile — {test}  [{mode} mode]"
    print()
    print(title)
    print("=" * len(title))
    print(f"Total instructions counted : {total:,}")
    print(f"Unique mnemonics           : {len(counts)}")
    print()

    col_w = max((len(m) for m, _ in ranked), default=10)
    col_w = max(col_w, 10)

    header = f"{'Rank':>4}  {'Mnemonic':<{col_w}}  {'Count':>8}  {'% of total':>10}"
    print(header)
    print("-" * len(header))

    for rank, (mnemonic, count) in enumerate(ranked, 1):
        pct = 100.0 * count / total if total else 0.0
        bar = "#" * int(pct / 2)   # 50 chars = 100 %
        print(f"{rank:>4}  {mnemonic:<{col_w}}  {count:>8,}  {pct:>9.2f}%  {bar}")

    print()


def write_csv(counts: Counter, path: str, test: str, mode: str) -> None:
    total = sum(counts.values())
    with open(path, "w", newline="", encoding="utf-8") as fh:
        writer = csv.writer(fh)
        writer.writerow(["test", "mode", "mnemonic", "count", "pct_of_total"])
        for mnemonic, count in counts.most_common():
            pct = 100.0 * count / total if total else 0.0
            writer.writerow([test, mode, mnemonic, count, f"{pct:.4f}"])
    print(f"CSV written to: {path}")


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------

def main() -> None:
    parser = argparse.ArgumentParser(
        description=(
            "Instruction frequency profiler for Tiny-Vedas tests.\n"
            "Reads the ISS execution trace or the objdump disassembly\n"
            "and prints a ranked table of instruction counts."
        ),
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument(
        "-n", "--test-name",
        required=True,
        metavar="TEST",
        help="Test name as used by sim_manager (e.g. c.conv1d)",
    )
    parser.add_argument(
        "--mode",
        choices=["iss", "dump"],
        default="iss",
        help=(
            "iss  — dynamic count from ISS execution trace (default).\n"
            "dump — static count from objdump disassembly."
        ),
    )
    parser.add_argument(
        "--elf",
        metavar="PATH",
        default=None,
        help=(
            "Path to an ELF file. When given with --mode dump, objdump is\n"
            "run directly instead of reading test.dump."
        ),
    )
    parser.add_argument(
        "--top",
        type=int,
        default=0,
        metavar="N",
        help="Show only the top-N instructions (0 = show all, default).",
    )
    parser.add_argument(
        "--csv",
        metavar="FILE",
        default=None,
        help="Also export results to a CSV file.",
    )

    args = parser.parse_args()
    test: str = args.test_name

    # ---- resolve input source ----
    if args.mode == "iss":
        log_path = _work_path(test, "iss.log")
        if not log_path.exists():
            sys.exit(
                f"Error: {log_path} not found.\n"
                f"Run the simulation first:\n"
                f"  ./tools/sim_manager.py -s verilator -n {test}"
            )
        print(f"Reading ISS trace: {log_path}")
        counts = parse_iss_log(log_path)

    else:  # dump mode
        if args.elf:
            elf_path = Path(args.elf)
            if not elf_path.exists():
                sys.exit(f"Error: ELF file not found: {elf_path}")
            print(f"Running objdump on: {elf_path}")
            counts = parse_elf_via_objdump(elf_path)
        else:
            dump_path = _work_path(test, "test.dump")
            if not dump_path.exists():
                # Try to fall back to the ELF
                elf_path = _work_path(test, "test.elf")
                if elf_path.exists():
                    print(f"test.dump not found; running objdump on {elf_path}")
                    counts = parse_elf_via_objdump(elf_path)
                else:
                    sys.exit(
                        f"Error: neither {dump_path} nor {elf_path} found.\n"
                        f"Compile the test first:\n"
                        f"  ./tools/sim_manager.py -s verilator -n {test}"
                    )
            else:
                print(f"Reading objdump: {dump_path}")
                counts = parse_objdump(dump_path)

    if not counts:
        sys.exit("Error: no instructions found — check the input file.")

    # ---- report ----
    print_table(counts, test, args.mode, args.top)

    if args.csv:
        write_csv(counts, args.csv, test, args.mode)


if __name__ == "__main__":
    main()