#include "../CODEC.H"
int codec_encode_ascii(U32 scalar, unsigned char *out, unsigned int *written)
{
    if (scalar > 0x7FUL) return 0;
    out[0] = (unsigned char)scalar;
    *written = 1;
    return 1;
}
