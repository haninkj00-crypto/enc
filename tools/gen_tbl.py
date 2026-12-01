#!/usr/bin/env python3
"""Generate external ENC mapping tables (.TBL) from Python stateless codecs.

The table format supports 1..4-byte encoded characters and Unicode mappings
of 1..4 scalars. Stateful encodings (ISO-2022 etc.) are intentionally not
handled here; they need a state-machine codec around a character-set table.
"""
from __future__ import annotations

import argparse
import codecs
import hashlib
import struct
import sys
import zlib
from collections import defaultdict
from pathlib import Path

MAGIC = b"ENCTBL1\0"
VERSION_MAJOR = 1
VERSION_MINOR = 0
HEADER_SIZE = 104
FWD_SIZE = 24
REV_SIZE = 24
MAX_CODE_BYTES = 4
MAX_SCALARS = 4
FWD_INDEX_COUNT = 257
REV_INDEX_COUNT = 0x110 + 1  # U+00000..U+10FFFF, bucketed by scalar >> 12
FWD_INDEX_OFF = HEADER_SIZE
REV_INDEX_OFF = FWD_INDEX_OFF + FWD_INDEX_COUNT * 4
FWD_LEN_OFF = REV_INDEX_OFF + REV_INDEX_COUNT * 4
FWD_DATA_OFF = FWD_LEN_OFF + 256

# Python codec name, public ENC name, aliases.
SBCS_ALL = [
    ("cp437", "CP437", ["IBM437"]), ("cp720", "CP720", []),
    ("cp737", "CP737", []), ("cp775", "CP775", []),
    ("cp850", "CP850", ["IBM850"]), ("cp852", "CP852", ["IBM852"]),
    ("cp855", "CP855", []), ("cp856", "CP856", []),
    ("cp857", "CP857", []), ("cp858", "CP858", []),
    ("cp860", "CP860", []), ("cp861", "CP861", []),
    ("cp862", "CP862", []), ("cp863", "CP863", []),
    ("cp864", "CP864", []), ("cp865", "CP865", []),
    ("cp866", "CP866", ["IBM866"]), ("cp869", "CP869", []),
    ("cp874", "CP874", ["WINDOWS-874"]),
    ("cp1250", "CP1250", ["WINDOWS-1250"]),
    ("cp1251", "CP1251", ["WINDOWS-1251"]),
    ("cp1252", "CP1252", ["WINDOWS-1252"]),
    ("cp1253", "CP1253", ["WINDOWS-1253"]),
    ("cp1254", "CP1254", ["WINDOWS-1254"]),
    ("cp1255", "CP1255", ["WINDOWS-1255"]),
    ("cp1256", "CP1256", ["WINDOWS-1256"]),
    ("cp1257", "CP1257", ["WINDOWS-1257"]),
    ("cp1258", "CP1258", ["WINDOWS-1258"]),
    ("iso8859_1", "ISO-8859-1", ["LATIN1", "CP819", "CP28591"]),
    ("iso8859_2", "ISO-8859-2", ["LATIN2", "CP28592"]),
    ("iso8859_3", "ISO-8859-3", ["LATIN3", "CP28593"]),
    ("iso8859_4", "ISO-8859-4", ["LATIN4", "CP28594"]),
    ("iso8859_5", "ISO-8859-5", ["CP28595"]), ("iso8859_6", "ISO-8859-6", ["CP28596"]),
    ("iso8859_7", "ISO-8859-7", ["CP28597"]), ("iso8859_8", "ISO-8859-8", ["CP28598"]),
    ("iso8859_9", "ISO-8859-9", ["LATIN5", "CP28599"]),
    ("iso8859_10", "ISO-8859-10", ["LATIN6"]),
    ("iso8859_11", "ISO-8859-11", []),
    ("iso8859_13", "ISO-8859-13", ["LATIN7", "CP28603"]),
    ("iso8859_14", "ISO-8859-14", ["LATIN8"]),
    ("iso8859_15", "ISO-8859-15", ["LATIN9", "CP28605"]),
    ("iso8859_16", "ISO-8859-16", ["LATIN10"]),
    ("koi8_r", "KOI8-R", ["CP20866"]), ("koi8_u", "KOI8-U", ["CP21866"]),
    ("mac_roman", "MAC-ROMAN", ["MACINTOSH", "CP10000"]),
    ("mac_cyrillic", "MAC-CYRILLIC", []),
    ("mac_greek", "MAC-GREEK", []), ("mac_turkish", "MAC-TURKISH", []),
    ("mac_latin2", "MAC-LATIN2", []), ("mac_iceland", "MAC-ICELAND", []),
]

# Includes common Windows, IBM, JIS, KS and Big5 DBCS families. EUC-JP uses
# a 3-byte JIS X 0212 form and is included because the table format supports it.
DBCS_ALL = [
    ("cp932", "CP932", ["MS932", "WINDOWS-31J", "SHIFT_JIS", "SHIFT-JIS", "SJIS", "MS-KANJI"]),
    ("gbk", "CP936", ["MS936", "WINDOWS-936", "GBK"]),
    ("gb18030", "GB18030", ["GB-18030", "CP54936"]),
    ("cp949", "CP949", ["UHC", "WINDOWS-949", "MS949", "KS_C_5601-1987"]),
    ("cp950", "CP950", ["MS950", "WINDOWS-950"]),
    ("euc_kr", "EUC-KR", ["CP51949"]),
    ("big5", "BIG5", []),
    ("big5hkscs", "BIG5-HKSCS", ["HKSCS"]),
    ("gb2312", "GB2312", ["EUC-CN", "CP51936"]),
    ("shift_jis", "SHIFT-JIS-STD", ["SHIFT-JIS-STRICT", "JIS-SHIFT-JIS"]),
    ("johab", "JOHAB", ["CP1361"]),
    ("euc_jp", "EUC-JP", ["CP20932", "CP51932"]),
    ("euc_jisx0213", "EUC-JISX0213", []),
    ("shift_jisx0213", "SHIFT-JISX0213", []),
    ("euc_jis_2004", "EUC-JIS-2004", []),
    ("shift_jis_2004", "SHIFT-JIS-2004", []),
]

# Record layouts are explicitly little-endian and independent of C structure packing.
# FWD: bytes[4], code_len, scalar_count, reserved[2], scalars[4] (U32 LE).
# REV: scalars[4] (U32 LE), scalar_count, code_len, bytes[4], reserved[2].
FWD_STRUCT = struct.Struct("<4sBBH4I")
REV_STRUCT = struct.Struct("<4IBB4sH")
U32_STRUCT = struct.Struct("<I")


def codec_exists(name: str) -> bool:
    try:
        codecs.lookup(name)
        return True
    except LookupError:
        return False


def decode_prefix(codec: str, raw: bytes):
    """Return (decoded scalars, pending bytes), or None for invalid prefix."""
    dec = codecs.getincrementaldecoder(codec)(errors="strict")
    try:
        text = dec.decode(raw, final=False)
    except UnicodeDecodeError:
        return None
    state = dec.getstate()
    if not isinstance(state, tuple) or len(state) != 2:
        raise ValueError("%s: unsupported decoder state API" % codec)
    pending, state_flag = state
    if state_flag:
        raise ValueError("%s: stateful codec cannot be emitted as a stateless TBL" % codec)
    return tuple(ord(ch) for ch in text), bytes(pending)


def enumerate_gb18030():
    """Enumerate GB18030's 1-, 2-, and 4-byte grammar without prefix-tree blowup."""
    found = {}

    def add(raw: bytes):
        try:
            text = raw.decode("gb18030", errors="strict")
        except UnicodeDecodeError:
            return
        if text:
            seq = tuple(ord(ch) for ch in text)
            if len(seq) > MAX_SCALARS:
                raise ValueError("gb18030: mapping %s exceeds scalar limit" % raw.hex())
            found[raw] = seq

    # Single-byte mappings (including any codec-specific 0x80 mapping).
    for b in range(256):
        add(bytes((b,)))

    # Two-byte form: lead 81..FE, trail 40..FE excluding 7F and digits.
    for lead in range(0x81, 0xFF):
        for trail in range(0x40, 0xFF):
            if trail == 0x7F or 0x30 <= trail <= 0x39:
                continue
            add(bytes((lead, trail)))

    # Four-byte form: 81..FE 30..39 81..FE 30..39.
    for b1 in range(0x81, 0xFF):
        for b2 in range(0x30, 0x3A):
            for b3 in range(0x81, 0xFF):
                prefix = bytes((b1, b2, b3))
                for b4 in range(0x30, 0x3A):
                    add(prefix + bytes((b4,)))
    return found


def enumerate_forward(codec: str, max_len: int):
    """Enumerate complete stateless code units by expanding only pending prefixes."""
    if codec == "gb18030":
        if max_len < 4:
            raise ValueError("gb18030 requires --max-code-len 4")
        return enumerate_gb18030()
    found = {}

    def visit(prefix: bytes):
        result = decode_prefix(codec, prefix)
        if result is None:
            return
        scalars, pending = result
        if pending:
            if len(prefix) >= max_len:
                return
            for b in range(256):
                visit(prefix + bytes((b,)))
            return
        if scalars:
            if len(scalars) > MAX_SCALARS:
                raise ValueError("%s: mapping %s has %d Unicode scalars (max %d)" %
                                 (codec, prefix.hex(), len(scalars), MAX_SCALARS))
            if len(prefix) > max_len:
                raise ValueError("%s: code length exceeds configured maximum" % codec)
            if prefix in found and found[prefix] != scalars:
                raise ValueError("%s: conflicting forward mapping for %s" % (codec, prefix.hex()))
            found[prefix] = scalars

    for b in range(256):
        visit(bytes((b,)))
    return found


def build_reverse(codec: str, forward: dict[bytes, tuple[int, ...]], max_len: int):
    """Build independent canonical reverse mappings for scalars and decoded sequences.

    Scan the complete BMP to retain encoder-only BMP aliases from the Python
    codec database. For supplementary scalars, test every scalar exposed by
    the decoder table. This avoids more than a million failed encode calls for
    every legacy DBCS codec while retaining the complete supplementary
    repertoire represented by its forward mapping.
    """
    reverse = {}
    candidates = list(range(0x10000))
    supplementary = sorted({c for seq in forward.values() for c in seq if c > 0xFFFF})
    candidates.extend(supplementary)
    for scalar in candidates:
        if 0xD800 <= scalar <= 0xDFFF:
            continue
        try:
            raw = chr(scalar).encode(codec, errors="strict")
        except UnicodeEncodeError:
            continue
        if not raw or len(raw) > max_len:
            continue
        reverse[(scalar,)] = raw

    # Multi-scalar mappings are discoverable from the forward table. Use the
    # codec's own encoder to choose its canonical byte sequence.
    sequences = sorted({seq for seq in forward.values() if len(seq) > 1})
    for seq in sequences:
        text = "".join(chr(c) for c in seq)
        try:
            raw = text.encode(codec, errors="strict")
        except UnicodeEncodeError:
            continue
        if not raw or len(raw) > max_len:
            continue
        reverse[seq] = raw

    return reverse


def fwd_index(records):
    starts = []
    pos = 0
    for b in range(257):
        while pos < len(records) and records[pos][0][0] < b:
            pos += 1
        starts.append(pos)
    return starts


def rev_index(records):
    starts = []
    pos = 0
    for bucket in range(REV_INDEX_COUNT):
        while pos < len(records) and (records[pos][0][0] >> 12) < bucket:
            pos += 1
        starts.append(pos)
    return starts


def pack_fwd(key: bytes, scalars: tuple[int, ...]) -> bytes:
    key4 = key + b"\0" * (4 - len(key))
    vals = list(scalars) + [0] * (MAX_SCALARS - len(scalars))
    return FWD_STRUCT.pack(key4, len(key), len(scalars), 0, *vals)


def pack_rev(scalars: tuple[int, ...], key: bytes) -> bytes:
    vals = list(scalars) + [0] * (MAX_SCALARS - len(scalars))
    key4 = key + b"\0" * (4 - len(key))
    return REV_STRUCT.pack(*vals, len(scalars), len(key), key4, 0)


def build_table(codec: str, enc_name: str, out_path: Path, max_len: int):
    forward = enumerate_forward(codec, max_len)
    reverse = build_reverse(codec, forward, max_len)
    fwd_records = sorted(forward.items(), key=lambda x: x[0])
    rev_records = sorted(reverse.items(), key=lambda x: x[0])
    if not fwd_records or not rev_records:
        raise ValueError("%s: empty mapping" % codec)
    # The runtime can decide a character as soon as its exact code unit is
    # present only when no shorter code is a prefix of a longer one.
    for i in range(len(fwd_records) - 1):
        short = fwd_records[i][0]
        longer = fwd_records[i + 1][0]
        if len(longer) > len(short) and longer.startswith(short):
            raise ValueError("%s: code units are not prefix-free: %s / %s" %
                             (codec, short.hex(), longer.hex()))

    fidx = fwd_index(fwd_records)
    ridx = rev_index(rev_records)
    max_seen_code = max(len(k) for k, _ in fwd_records)
    max_seen_scalars = max(len(v) for _, v in fwd_records)
    if max_seen_code > MAX_CODE_BYTES:
        raise ValueError("%s: code length %d exceeds format limit %d" %
                         (codec, max_seen_code, MAX_CODE_BYTES))

    flags = 0
    if any(len(k) > 1 for k, _ in fwd_records): flags |= 0x0001
    if max_seen_scalars > 1: flags |= 0x0002
    if max_seen_code > 2: flags |= 0x0004

    rev_data_off = FWD_DATA_OFF + len(fwd_records) * FWD_SIZE
    file_size = rev_data_off + len(rev_records) * REV_SIZE
    if file_size > 0x7FFFFFFF:
        raise ValueError("%s: table exceeds DOS signed-long file offset limit" % codec)

    payload = bytearray()
    payload += b"".join(U32_STRUCT.pack(x) for x in fidx)
    payload += b"".join(U32_STRUCT.pack(x) for x in ridx)
    first_max = bytearray(256)
    for key, _ in fwd_records:
        first_max[key[0]] = max(first_max[key[0]], len(key))
    payload += first_max
    payload += b"".join(pack_fwd(k, v) for k, v in fwd_records)
    payload += b"".join(pack_rev(k, v) for k, v in rev_records)
    crc = zlib.crc32(payload) & 0xFFFFFFFF

    header = bytearray(HEADER_SIZE)
    header[0:8] = MAGIC
    struct.pack_into("<HHHH", header, 8, VERSION_MAJOR, VERSION_MINOR, HEADER_SIZE, flags)
    struct.pack_into("<BBHHH", header, 16, max_seen_code, max_seen_scalars,
                     FWD_SIZE, REV_SIZE, 0)
    en = enc_name.encode("ascii")
    py = codec.encode("ascii")
    if len(en) > 15 or len(py) > 15:
        raise ValueError("codec name too long for TBL header")
    header[24:40] = en + b"\0" * (16 - len(en))
    header[40:56] = py + b"\0" * (16 - len(py))
    struct.pack_into("<IIIIIIIIII", header, 56,
                     len(fwd_records), len(rev_records), FWD_INDEX_COUNT,
                     REV_INDEX_COUNT, FWD_INDEX_OFF, REV_INDEX_OFF,
                     FWD_LEN_OFF, FWD_DATA_OFF, rev_data_off, file_size)
    struct.pack_into("<I", header, 96, crc)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    with out_path.open("wb") as f:
        f.write(header)
        f.write(payload)

    return {
        "name": enc_name, "python_codec": codec,
        "forward": len(fwd_records), "reverse": len(rev_records),
        "multi_scalar": sum(1 for _, seq in fwd_records if len(seq) > 1),
        "non_bmp": sum(1 for _, seq in fwd_records if any(c > 0xFFFF for c in seq)),
        "file_bytes": file_size, "max_code_bytes": max_seen_code,
        "max_scalars": max_seen_scalars, "crc32": "%08X" % crc,
    }


def short_filename(enc_name: str) -> str:
    """Return a unique DOS 8.3-compatible stem for a table file."""
    explicit = {
        "SHIFT_JIS": "SJIS", "SHIFT-JIS-STD": "SJISSTD", "BIG5-HKSCS": "B5HKSCS",
        "EUC-JISX0213": "EUCJISX2", "SHIFT-JISX0213": "SJISX021",
        "EUC-JIS-2004": "EUCJIS04", "SHIFT-JIS-2004": "SJIS2004",
        "MAC-CYRILLIC": "MCYRIL", "MAC-GREEK": "MGREEK",
        "MAC-ICELAND": "MICELAND", "MAC-LATIN2": "MLATIN2",
        "MAC-ROMAN": "MROMAN", "MAC-TURKISH": "MTURKISH",
    }
    if enc_name in explicit:
        return explicit[enc_name]
    if enc_name.startswith("ISO-8859-"):
        return "I8859" + enc_name[len("ISO-8859-"):]
    stem = "".join(c for c in enc_name.upper() if c.isalnum())
    if len(stem) <= 8:
        return stem
    raise ValueError("no DOS 8.3 filename mapping for %s" % enc_name)


def select_items(spec: str, items):
    if spec.lower() == "all":
        return list(items)
    if spec.lower() == "none":
        return []
    table = {py.lower(): item for item in items for py in (item[0], item[1].lower())}
    result = []
    for name in [x.strip().lower() for x in spec.split(",") if x.strip()]:
        if name not in table:
            raise ValueError("unknown encoding '%s'" % name)
        item = table[name]
        if item not in result:
            result.append(item)
    return result


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", required=True, help="output directory for .TBL files")
    ap.add_argument("--sbcs", default="all", help="all, none, or comma-separated codec names")
    ap.add_argument("--dbcs", default="all", help="all, none, or comma-separated codec names")
    ap.add_argument("--max-code-len", type=int, default=4,
                    help="maximum encoded code-unit length (1..4; default 4)")
    args = ap.parse_args()
    if not 1 <= args.max_code_len <= MAX_CODE_BYTES:
        ap.error("--max-code-len must be between 1 and %d" % MAX_CODE_BYTES)

    try:
        sbcs = select_items(args.sbcs, SBCS_ALL)
        dbcs = select_items(args.dbcs, DBCS_ALL)
        outdir = Path(args.out)
        report = []
        for codec, name, aliases in sbcs + dbcs:
            if not codec_exists(codec):
                raise ValueError("Python codec unavailable: %s" % codec)
            if (codec, name, aliases) in sbcs:
                max_len = 1
            else:
                required_len = 4 if codec == "gb18030" else (3 if codec in ("euc_jp", "euc_jisx0213", "euc_jis_2004") else 2)
                if args.max_code_len < required_len:
                    raise ValueError("%s requires --max-code-len >= %d" % (codec, required_len))
                max_len = args.max_code_len
            path = outdir / (short_filename(name) + ".TBL")
            row = build_table(codec, name, path, max_len)
            row["aliases"] = ",".join(aliases)
            row["path"] = path.name
            report.append(row)
            print("%-14s fwd=%7d rev=%7d size=%9d max=%d/%d" %
                  (name, row["forward"], row["reverse"], row["file_bytes"],
                   row["max_code_bytes"], row["max_scalars"]))

        report_path = outdir / "REPORT.TXT"
        with report_path.open("w", encoding="ascii", newline="\r\n") as f:
            f.write("ENC external table report (format v1.0)\n")
            f.write("Generator: gen_tbl.py v1.0\n")
            f.write("Python: %s\n" % sys.version.replace("\n", " "))
            f.write("name\taliases\tpython_codec\tforward\treverse\tmulti_scalar\tnon_bmp\tbytes\tmax_code\tmax_scalars\tcrc32\tfile\n")
            for r in report:
                f.write("{name}\t{aliases}\t{python_codec}\t{forward}\t{reverse}\t{multi_scalar}\t{non_bmp}\t{file_bytes}\t{max_code_bytes}\t{max_scalars}\t{crc32}\t{path}\n".format(**r))
            f.write("TOTAL\t\t\t%d\t%d\t%d\t%d\t%d\t\t\t\n" %
                    (sum(r["forward"] for r in report), sum(r["reverse"] for r in report),
                     sum(r["multi_scalar"] for r in report), sum(r["non_bmp"] for r in report),
                     sum(r["file_bytes"] for r in report)))
        with (outdir / "ENCODING.TXT").open("w", encoding="ascii", newline="\r\n") as f:
            f.write("ENC_NAME|ALIASES|TABLE_FILE\n")
            for r in report:
                f.write("{name}|{aliases}|{path}\n".format(**r))

        # Remove stale tables only after all selected tables were generated.
        current = {r["path"] for r in report}
        for stale in outdir.glob("*.TBL"):
            if stale.name not in current:
                stale.unlink()

        with (outdir / "SHA256.TXT").open("w", encoding="ascii", newline="\r\n") as f:
            for table_path in sorted(outdir.glob("*.TBL"), key=lambda p: p.name.upper()):
                digest = hashlib.sha256(table_path.read_bytes()).hexdigest()
                f.write("%s  %s\n" % (digest, table_path.name))
        print("Generated", len(report), "tables in", str(outdir))
    except (LookupError, ValueError, OSError) as exc:
        print("error:", exc, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
