#!/usr/bin/env python3
"""End-to-end CLI tests against the built ENC executable and external TBL files."""
from __future__ import annotations

import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXE = ROOT / "ENC"


def run_case(temp: Path, label: str, source: bytes,
             from_name: str, to_name: str, expected: bytes,
             extra: tuple[str, ...] = (), cwd: Path = ROOT) -> None:
    src = temp / (label + ".IN")
    dst = temp / (label + ".OUT")
    src.write_bytes(source)
    cmd = [str(EXE), "/F", from_name, "/T", to_name,
           "/I", str(src), "/O", str(dst), *extra]
    result = subprocess.run(cmd, cwd=cwd, capture_output=True)
    if result.returncode != 0:
        raise AssertionError("%s failed rc=%d\n%s" %
                             (label, result.returncode,
                              result.stderr.decode("ascii", "replace")))
    actual = dst.read_bytes()
    if actual != expected:
        raise AssertionError("%s output mismatch: %s != %s" %
                             (label, actual.hex(), expected.hex()))


def expect_cli_error(label: str, args: tuple[str, ...], expected: bytes) -> None:
    result = subprocess.run([str(EXE), *args], cwd=ROOT, capture_output=True)
    if result.returncode != 1 or expected not in result.stderr:
        raise AssertionError("%s expected CLI error %r, got rc=%d stderr=%r" %
                             (label, expected, result.returncode, result.stderr))


def expect_failure(temp: Path, label: str, from_name: str, to_name: str,
                   payload: bytes, expected_name: str,
                   existing_output: bytes | None = None) -> None:
    src = temp / (label + ".IN")
    dst = temp / (label + ".OUT")
    src.write_bytes(payload)
    if existing_output is not None:
        dst.write_bytes(existing_output)
    result = subprocess.run([str(EXE), "/F", from_name, "/T", to_name,
                             "/I", str(src), "/O", str(dst)],
                            cwd=ROOT, capture_output=True)
    if result.returncode == 0 or expected_name.encode("ascii") not in result.stderr:
        raise AssertionError("%s expected failure %s, got rc=%d stderr=%r" %
                             (label, expected_name, result.returncode, result.stderr))
    if existing_output is None:
        if dst.exists():
            raise AssertionError("%s unexpectedly installed an output file" % label)
    elif not dst.exists() or dst.read_bytes() != existing_output:
        raise AssertionError("%s damaged the pre-existing destination" % label)


def main() -> int:
    if not EXE.exists():
        raise SystemExit("ENC executable missing; run make first")
    with tempfile.TemporaryDirectory(prefix="enc-cli-") as name:
        temp = Path(name)
        # The human-facing Shift_JIS spelling intentionally selects Windows CP932.
        hira = "あ".encode("utf-8")
        cp932 = bytes.fromhex("82A0")
        run_case(temp, "sjis_alias", hira, "UTF-8", "Shift_JIS", cp932)
        run_case(temp, "cp932_alias", hira, "UTF-8", "CP932", cp932)
        # The executable must find TBL beside itself, not under cwd.
        run_case(temp, "tbl_lookup_outside_cwd", hira, "UTF-8",
                 "CP932", cp932, cwd=temp)
        run_case(temp, "sjis_roundtrip", cp932, "CP932", "CP65001", hira)

        mixed_eol = b"A\r\nB\nC\rD\r\r\nE"
        run_case(temp, "eol_keep_default", mixed_eol, "UTF-8", "UTF-8", mixed_eol)
        run_case(temp, "eol_keep_explicit", mixed_eol, "UTF-8", "UTF-8",
                 mixed_eol, ("/EOL", "KEEP"))
        run_case(temp, "eol_lf", mixed_eol, "UTF-8", "UTF-8",
                 b"A\nB\nC\nD\n\nE", ("/EOL", "LF"))
        run_case(temp, "eol_crlf", mixed_eol, "UTF-8", "UTF-8",
                 b"A\r\nB\r\nC\r\nD\r\n\r\nE", ("/EOL", "CRLF"))
        # CR and LF split across the 4096-byte input read boundary.
        boundary_eol = b"A" * 4095 + b"\r\nB"
        run_case(temp, "eol_crlf_buffer_boundary", boundary_eol,
                 "UTF-8", "UTF-8", boundary_eol, ("/EOL", "CRLF"))
        utf16_lines = "A\r\nB\nC\r".encode("utf-16le")
        run_case(temp, "eol_utf16le_to_lf", utf16_lines, "UTF-16LE", "UTF-8",
                 b"A\nB\nC\n", ("/EOL", "LF"))
        run_case(temp, "eol_recovery_path", b"A\r\nB\rC\n", "UTF-8", "UTF-8",
                 b"A\nB\nC\n",
                 ("/MODE", "RECOVERY", "/MISINTERPRET", "CP437",
                  "/REAL", "CP949", "/EOL", "LF"))
        expect_cli_error("eol_bad_value",
                         ("/F", "UTF-8", "/T", "UTF-8", "/EOL", "AUTO"),
                         b"/EOL must be KEEP, LF or CRLF")
        expect_cli_error("eol_duplicate",
                         ("/F", "UTF-8", "/T", "UTF-8",
                          "/EOL", "LF", "/EOL", "CRLF"),
                         b"missing or duplicate /EOL value")

        chinese = "中文".encode("utf-8")
        run_case(temp, "gb18030_alias", chinese, "UTF-8", "CP54936",
                 chinese.decode("utf-8").encode("gb18030"))
        supplementary = "𠀀".encode("utf-8")
        run_case(temp, "gb18030_four_byte", supplementary,
                 "UTF-8", "GB18030", supplementary.decode("utf-8").encode("gb18030"))
        # CP54936 has both 2-byte and 4-byte forms under the same first byte.
        run_case(temp, "gb18030_two_byte_plus_ascii", bytes.fromhex("814041"),
                 "CP54936", "UTF-8", "丂A".encode("utf-8"))
        run_case(temp, "gb18030_truncated_four_byte", bytes.fromhex("813081"),
                 "GB18030", "UTF-8", "�".encode("utf-8"), ("/REPLACE",))

        # The numeric Windows code pages preserve explicit LE/BE direction.
        text = "A가😀"
        run_case(temp, "utf16le_cp1200", text.encode("utf-8"),
                 "UTF-8", "CP1200", text.encode("utf-16le"))
        run_case(temp, "utf16be_cp1201", text.encode("utf-8"),
                 "UTF-8", "CP1201", text.encode("utf-16be"))
        run_case(temp, "utf16le_bom", text.encode("utf-8"),
                 "UTF-8", "UTF-16LE-BOM", b"\xff\xfe" + text.encode("utf-16le"))
        run_case(temp, "utf16be_bom", text.encode("utf-8"),
                 "UTF-8", "UTF-16BE-BOM", b"\xfe\xff" + text.encode("utf-16be"))
        run_case(temp, "utf16le_input_bom",
                 b"\xff\xfe" + text.encode("utf-16le"), "CP1200", "UTF-8",
                 text.encode("utf-8"))

        run_case(temp, "ascii_cp20127", b"DOS\x7f", "CP20127", "CP20127",
                 b"DOS\x7f")

        # A pre-existing DOS-style temporary sidecar must never be truncated.
        side_src = temp / "SIDE.IN"
        side_dst = temp / "SIDE.OUT"
        occupied = temp / "SIDE.T00"
        next_sidecar = temp / "SIDE.T01"
        side_src.write_bytes(b"sidecar collision")
        occupied.write_bytes(b"KEEP THIS FILE")
        result = subprocess.run([str(EXE), "/F", "ASCII", "/T", "CP1252",
                                 "/I", str(side_src), "/O", str(side_dst)],
                                cwd=ROOT, capture_output=True)
        if result.returncode != 0:
            raise AssertionError("sidecar collision conversion failed: %r" % result.stderr)
        if side_dst.read_bytes() != b"sidecar collision":
            raise AssertionError("sidecar collision output mismatch")
        if occupied.read_bytes() != b"KEEP THIS FILE":
            raise AssertionError("pre-existing .T00 sidecar was overwritten")
        if next_sidecar.exists():
            raise AssertionError("temporary .T01 sidecar was not removed")
        run_case(temp, "hkscs_decode_sequence", bytes.fromhex("8862"),
                 "BIG5-HKSCS", "UTF-8", "\u00ca\u0304".encode("utf-8"))
        run_case(temp, "hkscs_encode_sequence", "\u00ca\u0304".encode("utf-8"),
                 "UTF-8", "HKSCS", bytes.fromhex("8862"))

        run_case(temp, "replace_invalid_dbcs_tail", b"\x82", "CP932", "UTF-8",
                 "\ufffd".encode("utf-8"), ("/REPLACE",))
        run_case(temp, "replace_bad_utf8_second_byte", b"\xe2A", "CP65001",
                 "UTF-8", "\ufffdA".encode("utf-8"), ("/REPLACE",))
        run_case(temp, "replace_bad_utf8_third_byte", b"\xf0\x9fA", "UTF-8",
                 "UTF-8", "\ufffdA".encode("utf-8"), ("/REPLACE",))
        run_case(temp, "replace_utf16_partial_surrogate_tail", bytes.fromhex("00D841"),
                 "UTF-16LE", "UTF-8", "�".encode("utf-8"), ("/REPLACE",))
        expect_failure(temp, "strict_invalid_dbcs_tail", "CP932", "UTF-8",
                       b"\x82", "invalid byte sequence for CP932", b"KEEP")
        expect_failure(temp, "unrepresentable_output", "UTF-8", "CP932",
                       "😀".encode("utf-8"), "cannot be represented in CP932", b"KEEP")
        expect_failure(temp, "unknown_encoding", "NOT-AN-ENCODING", "UTF-8",
                       b"x", "unsupported input encoding")

        table = ROOT / "TBL" / "CP932.TBL"
        hidden = temp / "CP932.SAVED"
        table.rename(hidden)
        try:
            expect_failure(temp, "missing_table", "CP932", "UTF-8", b"\x82\xa0",
                           "mapping table for 'CP932' is missing or invalid")
        finally:
            hidden.rename(table)
    print("CLI integration tests passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
