#!/usr/bin/env python3
"""Exhaustive Python-side verification of generated ENCTBL1 tables."""
import argparse
import codecs
import sys
from pathlib import Path

from tbl_format import TblFile
import gen_tbl


def check_one(path):
    tbl = TblFile(path)
    codec = tbl.python_codec
    errs = 0
    fwd = dict(tbl.forward_records())
    rev = dict(tbl.reverse_records())

    # Stateless table code units must be prefix-free so the streaming decoder
    # can emit a short code immediately without consuming a following byte.
    keys = sorted(fwd)
    for i in range(len(keys) - 1):
        if len(keys[i + 1]) > len(keys[i]) and keys[i + 1].startswith(keys[i]):
            print(tbl.name, "non-prefix-free codes", keys[i].hex(), keys[i + 1].hex())
            errs += 1
            break

    # Every single-byte and reachable multibyte code unit generated from the
    # Python incremental decoder must be present with the same scalar sequence.
    expected_fwd = gen_tbl.enumerate_forward(codec, tbl.max_code_len)
    if fwd != expected_fwd:
        missing = set(expected_fwd) - set(fwd)
        extra = set(fwd) - set(expected_fwd)
        mismatched = [k for k in set(fwd) & set(expected_fwd) if fwd[k] != expected_fwd[k]]
        print(tbl.name, "forward mismatch", len(missing), len(extra), len(mismatched))
        errs += len(missing) + len(extra) + len(mismatched)

    # Verify canonical reverse mapping for every scalar represented by the
    # codec, plus every multi-scalar sequence found in the forward map.
    expected_rev = gen_tbl.build_reverse(codec, expected_fwd, tbl.max_code_len)
    if rev != expected_rev:
        missing = set(expected_rev) - set(rev)
        extra = set(rev) - set(expected_rev)
        mismatched = [k for k in set(rev) & set(expected_rev) if rev[k] != expected_rev[k]]
        print(tbl.name, "reverse mismatch", len(missing), len(extra), len(mismatched))
        errs += len(missing) + len(extra) + len(mismatched)

    # Exercise on-disk indexes with all keys, not merely dictionary contents.
    for key, expected in expected_fwd.items():
        if tbl.lookup_forward(key) != expected:
            errs += 1
            if errs < 8: print(tbl.name, "forward lookup", key.hex())
    for seq, expected in expected_rev.items():
        if tbl.lookup_reverse(seq) != expected:
            errs += 1
            if errs < 8: print(tbl.name, "reverse lookup", seq)

    print("%-14s %s fwd=%d rev=%d bytes=%d max=%d/%d" %
          (tbl.name, "OK" if not errs else "FAIL(%d)" % errs,
           tbl.fwd_count, tbl.rev_count, tbl.file_size,
           tbl.max_code_len, tbl.max_scalars))
    return errs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("tables", nargs="+", help=".TBL files or directories")
    args = ap.parse_args()
    files = []
    for arg in args.tables:
        p = Path(arg)
        if p.is_dir(): files.extend(sorted(p.glob("*.TBL")))
        else: files.append(p)
    total = 0
    for path in files:
        total += check_one(path)
    print("ALL OK" if total == 0 else "TOTAL FAIL %d" % total, "tables", len(files))
    return 1 if total else 0

if __name__ == "__main__":
    raise SystemExit(main())
