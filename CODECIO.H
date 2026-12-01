#ifndef CODECIO_H
#define CODECIO_H
#include "CODEC.H"
#include "TBL.H"

#define CODEC_SESSION_ALGORITHMIC 1
#define CODEC_SESSION_TABLE 2

typedef struct {
    unsigned int kind;
    const Decoder *algorithmic;
    TblFile table;
} DecoderSession;

typedef struct {
    unsigned int kind;
    const Encoder *algorithmic;
    TblFile table;
} EncoderSession;

/* 1=opened, 0=unknown name, -1=known table but missing/invalid file. */
int codec_open_decoder(DecoderSession *session, const char *name);
int codec_open_encoder(EncoderSession *session, const char *name);
void codec_close_decoder(DecoderSession *session);
void codec_close_encoder(EncoderSession *session);
int codec_decode_next(DecoderSession *session, const unsigned char *src,
                      unsigned int src_len, unsigned int *src_used,
                      U32 *dst, unsigned int dst_capacity,
                      unsigned int *dst_count, int final);
int codec_encode_next(EncoderSession *session, const U32 *src,
                      unsigned int src_count, unsigned int *src_used,
                      unsigned char *dst, unsigned int dst_capacity,
                      unsigned int *dst_len, int final);
#endif
