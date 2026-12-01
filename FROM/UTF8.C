#include "../CODEC.H"

static int continuation(unsigned int b)
{
    return (b & 0xC0U) == 0x80U;
}

int codec_decode_utf8(const unsigned char *s, unsigned int n,
                      unsigned int *used, U32 *c)
{
    unsigned int a, b, d, e;

    if (n == 0) return 0;
    a = s[0];
    if (a < 0x80U) {
        *used = 1;
        *c = (U32)a;
        return 1;
    }

    if (a >= 0xC2U && a <= 0xDFU) {
        if (n < 2) return 0;
        b = s[1];
        if (!continuation(b)) return -1;
        *c = ((U32)(a & 0x1FU) << 6) | (U32)(b & 0x3FU);
        *used = 2;
        return 1;
    }

    if (a >= 0xE0U && a <= 0xEFU) {
        if (n < 2) return 0;
        b = s[1];
        if (!continuation(b) || (a == 0xE0U && b < 0xA0U) ||
            (a == 0xEDU && b >= 0xA0U)) return -1;
        if (n < 3) return 0;
        d = s[2];
        if (!continuation(d)) return -1;
        *c = ((U32)(a & 0x0FU) << 12) |
             ((U32)(b & 0x3FU) << 6) | (U32)(d & 0x3FU);
        *used = 3;
        return 1;
    }

    if (a >= 0xF0U && a <= 0xF4U) {
        if (n < 2) return 0;
        b = s[1];
        if (!continuation(b) || (a == 0xF0U && b < 0x90U) ||
            (a == 0xF4U && b > 0x8FU)) return -1;
        if (n < 3) return 0;
        d = s[2];
        if (!continuation(d)) return -1;
        if (n < 4) return 0;
        e = s[3];
        if (!continuation(e)) return -1;
        *c = ((U32)(a & 0x07U) << 18) |
             ((U32)(b & 0x3FU) << 12) |
             ((U32)(d & 0x3FU) << 6) | (U32)(e & 0x3FU);
        *used = 4;
        return 1;
    }

    return -1;
}
