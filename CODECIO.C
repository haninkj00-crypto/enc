#include <string.h>
#include "CODECIO.H"

int codec_open_decoder(DecoderSession *session, const char *name)
{
    const Decoder *d;
    if (session == NULL || name == NULL) return 0;
    memset(session, 0, sizeof(*session));
    d = codec_find_decoder(name);
    if (d != NULL) {
        session->algorithmic = d;
        session->kind = CODEC_SESSION_ALGORITHMIC;
        return 1;
    }
    if (tbl_find_encoding(name) == NULL) return 0;
    if (!tbl_open_encoding(&session->table, name, TBL_OPEN_DECODE)) return -1;
    session->kind = CODEC_SESSION_TABLE;
    return 1;
}

int codec_open_encoder(EncoderSession *session, const char *name)
{
    const Encoder *e;
    if (session == NULL || name == NULL) return 0;
    memset(session, 0, sizeof(*session));
    e = codec_find_encoder(name);
    if (e != NULL) {
        session->algorithmic = e;
        session->kind = CODEC_SESSION_ALGORITHMIC;
        return 1;
    }
    if (tbl_find_encoding(name) == NULL) return 0;
    if (!tbl_open_encoding(&session->table, name, TBL_OPEN_ENCODE)) return -1;
    session->kind = CODEC_SESSION_TABLE;
    return 1;
}

void codec_close_decoder(DecoderSession *session)
{
    if (session == NULL) return;
    if (session->kind == CODEC_SESSION_TABLE) tbl_close(&session->table);
    session->kind = 0;
    session->algorithmic = NULL;
}

void codec_close_encoder(EncoderSession *session)
{
    if (session == NULL) return;
    if (session->kind == CODEC_SESSION_TABLE) tbl_close(&session->table);
    session->kind = 0;
    session->algorithmic = NULL;
}

int codec_decode_next(DecoderSession *session, const unsigned char *src,
                      unsigned int src_len, unsigned int *src_used,
                      U32 *dst, unsigned int dst_capacity,
                      unsigned int *dst_count, int final)
{
    U32 scalar;
    int rc;
    if (src_used != NULL) *src_used = 0;
    if (dst_count != NULL) *dst_count = 0;
    if (session == NULL || session->kind == 0 || src_used == NULL ||
        dst == NULL || dst_capacity == 0 || dst_count == NULL) return -1;
    if (session->kind == CODEC_SESSION_TABLE)
        return tbl_decode_next(&session->table, src, src_len, src_used,
                               dst, dst_capacity, dst_count, final);
    rc = session->algorithmic->decode(src, src_len, src_used, &scalar);
    if (rc == 1) {
        dst[0] = scalar;
        *dst_count = 1;
    }
    return rc;
}

int codec_encode_next(EncoderSession *session, const U32 *src,
                      unsigned int src_count, unsigned int *src_used,
                      unsigned char *dst, unsigned int dst_capacity,
                      unsigned int *dst_len, int final)
{
    int rc;
    if (src_used != NULL) *src_used = 0;
    if (dst_len != NULL) *dst_len = 0;
    if (session == NULL || session->kind == 0 || src_used == NULL ||
        dst == NULL || dst_capacity == 0 || dst_len == NULL) return -1;
    if (session->kind == CODEC_SESSION_TABLE)
        return tbl_encode_next(&session->table, src, src_count, src_used,
                               dst, dst_capacity, dst_len, final);
    if (src_count == 0) return final ? -1 : 0;
    rc = session->algorithmic->encode(src[0], dst, dst_len);
    if (!rc) return -1;
    *src_used = 1;
    return 1;
}

