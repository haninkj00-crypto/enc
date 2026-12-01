ENC - DOS encoding converter with external mapping tables
========================================================

Overview
--------
ENC converts text between Unicode and a broad set of legacy encodings on
16-bit real-mode DOS. SBCS and stateless multibyte mappings are stored in
external .TBL files. The program does not link all mapping arrays into ENC.EXE
and does not load an entire mapping file into RAM.

The normal build includes algorithmic codecs for ASCII, UTF-8 and UTF-16LE/BE.
UTF-16LE and UTF-16BE remain separate names and separate byte-order choices,
but share their internal conversion routines. UTF-16LE is the convenient
Windows-oriented choice. UTF-16LE-BOM and UTF-16BE-BOM explicitly write a BOM.

Current implementation coverage
--------------------------------
  67 external mapping tables:
    51 single-byte character sets (SBCS)
    16 stateless multibyte sets, including 2-, 3- and 4-byte encodings

  The supplied tables contain:
    1,331,131 forward records
    1,324,891 reverse records
    104 multi-scalar forward mappings
    1,051,479 forward records containing non-BMP scalar values
    63,910,688 bytes of TBL mapping data

  GB18030 is included and accounts for approximately 53.4 MB. It is a real
  four-byte-capable mapping, not a two-byte approximation. Big5-HKSCS and the
  JIS X 0213/2004 variants include their multi-scalar mappings.

  These are the encodings in the shipped manifest, not a claim that every
  historical code page or stateful encoding is supported.

Build on a host with GCC or compatible C compiler
-------------------------------------------------
  make clean
  make
  make test

  The host build uses C89 with -Wall -Wextra -Werror -pedantic. The DOS
  executable locates TBL beside ENC.EXE, independent of the current directory.

  `ENC` is the production executable and excludes `TEST.C`. `make test` builds
  a separate `ENCCHK` self-test executable, runs it, then runs runtime, CLI
  and exhaustive table tests. This keeps the test harness and its buffers out
  of the DOS converter's resident data.

Build the native DOS executable with Microsoft C 6.0a
-----------------------------------------------------
  Requirements:
    - MS-DOS-compatible environment
    - Microsoft C 6.0a compiler and linker in PATH
    - Python 3.10 or later on the host if regenerating TBL files
    - INCLUDE and LIB configured for that installation
    - The complete TBL subdirectory beside ENC.EXE

  To regenerate all mapping tables on a host with Python 3:
    MAKTBL.BAT

  Or run the steps separately:
    python tools\gen_tbl.py --out TBL --sbcs all --dbcs all --max-code-len 4
    python tools\gen_registry.py TBL\ENCODING.TXT TBLREG.C
    python tools\test_tbl.py TBL

  Copy the generated TBL directory and source tree to DOS, then run:
    BUILD.BAT

  BUILD.BAT targets Microsoft C 6.0a, 16-bit real mode, large memory model,
  and 8086/8088 instructions (/AL /G0 /Ze /Lr). It first links ENCCHK.EXE
  with TEST.OBJ and runs ENCCHK.EXE /TEST. It then links production ENC.EXE
  without TEST.OBJ, so the self-test buffers do not occupy converter memory.
  The .TBL mapping data remains external. ENCCHK.EXE is left as an optional
  diagnostic executable; normal conversion uses ENC.EXE.

  Important verification status:
    - GCC C89 build: passed.
    - Separate ENCCHK self-test: passed.
    - C89 TBL runtime tests: passed.
    - All 67 Python mapping/index/CRC and prefix-free checks: passed.
    - CLI end-to-end conversions, LF/CRLF normalization (including UTF-16,
      recovery mode and buffer-boundary cases), malformed-input replacement,
      and temp-sidecar collision tests: passed.
    - AddressSanitizer and UndefinedBehaviorSanitizer self-test: passed.
    - Production ENC excludes TEST.C; host BSS is 33,304 bytes versus
      44,296 bytes for ENCCHK (11 KB of test-only BSS avoided).
    - Regenerated all 67 tables and confirmed their binary contents match.
    - Native MSC 6.0a compile/link and real DOS execution: not yet run in
      this build environment. BUILD.BAT is provided for that final target
      verification; a host build is not a substitute for it.

Use
---
  ENC /F CP949 /T UTF-8 /I IN.TXT /O OUT.TXT
  ENC /F UTF-8 /T CP932 /I IN.TXT /O OUT.TXT
  ENC /F Shift_JIS /T UTF-8 /I JAPAN.TXT /O UTF8.TXT
  ENC /F UTF-8 /T GB18030 /I IN.TXT /O OUT.TXT
  ENC /F UTF-8 /T BIG5-HKSCS /I IN.TXT /O OUT.TXT
  ENC /F UTF-8 /T UTF-16LE-BOM /I IN.TXT /O OUT.TXT
  ENC /F UTF-8 /T UTF-8 /EOL CRLF /I UNIX.TXT /O DOS.TXT
  ENC /F UTF-8 /T UTF-8 /EOL LF /I DOS.TXT /O UNIX.TXT
  TYPE IN.TXT | ENC /F CP949 /T UTF-8 > OUT.TXT

  /EOL KEEP (default) preserves CR and LF characters. /EOL LF normalizes
  CRLF, LF and lone CR to LF; /EOL CRLF normalizes all three to CRLF. CRLF is
  counted as one line break. This stage runs between Unicode decoding and
  output encoding, so it works for UTF-8, UTF-16LE/BE and table-backed encodings.
  CR at an input-buffer boundary is held until the following scalar is known.
  Unicode NEL, line separator and paragraph separator are left unchanged.
  BOM handling remains controlled by the encoding name; use matching *-BOM
  input/output names when the BOM must be retained (for example UTF-8-BOM).

  Strict mode is the default. /REPLACE or /ERRORS REPLACE substitutes
  malformed source sequences and unrepresentable Unicode characters.
  /STRICT or /ERRORS STRICT requests strict failure explicitly.

  Named output files are written to an unused same-directory sidecar (.T00
  through .T99), then installed only after successful conversion. If the DOS
  runtime cannot replace an existing destination directly, it uses an unused
  .B00 through .B99 backup and restores it if installation fails. Strict
  conversion errors do not replace an existing destination. Standard output
  cannot be rolled back after writing.

Encoding names and code-page aliases
------------------------------------
  Names are case-insensitive. Hyphen, underscore, space and dot separators
  are ignored when resolving table names, so CP-932 and CP932 resolve alike.

  Windows / IBM code-page names:
    CP932       Shift_JIS, SHIFT-JIS, SJIS, MS932, WINDOWS-31J, MS-KANJI
                The common Shift_JIS spelling selects the Windows CP932 map.
    CP936       GBK, MS936, WINDOWS-936
    CP949       UHC, MS949, KS_C_5601-1987, WINDOWS-949
    CP950       MS950, WINDOWS-950
    JOHAB       CP1361
    GB18030     CP54936, GB-18030
    EUC-JP      CP20932, CP51932
    EUC-KR      CP51949
    GB2312      CP51936, EUC-CN
    KOI8-R      CP20866
    KOI8-U      CP21866
    MAC-ROMAN   CP10000, MACINTOSH

  Strict JIS Shift_JIS is a separate table named SHIFT-JIS-STD. It can also
  be selected as SHIFT-JIS-STRICT. It is not silently treated as CP932.

  CP936/GBK and the stricter GB2312 table are kept separate. Likewise CP950
  and the generic BIG5 table are separate mapping sources, and Windows CP949
  (UHC) is distinct from EUC-KR/CP51949. This avoids silently substituting a
  larger vendor extension set for a stricter encoding.

  ISO-8859 Windows code-page aliases include CP28591..CP28599, CP28603 and
  CP28605 where applicable. The canonical names ISO-8859-n are always valid.
  The shipped manifest is the authoritative list of exact names and aliases:
  TBL\ENCODING.TXT.

  Algorithmic code pages (no .TBL file required):
    ASCII / US-ASCII / ISO646-US / CP20127
    UTF-8 / CP65001
    UTF-16LE / CP1200
    UTF-16BE / CP1201

  CP1200 is always little-endian and CP1201 big-endian. The plain CP1200 /
  CP1201 names accept and remove a matching BOM if present, but do not require
  one and do not emit one. Use UTF-16LE-BOM or UTF-16BE-BOM to require/write it.

External table layout and memory
--------------------------------
  Each TBL file contains a header, forward and reverse indexes, a first-byte
  length map, sorted forward records and sorted reverse records. Integer
  fields are explicitly little-endian; C structure packing is not used.

  TBL format v1 supports:
    - 1..4 encoded bytes per code unit
    - 1..4 Unicode scalars per mapping
    - Unicode scalar values through U+10FFFF (excluding surrogates)
    - independent forward and canonical reverse mappings
    - prefix-free encoded code units for unambiguous streaming decode

  One direction is opened per session. A session loads only its own index,
  uses an eight-record read cache, and does not retain all mapping records.
  The DOS large-model TblFile is approximately 1.6 KiB per session; actual
  MSC 6.0a structure sizes still need measurement. A normal conversion opens
  one input and one output session. Recovery mode opens four sessions.

  The TBL files are looked up under TBL\*.TBL relative to the executable
  directory. The DOS build uses MS C _pgmptr, so invoking ENC through PATH or
  from another current directory still finds the tables beside ENC.EXE. Keep
  the TBL directory with ENC.EXE. The generator, registry,
  report, SHA256 list and validation scripts are under tools/ and TBL/.

Mapping provenance and reproducibility
--------------------------------------
  tools\gen_tbl.py requires Python 3.10 or later and uses the host Python
  standard-library codec database.
  TBL\REPORT.TXT records the Python version and per-table counts, file sizes
  and CRC-32 values. Different Python releases may have codec mapping updates;
  use the same Python version when exact regeneration reproducibility matters.

  tools\test_tbl.py checks file structure, sorted records, indexes, CRC and
  every mapping against the host Python codec. TBL\SHA256.TXT lists complete
  file hashes. The DOS runtime validates the header, offsets, indexes and
  records on access. A full payload CRC scan is available as tbl_verify_crc()
  but is not performed automatically on every open because GB18030 is large.

Known limitations / not implemented
-----------------------------------
  - Stateful encodings such as ISO-2022-JP, ISO-2022-KR and HZ are not in the
    TBL registry. They need a separate state-machine codec layer.
  - TBL v1 does not support code units longer than four bytes or Unicode
    output sequences longer than four scalars.
  - Mapping tables are external in this build. A selectable static-embed
    generator/runtime path has not yet been implemented.
  - The eight-record cache is a conservative correctness-first setting.
    Random-access disk performance has not been benchmarked on real DOS
    hardware; large files on slow media may need a larger cache or a more
    selective on-disk index.
  - Native MSC 6.0a and real-mode DOS verification remains outstanding.

Project files
-------------
  MAIN.C                 DOS command-line interface
  CONVERT.C              streaming conversion pipeline
  EOL.C / EOL.H           streaming LF / CRLF normalization stage
  RECOVERY.C             CP437 mojibake -> CP949 recovery pipeline
  CODEC.H / CODECIO.*    algorithmic and table-backed session interfaces
  TBL.H / TBL.C          binary table reader, indexes and cache
  TBLREG.C               generated name / alias registry
  FROM\ / TO\            algorithmic ASCII, UTF-8 and UTF-16LE/BE codecs
  TBL\                   67 external mapping files and manifests
  tools\gen_tbl.py       TBL generator
  tools\gen_registry.py registry generator
  tools\test_tbl.py     exhaustive Python table validation
  tools\test_runtime.py C89 runtime lookup tests
  tools\test_cli.py     end-to-end command-line tests
  TEST.C                 separate C self-test harness (not linked into ENC)
  Makefile               host C89 build and test targets
  BUILD.BAT              MSC 6.0a DOS build
  MAKTBL.BAT             all-table generation and validation
  TBLFMT.TXT             ENCTBL1 binary format specification
