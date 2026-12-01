#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../TBL.H"

static int hexval(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static int parse_bytes(const char *s, unsigned char *out, unsigned int *n)
{
    int a, b;
    unsigned int count;
    count = 0;
    while (*s) {
        a = hexval((unsigned char)*s++);
        if (a < 0 || !*s) return 0;
        b = hexval((unsigned char)*s++);
        if (b < 0 || count >= TBL_MAX_CODE_BYTES) return 0;
        out[count++] = (unsigned char)((a << 4) | b);
    }
    *n = count;
    return count != 0;
}

static int parse_scalars(const char *s, U32 *out, unsigned int *n)
{
    char *end;
    unsigned long v;
    unsigned int count;
    count = 0;
    while (*s) {
        if (count >= TBL_MAX_SCALARS) return 0;
        v = strtoul(s, &end, 16);
        if (end == s || v > 0x10FFFFUL) return 0;
        out[count++] = (U32)v;
        if (*end == '\0') { s = end; break; }
        if (*end != ',') return 0;
        s = end + 1;
    }
    *n = count;
    return count != 0;
}

int main(int argc, char **argv)
{
    TblFile tbl;
    unsigned char bytes[8], expected_bytes[8];
    U32 scalars[TBL_MAX_SCALARS], expected_scalars[TBL_MAX_SCALARS];
    unsigned int nbytes, nscalars, expected_nbytes, expected_nscalars;
    unsigned int got_bytes, got_scalars, consumed;
    unsigned int stream_count;
    int rc;
    if (argc != 5) return 2;
    if (strcmp(argv[2], "F") == 0) {
        if (!tbl_open(&tbl, argv[1], TBL_OPEN_DECODE)) {
            fprintf(stderr, "cannot open/validate %s\n", argv[1]);
            return 3;
        }
        if (!tbl_verify_crc(&tbl)) { tbl_close(&tbl); return 9; }
        if (!parse_bytes(argv[3], bytes, &nbytes) ||
            !parse_scalars(argv[4], expected_scalars, &expected_nscalars)) {
            tbl_close(&tbl); return 4;
        }
        rc = tbl_lookup_forward(&tbl, bytes, nbytes, scalars,
                                TBL_MAX_SCALARS, &got_scalars);
        if (rc != 1 || got_scalars != expected_nscalars ||
            memcmp(scalars, expected_scalars, got_scalars * sizeof(U32)) != 0) {
            fprintf(stderr, "%s forward lookup failed (%d)\n", tbl_name(&tbl), rc);
            tbl_close(&tbl); return 5;
        }
        rc = tbl_decode_next(&tbl, bytes, nbytes, &consumed, scalars,
                             TBL_MAX_SCALARS, &stream_count, 1);
        if (rc != 1 || consumed != nbytes || stream_count != expected_nscalars ||
            memcmp(scalars, expected_scalars, stream_count * sizeof(U32)) != 0) {
            tbl_close(&tbl); return 10;
        }
        if (strcmp(tbl_name(&tbl), "CP949") == 0) {
            unsigned char ascii_byte;
            ascii_byte = 'A';
            consumed = 99; stream_count = 99;
            rc = tbl_decode_next(&tbl, &ascii_byte, 1, &consumed, scalars,
                                 TBL_MAX_SCALARS, &stream_count, 0);
            if (rc != 1 || consumed != 1 || stream_count != 1 ||
                scalars[0] != 0x41UL) {
                tbl_close(&tbl); return 13;
            }
            consumed = 99; stream_count = 99;
            rc = tbl_decode_next(&tbl, bytes, 1, &consumed, scalars,
                                 TBL_MAX_SCALARS, &stream_count, 0);
            if (rc != 0 || consumed != 0 || stream_count != 0) {
                tbl_close(&tbl); return 15;
            }
        }
        if (strcmp(tbl_name(&tbl), "EUC-JP") == 0) {
            consumed = 99; stream_count = 99;
            rc = tbl_decode_next(&tbl, bytes, 2, &consumed, scalars,
                                 TBL_MAX_SCALARS, &stream_count, 0);
            if (rc != 0 || consumed != 0 || stream_count != 0) {
                tbl_close(&tbl); return 16;
            }
            consumed = 99; stream_count = 99;
            rc = tbl_decode_next(&tbl, bytes, 3, &consumed, scalars,
                                 TBL_MAX_SCALARS, &stream_count, 0);
            if (rc != 1 || consumed != 3 || stream_count != 1 ||
                scalars[0] != 0x02D8UL) {
                tbl_close(&tbl); return 17;
            }
        }
        if (strcmp(tbl_name(&tbl), "GB18030") == 0) {
            unsigned char mixed[3];
            consumed = 99; stream_count = 99;
            rc = tbl_decode_next(&tbl, bytes, 3, &consumed, scalars,
                                 TBL_MAX_SCALARS, &stream_count, 0);
            if (rc != 0 || consumed != 0 || stream_count != 0) {
                tbl_close(&tbl); return 18;
            }
            consumed = 99; stream_count = 99;
            rc = tbl_decode_next(&tbl, bytes, 4, &consumed, scalars,
                                 TBL_MAX_SCALARS, &stream_count, 0);
            if (rc != 1 || consumed != 4 || stream_count != 1 ||
                scalars[0] != 0x1F600UL) {
                tbl_close(&tbl); return 19;
            }
            mixed[0] = 0x81; mixed[1] = 0x40; mixed[2] = 'A';
            rc = tbl_decode_next(&tbl, mixed, 3, &consumed, scalars,
                                 TBL_MAX_SCALARS, &stream_count, 0);
            if (rc != 1 || consumed != 2 || stream_count != 1 ||
                scalars[0] != 0x4E02UL) {
                tbl_close(&tbl); return 20;
            }
            rc = tbl_decode_next(&tbl, mixed + 2, 1, &consumed, scalars,
                                 TBL_MAX_SCALARS, &stream_count, 0);
            if (rc != 1 || consumed != 1 || stream_count != 1 ||
                scalars[0] != 'A') {
                tbl_close(&tbl); return 21;
            }
            mixed[0] = 0x81; mixed[1] = 0x30; mixed[2] = 0x81;
            rc = tbl_decode_next(&tbl, mixed, 3, &consumed, scalars,
                                 TBL_MAX_SCALARS, &stream_count, 0);
            if (rc != 0 || consumed != 0 || stream_count != 0) {
                tbl_close(&tbl); return 22;
            }
            rc = tbl_decode_next(&tbl, mixed, 3, &consumed, scalars,
                                 TBL_MAX_SCALARS, &stream_count, 1);
            if (rc != -1) { tbl_close(&tbl); return 23; }
            mixed[2] = 'A';
            rc = tbl_decode_next(&tbl, mixed, 3, &consumed, scalars,
                                 TBL_MAX_SCALARS, &stream_count, 0);
            if (rc != -1) { tbl_close(&tbl); return 24; }
        }
    } else if (strcmp(argv[2], "R") == 0) {
        if (!tbl_open(&tbl, argv[1], TBL_OPEN_ENCODE)) {
            fprintf(stderr, "cannot open/validate %s\n", argv[1]);
            return 3;
        }
        if (!tbl_verify_crc(&tbl)) { tbl_close(&tbl); return 11; }
        if (!parse_scalars(argv[3], scalars, &nscalars) ||
            !parse_bytes(argv[4], expected_bytes, &expected_nbytes)) {
            tbl_close(&tbl); return 6;
        }
        rc = tbl_lookup_reverse(&tbl, scalars, nscalars, bytes,
                                sizeof(bytes), &got_bytes);
        if (rc != 1 || got_bytes != expected_nbytes ||
            memcmp(bytes, expected_bytes, got_bytes) != 0) {
            fprintf(stderr, "%s reverse lookup failed (%d)\n", tbl_name(&tbl), rc);
            tbl_close(&tbl); return 7;
        }
        rc = tbl_encode_next(&tbl, scalars, nscalars, &consumed, bytes,
                             sizeof(bytes), &got_bytes, 1);
        if (rc != 1 || consumed != nscalars || got_bytes != expected_nbytes ||
            memcmp(bytes, expected_bytes, got_bytes) != 0) {
            tbl_close(&tbl); return 12;
        }
        if (strcmp(tbl_name(&tbl), "BIG5-HKSCS") == 0 && nscalars == 2) {
            consumed = 99; got_bytes = 99;
            rc = tbl_encode_next(&tbl, scalars, 1, &consumed, bytes,
                                 sizeof(bytes), &got_bytes, 0);
            if (rc != 0 || consumed != 0 || got_bytes != 0) {
                tbl_close(&tbl); return 14;
            }
            /* An ordinary scalar with no longer sequence prefix must not wait. */
            scalars[0] = 'A';
            consumed = 99; got_bytes = 99;
            rc = tbl_encode_next(&tbl, scalars, 1, &consumed, bytes,
                                 sizeof(bytes), &got_bytes, 0);
            if (rc != 1 || consumed != 1 || got_bytes != 1 || bytes[0] != 'A') {
                tbl_close(&tbl); return 20;
            }
        }
    } else {
        tbl_close(&tbl); return 8;
    }
    tbl_close(&tbl);
    puts("OK");
    return 0;
}
