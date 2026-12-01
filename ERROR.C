#include <stddef.h>
#include "ERROR.H"
#include "TBL.H"

static int encoding_starts(const char *name, const char *prefix)
{
    unsigned char a, b;
    while (*prefix) {
        if (!*name) return 0;
        a = (unsigned char)*name++;
        b = (unsigned char)*prefix++;
        if (a >= 'a' && a <= 'z') a = (unsigned char)(a - 'a' + 'A');
        if (b >= 'a' && b <= 'z') b = (unsigned char)(b - 'a' + 'A');
        if (a != b) return 0;
    }
    return 1;
}

void conversion_error_clear(ConversionError *e)
{
    if (e == NULL) return;
    e->name = NULL;
    e->detail = NULL;
    e->offset = 0;
    e->byte_count = 0;
    e->scalar = 0;
    e->has_scalar = 0;
    e->replaced_input = 0;
    e->replaced_output = 0;
    e->replaced_recovery = 0;
}

void conversion_error_simple(ConversionError *e, const char *name,
                             const char *detail)
{
    if (e == NULL) return;
    e->name = name;
    e->detail = detail;
    e->offset = 0;
    e->byte_count = 0;
    e->has_scalar = 0;
}

void conversion_error_bytes(ConversionError *e, const char *name,
                            const char *detail, unsigned long offset,
                            const unsigned char *p, unsigned int n)
{
    unsigned int i;
    if (e == NULL) return;
    e->name = name;
    e->detail = detail;
    e->offset = offset;
    e->byte_count = n > sizeof(e->bytes) ? sizeof(e->bytes) : n;
    for (i = 0; i < e->byte_count; ++i) e->bytes[i] = p[i];
    e->has_scalar = 0;
}

void conversion_error_scalar(ConversionError *e, const char *name,
                             const char *detail, unsigned long offset, U32 scalar)
{
    if (e == NULL) return;
    e->name = name;
    e->detail = detail;
    e->offset = offset;
    e->byte_count = 0;
    e->scalar = scalar;
    e->has_scalar = 1;
}

const char *conversion_input_error_name(const char *encoding)
{
    if (encoding_starts(encoding, "UTF-8") ||
        codec_name_equal(encoding, "CP65001")) return "INVALID_UTF8";
    if (encoding_starts(encoding, "UTF-16") ||
        codec_name_equal(encoding, "CP1200") ||
        codec_name_equal(encoding, "CP1201")) return "INVALID_UTF16";
    if (codec_name_equal(encoding, "ASCII") ||
        codec_name_equal(encoding, "US-ASCII") ||
        codec_name_equal(encoding, "ISO646-US") ||
        codec_name_equal(encoding, "ANSI_X3.4-1968") ||
        codec_name_equal(encoding, "CP20127")) return "INVALID_ASCII";
    if (codec_name_equal(encoding, "CP949")) return "INVALID_CP949";
    if (codec_name_equal(encoding, "CP1252")) return "INVALID_CP1252";
    if (tbl_find_encoding(encoding) != NULL) return "INVALID_TABLE_ENCODING";
    return "INVALID_INPUT";
}

unsigned int conversion_invalid_consume(const char *encoding,
                                        const unsigned char *bytes,
                                        unsigned int available)
{
    unsigned int a, b, expected, i;

    if (available == 0 || bytes == NULL) return 0;
    if (encoding_starts(encoding, "UTF-16") ||
        codec_name_equal(encoding, "CP1200") ||
        codec_name_equal(encoding, "CP1201"))
        return available >= 2 ? 2 : 1;

    if (!encoding_starts(encoding, "UTF-8") &&
        !codec_name_equal(encoding, "CP65001")) return 1;

    a = bytes[0];
    if (a >= 0xC2U && a <= 0xDFU) expected = 2;
    else if (a >= 0xE0U && a <= 0xEFU) expected = 3;
    else if (a >= 0xF0U && a <= 0xF4U) expected = 4;
    else return 1;

    for (i = 1; i < expected && i < available; ++i) {
        b = bytes[i];
        if ((b & 0xC0U) != 0x80U) return i;
        if (i == 1 && ((a == 0xE0U && b < 0xA0U) ||
                       (a == 0xEDU && b >= 0xA0U) ||
                       (a == 0xF0U && b < 0x90U) ||
                       (a == 0xF4U && b > 0x8FU))) return 1;
    }
    /* The decoder returns invalid only when a bad byte is present. */
    return available < expected ? available : expected - 1;
}

unsigned int conversion_incomplete_consume(const char *encoding,
                                            unsigned int available)
{
    (void)encoding;
    if (available == 0) return 0;
    /* At EOF the decoder has already established that this tail is pending.
       Consume the complete UTF-16 tail too: it may contain a high surrogate
       followed by only half of its low-surrogate code unit. */
    return available;
}

