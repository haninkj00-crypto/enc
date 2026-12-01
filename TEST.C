#include <stdio.h>
#include <string.h>
#include "CODEC.H"
#include "CODECIO.H"
#include "CONVERT.H"
#include "ERROR.H"
#include "TBL.H"

static int same_bytes(const unsigned char *a, const unsigned char *b,
                      unsigned int n)
{
    return memcmp(a, b, n) == 0;
}

static int test_aliases(void)
{
    const TblEncoding *a, *b;
    a = tbl_find_encoding("Shift_JIS");
    b = tbl_find_encoding("CP932");
    if (a == NULL || b == NULL || a != b) return 1;
    if (tbl_find_encoding("MS932") != b) return 2;
    if (tbl_find_encoding("windows-31j") != b) return 3;
    a = tbl_find_encoding("CP-1361");
    b = tbl_find_encoding("JOHAB");
    if (a == NULL || a != b) return 4;
    if (tbl_find_encoding("GBK") != tbl_find_encoding("CP936")) return 5;
    if (tbl_find_encoding("CP819") != tbl_find_encoding("ISO-8859-1")) return 6;
    if (tbl_find_encoding("CP10000") != tbl_find_encoding("MAC-ROMAN")) return 7;
    if (tbl_find_encoding("SHIFT-JIS-STRICT") == NULL) return 8;
    if (tbl_find_encoding("CP20932") != tbl_find_encoding("EUC-JP")) return 9;
    if (tbl_find_encoding("CP51932") != tbl_find_encoding("EUC-JP")) return 10;
    if (tbl_find_encoding("CP51949") != tbl_find_encoding("EUC-KR")) return 11;
    if (tbl_find_encoding("CP51936") != tbl_find_encoding("GB2312")) return 12;
    if (tbl_find_encoding("CP54936") != tbl_find_encoding("GB18030")) return 13;
    if (tbl_find_encoding("MS949") != tbl_find_encoding("CP949")) return 14;
    if (tbl_find_encoding("KS_C_5601-1987") != tbl_find_encoding("CP949")) return 17;
    if (tbl_find_encoding("CP28592") != tbl_find_encoding("ISO-8859-2")) return 15;
    if (tbl_find_encoding("CP28605") != tbl_find_encoding("ISO-8859-15")) return 16;
    return 0;
}

static int test_cp949(void)
{
    static TblFile tbl;
    unsigned char bytes[4], out[4];
    U32 scalars[4];
    unsigned int n, used, count, written;
    int rc;
    bytes[0] = 0xB0; bytes[1] = 0xA1;
    if (!tbl_open_encoding(&tbl, "CP949", TBL_OPEN_DECODE)) return 10;
    rc = tbl_lookup_forward(&tbl, bytes, 2, scalars, 4, &n);
    if (rc != 1 || n != 1 || scalars[0] != 0xAC00UL) { tbl_close(&tbl); return 11; }
    used = 0; count = 0;
    rc = tbl_decode_next(&tbl, bytes, 1, &used, scalars, 4, &count, 0);
    if (rc != 0 || used != 0 || count != 0) { tbl_close(&tbl); return 12; }
    used = 0; count = 0;
    rc = tbl_decode_next(&tbl, bytes, 2, &used, scalars, 4, &count, 0);
    if (rc != 1 || used != 2 || count != 1 || scalars[0] != 0xAC00UL) { tbl_close(&tbl); return 13; }
    if (!tbl_verify_crc(&tbl)) { tbl_close(&tbl); return 14; }
    tbl_close(&tbl);

    if (!tbl_open_encoding(&tbl, "CP949", TBL_OPEN_ENCODE)) return 15;
    scalars[0] = 0xAC00UL;
    rc = tbl_lookup_reverse(&tbl, scalars, 1, out, 4, &n);
    if (rc != 1 || n != 2 || !same_bytes(out, bytes, 2)) { tbl_close(&tbl); return 16; }
    used = 0; written = 0;
    rc = tbl_encode_next(&tbl, scalars, 1, &used, out, 4, &written, 1);
    if (rc != 1 || used != 1 || written != 2 || !same_bytes(out, bytes, 2)) { tbl_close(&tbl); return 17; }
    scalars[0] = 0x110000UL;
    if (tbl_encode_next(&tbl, scalars, 1, &used, out, 4, &written, 0) != -1) {
        tbl_close(&tbl); return 18;
    }
    tbl_close(&tbl);
    return 0;
}

static int test_hkscs(void)
{
    static TblFile tbl;
    unsigned char code[2];
    U32 seq[4];
    unsigned int used, count, n;
    int rc;
    code[0] = 0x88; code[1] = 0x62;
    if (!tbl_open_encoding(&tbl, "BIG5-HKSCS", TBL_OPEN_DECODE)) return 20;
    rc = tbl_lookup_forward(&tbl, code, 2, seq, 4, &count);
    if (rc != 1 || count != 2 || seq[0] != 0x00CAUL || seq[1] != 0x0304UL) {
        tbl_close(&tbl); return 21;
    }
    tbl_close(&tbl);
    if (!tbl_open_encoding(&tbl, "HKSCS", TBL_OPEN_ENCODE)) return 22;
    used = 99; n = 99;
    rc = tbl_encode_next(&tbl, seq, 1, &used, code, 2, &n, 0);
    if (rc != 0 || used != 0 || n != 0) { tbl_close(&tbl); return 23; }
    used = 0; n = 0;
    rc = tbl_encode_next(&tbl, seq, 2, &used, code, 2, &n, 0);
    if (rc != 1 || used != 2 || n != 2 || code[0] != 0x88 || code[1] != 0x62) {
        tbl_close(&tbl); return 24;
    }
    tbl_close(&tbl);
    return 0;
}

static int test_codepages(void)
{
    static DecoderSession d;
    static EncoderSession e;
    unsigned char in[4], out[8];
    U32 scalars[4];
    unsigned int used, count, n;
    int rc;
    in[0] = 0x82; in[1] = 0xA0;
    if (codec_open_decoder(&d, "Shift_JIS") != 1) return 30;
    if (strcmp(tbl_name(&d.table), "CP932") != 0) { codec_close_decoder(&d); return 31; }
    rc = codec_decode_next(&d, in, 2, &used, scalars, 4, &count, 0);
    codec_close_decoder(&d);
    if (rc != 1 || used != 2 || count != 1 || scalars[0] != 0x3042UL) return 32;

    if (codec_open_encoder(&e, "CP1361") != 1) return 33;
    codec_close_encoder(&e);
    if (codec_open_decoder(&d, "CP1361") != 1) return 34;
    codec_close_decoder(&d);

    in[0] = 0x90; in[1] = 0x30; in[2] = 0x81; in[3] = 0x30;
    if (codec_open_decoder(&d, "GB18030") != 1) return 35;
    rc = codec_decode_next(&d, in, 3, &used, scalars, 4, &count, 0);
    if (rc != 0 || used != 0 || count != 0) { codec_close_decoder(&d); return 36; }
    rc = codec_decode_next(&d, in, 4, &used, scalars, 4, &count, 0);
    codec_close_decoder(&d);
    if (rc != 1 || used != 4 || count != 1 || scalars[0] != 0x10000UL) return 37;
    if (codec_open_encoder(&e, "GB18030") != 1) return 38;
    used = 0; n = 0;
    rc = codec_encode_next(&e, scalars, 1, &used, out, sizeof(out), &n, 1);
    codec_close_encoder(&e);
    if (rc != 1 || used != 1 || n != 4 || !same_bytes(out, in, 4)) return 39;

    /* GB18030 uses both two- and four-byte forms with the same first byte.
       A complete two-byte character followed by ASCII must not be mistaken
       for an incomplete four-byte prefix. */
    in[0] = 0x81; in[1] = 0x40; in[2] = 'A';
    if (codec_open_decoder(&d, "GB18030") != 1) return 40;
    used = 99; count = 99;
    rc = codec_decode_next(&d, in, 3, &used, scalars, 4, &count, 0);
    if (rc != 1 || used != 2 || count != 1 || scalars[0] != 0x4E02UL) {
        codec_close_decoder(&d); return 41;
    }
    used = 99; count = 99;
    rc = codec_decode_next(&d, in + 2, 1, &used, scalars, 4, &count, 0);
    codec_close_decoder(&d);
    if (rc != 1 || used != 1 || count != 1 || scalars[0] != 'A') return 42;

    in[0] = 0x81; in[1] = 0x30; in[2] = 0x81;
    if (codec_open_decoder(&d, "GB18030") != 1) return 43;
    used = 99; count = 99;
    rc = codec_decode_next(&d, in, 3, &used, scalars, 4, &count, 0);
    if (rc != 0 || used != 0 || count != 0) { codec_close_decoder(&d); return 44; }
    rc = codec_decode_next(&d, in, 3, &used, scalars, 4, &count, 1);
    codec_close_decoder(&d);
    if (rc != -1) return 45;
    in[2] = 'A';
    if (codec_open_decoder(&d, "GB18030") != 1) return 46;
    rc = codec_decode_next(&d, in, 3, &used, scalars, 4, &count, 0);
    codec_close_decoder(&d);
    if (rc != -1) return 47;
    return 0;
}

static int test_utf8(void)
{
    unsigned char out[4], in[4];
    unsigned char bad2[2], bad3[3], incomplete[2];
    unsigned int written, used;
    U32 scalar;
    if (!codec_encode_utf8(0x10FFFFUL, out, &written) || written != 4) return 35;
    if (codec_decode_utf8(out, written, &used, &scalar) != 1 ||
        used != 4 || scalar != 0x10FFFFUL) return 36;
    if (codec_encode_utf8(0xD800UL, out, &written)) return 37;
    if (codec_encode_utf8(0x110000UL, out, &written)) return 38;
    in[0] = 0xED; in[1] = 0xA0; in[2] = 0x80;
    if (codec_decode_utf8(in, 3, &used, &scalar) >= 0) return 39;

    bad2[0] = 0xE2; bad2[1] = (unsigned char)'A';
    if (codec_decode_utf8(bad2, 2, &used, &scalar) != -1) return 40;
    if (conversion_invalid_consume("UTF-8", bad2, 2) != 1) return 41;
    incomplete[0] = 0xE2; incomplete[1] = 0x82;
    if (codec_decode_utf8(incomplete, 2, &used, &scalar) != 0) return 42;

    bad3[0] = 0xF0; bad3[1] = 0x9F; bad3[2] = (unsigned char)'A';
    if (codec_decode_utf8(bad3, 3, &used, &scalar) != -1) return 43;
    if (conversion_invalid_consume("CP65001", bad3, 3) != 2) return 44;
    if (conversion_incomplete_consume("UTF-16LE", 3) != 3) return 45;
    return 0;
}

static int test_utf16(void)
{
    unsigned char le[4], be[4], out[8], ascii[2];
    unsigned int used, n;
    U32 scalar;
    const Decoder *d;
    const Encoder *e;
    le[0] = 0x3D; le[1] = 0xD8; le[2] = 0x00; le[3] = 0xDE;
    be[0] = 0xD8; be[1] = 0x3D; be[2] = 0xDE; be[3] = 0x00;
    if (codec_decode_utf16le(le, 4, &used, &scalar) != 1 ||
        used != 4 || scalar != 0x1F600UL) return 40;
    if (codec_decode_utf16be(be, 4, &used, &scalar) != 1 ||
        used != 4 || scalar != 0x1F600UL) return 41;
    if (!codec_encode_utf16le(scalar, out, &n) || n != 4 || !same_bytes(out, le, 4)) return 42;
    if (!codec_encode_utf16be(scalar, out, &n) || n != 4 || !same_bytes(out, be, 4)) return 43;

    d = codec_find_decoder("CP1200");
    e = codec_find_encoder("CP1200");
    if (d == NULL || e == NULL || d->decode != codec_decode_utf16le ||
        e->encode != codec_encode_utf16le) return 44;
    d = codec_find_decoder("CP1201");
    e = codec_find_encoder("CP1201");
    if (d == NULL || e == NULL || d->decode != codec_decode_utf16be ||
        e->encode != codec_encode_utf16be) return 45;
    d = codec_find_decoder("CP65001");
    e = codec_find_encoder("CP65001");
    if (d == NULL || e == NULL || d->decode != codec_decode_utf8 ||
        e->encode != codec_encode_utf8) return 46;

    ascii[0] = 0x7F;
    if (codec_decode_ascii(ascii, 1, &used, &scalar) != 1 ||
        used != 1 || scalar != 0x7FUL) return 47;
    ascii[0] = 0x80;
    if (codec_decode_ascii(ascii, 1, &used, &scalar) >= 0) return 48;
    if (!codec_encode_ascii(0x7FUL, out, &n) || n != 1 || out[0] != 0x7F) return 49;
    if (codec_encode_ascii(0x80UL, out, &n)) return 50;
    if (codec_find_decoder("CP20127") == NULL ||
        codec_find_encoder("US-ASCII") == NULL) return 51;
    return 0;
}

static int test_file_conversion(void)
{
    FILE *f;
    unsigned char got[16];
    static const unsigned char cp949[] = { 0xB0, 0xA1 };
    static const unsigned char utf8[] = { 0xEA, 0xB0, 0x80 };
    static const unsigned char sjis[] = { 0x82, 0xA0 };
    static const unsigned char sjis_utf8[] = { 0xE3, 0x81, 0x82 };
    static const unsigned char recovery_utf8[] = { 0xE2, 0x96, 0x91, 0xC3, 0xAD };
    ConversionError error;
    unsigned int n;
    int rc;

    remove("ETIN.TMP"); remove("ETOUT.TMP");
    f = fopen("ETIN.TMP", "wb");
    if (f == NULL) return 50;
    if (fwrite(cp949, 1, sizeof(cp949), f) != sizeof(cp949) || fclose(f) != 0) return 51;
    rc = convert_file("CP949", "UTF-8", "ETIN.TMP", "ETOUT.TMP", 0, EOL_KEEP, &error);
    if (rc != 0) { remove("ETIN.TMP"); remove("ETOUT.TMP"); return 52; }
    f = fopen("ETOUT.TMP", "rb");
    if (!f) { remove("ETIN.TMP"); remove("ETOUT.TMP"); return 53; }
    n = (unsigned int)fread(got, 1, sizeof(got), f);
    if (ferror(f) || fclose(f) != 0 || n != sizeof(utf8) || !same_bytes(got, utf8, n)) {
        remove("ETIN.TMP"); remove("ETOUT.TMP"); return 54;
    }

    f = fopen("ETIN.TMP", "wb");
    if (!f) { remove("ETIN.TMP"); remove("ETOUT.TMP"); return 55; }
    if (fwrite(sjis_utf8, 1, sizeof(sjis_utf8), f) != sizeof(sjis_utf8) || fclose(f) != 0) {
        remove("ETIN.TMP"); remove("ETOUT.TMP"); return 56;
    }
    rc = convert_file("UTF-8", "Shift_JIS", "ETIN.TMP", "ETOUT.TMP", 0, EOL_KEEP, &error);
    if (rc != 0) { remove("ETIN.TMP"); remove("ETOUT.TMP"); return 57; }
    f = fopen("ETOUT.TMP", "rb");
    if (!f) { remove("ETIN.TMP"); remove("ETOUT.TMP"); return 58; }
    n = (unsigned int)fread(got, 1, sizeof(got), f);
    if (ferror(f) || fclose(f) != 0 || n != sizeof(sjis) || !same_bytes(got, sjis, n)) {
        remove("ETIN.TMP"); remove("ETOUT.TMP"); return 59;
    }

    f = fopen("ETIN.TMP", "wb");
    if (!f) { remove("ETIN.TMP"); remove("ETOUT.TMP"); return 60; }
    if (fwrite(recovery_utf8, 1, sizeof(recovery_utf8), f) != sizeof(recovery_utf8) || fclose(f) != 0) {
        remove("ETIN.TMP"); remove("ETOUT.TMP"); return 61;
    }
    rc = convert_file_recovery("UTF-8", "UTF-8", "ETIN.TMP", "ETOUT.TMP", 0, EOL_KEEP, &error);
    if (rc != 0) { remove("ETIN.TMP"); remove("ETOUT.TMP"); return 62; }
    f = fopen("ETOUT.TMP", "rb");
    if (!f) { remove("ETIN.TMP"); remove("ETOUT.TMP"); return 63; }
    n = (unsigned int)fread(got, 1, sizeof(got), f);
    if (ferror(f) || fclose(f) != 0 || n != sizeof(utf8) || !same_bytes(got, utf8, n)) {
        remove("ETIN.TMP"); remove("ETOUT.TMP"); return 64;
    }
    remove("ETIN.TMP"); remove("ETOUT.TMP");
    return 0;
}


static int test_eol(void)
{
    EOLState state;
    U32 out[3];
    unsigned int count;

    eol_init(&state, EOL_CRLF);
    if (!eol_push(&state, 0x0DUL, out, &count) || count != 0) return 70;
    if (!eol_push(&state, 0x0AUL, out, &count) || count != 2 ||
        out[0] != 0x0DUL || out[1] != 0x0AUL) return 71;
    if (!eol_push(&state, 0x0DUL, out, &count) || count != 0) return 72;
    if (!eol_push(&state, (U32)'X', out, &count) || count != 3 ||
        out[0] != 0x0DUL || out[1] != 0x0AUL || out[2] != (U32)'X') return 73;
    if (!eol_push(&state, 0x0DUL, out, &count) || count != 0) return 74;
    {
        U32 last[2];
        unsigned int last_count;
        if (!eol_finish(&state, last, &last_count) || last_count != 2 ||
            last[0] != 0x0DUL || last[1] != 0x0AUL) return 75;
    }

    eol_init(&state, EOL_LF);
    if (!eol_push(&state, 0x0DUL, out, &count) || count != 0) return 76;
    if (!eol_push(&state, (U32)'Y', out, &count) || count != 2 ||
        out[0] != 0x0AUL || out[1] != (U32)'Y') return 77;
    eol_init(&state, EOL_KEEP);
    if (!eol_push(&state, 0x0DUL, out, &count) || count != 1 ||
        out[0] != 0x0DUL) return 78;
    if (!eol_push(&state, 0x0AUL, out, &count) || count != 1 ||
        out[0] != 0x0AUL) return 79;
    return 0;
}

int codec_self_test(void)
{
    int rc;
    rc = test_aliases(); if (rc) return rc;
    rc = test_cp949(); if (rc) return rc;
    rc = test_hkscs(); if (rc) return rc;
    rc = test_codepages(); if (rc) return rc;
    rc = test_utf8(); if (rc) return rc;
    rc = test_utf16(); if (rc) return rc;
    rc = test_file_conversion(); if (rc) return rc;
    rc = test_eol(); if (rc) return rc;
    puts("OK");
    return 0;
}
