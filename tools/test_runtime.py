#!/usr/bin/env python3
"""Compile the C89 TBL runtime and exercise representative forward/reverse lookups."""
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
gen = root / "TBL"
exe = root / "tools" / "tblruntime_test"
cc = ["cc", "-x", "c", "-std=c89", "-pedantic", "-Wall", "-Wextra", "-Werror",
      "-I", str(root), str(root / "TBL.C"), str(root / "TBLREG.C"), str(root / "tools" / "test_runtime.c"),
      "-o", str(exe)]
subprocess.run(cc, check=True)

cases = [
    ("CP437.TBL", "80", "00C7", "00C7", "80"),
    ("CP1252.TBL", "80", "20AC", "20AC", "80"),
    ("CP949.TBL", "B0A1", "AC00", "AC00", "B0A1"),
    ("CP932.TBL", "82A0", "3042", "3042", "82A0"),
    ("CP936.TBL", "D6D0", "4E2D", "4E2D", "D6D0"),
    ("GB18030.TBL", "9439FC36", "1F600", "1F600", "9439FC36"),
    ("CP950.TBL", "A440", "4E00", "4E00", "A440"),
    ("EUCKR.TBL", "B0A1", "AC00", "AC00", "B0A1"),
    ("BIG5.TBL", "A440", "4E00", "4E00", "A440"),
    ("B5HKSCS.TBL", "8862", "00CA,0304", "00CA,0304", "8862"),
    ("B5HKSCS.TBL", "8745", "27267", "27267", "8745"),
    ("GB2312.TBL", "D6D0", "4E2D", "4E2D", "D6D0"),
    ("SJISSTD.TBL", "82A0", "3042", "3042", "82A0"),
    ("JOHAB.TBL", "8861", "AC00", "AC00", "8861"),
    ("EUCJP.TBL", "8FA2AF", "02D8", "02D8", "8FA2AF"),
    ("EUCJISX2.TBL", "A4A2", "3042", "3042", "A4A2"),
    ("SJISX021.TBL", "82A0", "3042", "3042", "82A0"),
    ("EUCJIS04.TBL", "A4A2", "3042", "3042", "A4A2"),
    ("SJIS2004.TBL", "82A0", "3042", "3042", "82A0"),
]
for name, fcode, fscalars, rscalars, rcode in cases:
    path = gen / name
    if not path.exists():
        print("SKIP", name, "(not generated)")
        continue
    subprocess.run([str(exe), str(path), "F", fcode, fscalars], check=True,
                   stdout=subprocess.DEVNULL)
    subprocess.run([str(exe), str(path), "R", rscalars, rcode], check=True,
                   stdout=subprocess.DEVNULL)
    print("%-14s C runtime OK" % name)
print("C89 TBL runtime smoke tests passed")
