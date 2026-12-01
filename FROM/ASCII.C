#include "../CODEC.H"
int codec_decode_ascii(const unsigned char *p, unsigned int n,
                       unsigned int *used, U32 *scalar)
{
    if (n == 0) return 0;
    if (p[0] > 0x7F) return -1;
    *scalar = p[0];
    *used = 1;
    return 1;
}
