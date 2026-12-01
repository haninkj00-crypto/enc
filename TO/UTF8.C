#include "../CODEC.H"

int codec_encode_utf8(U32 scalar, unsigned char *out, unsigned int *written)
{
    if (scalar > 0x10FFFFUL ||
        (scalar >= 0xD800UL && scalar <= 0xDFFFUL)) return 0;

    if (scalar <= 0x7FUL) {
        out[0] = (unsigned char)scalar;
        *written = 1;
    } else if (scalar <= 0x7FFUL) {
        out[0] = (unsigned char)(0xC0 | (scalar >> 6));
        out[1] = (unsigned char)(0x80 | (scalar & 0x3FUL));
        *written = 2;
    } else if (scalar <= 0xFFFFUL) {
        out[0] = (unsigned char)(0xE0 | (scalar >> 12));
        out[1] = (unsigned char)(0x80 | ((scalar >> 6) & 0x3FUL));
        out[2] = (unsigned char)(0x80 | (scalar & 0x3FUL));
        *written = 3;
    } else {
        out[0] = (unsigned char)(0xF0 | (scalar >> 18));
        out[1] = (unsigned char)(0x80 | ((scalar >> 12) & 0x3FUL));
        out[2] = (unsigned char)(0x80 | ((scalar >> 6) & 0x3FUL));
        out[3] = (unsigned char)(0x80 | (scalar & 0x3FUL));
        *written = 4;
    }
    return 1;
}
