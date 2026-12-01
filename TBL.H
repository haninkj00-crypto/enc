#ifndef ENC_TBL_H
#define ENC_TBL_H

#include <stdio.h>
#include "CODEC.H"

#define TBL_MAX_CODE_BYTES 4
#define TBL_MAX_SCALARS 4
#define TBL_FWD_RECORD_SIZE 24
#define TBL_REV_RECORD_SIZE 24
#define TBL_FWD_INDEX_COUNT 257
#define TBL_REV_INDEX_COUNT 273
#define TBL_CACHE_RECORDS 8

#define TBL_OPEN_DECODE 1
#define TBL_OPEN_ENCODE 2

typedef struct {
    const char *name;
    const char *aliases;       /* aliases separated by '|' */
    const char *file_name;     /* DOS 8.3 filename inside TBL directory */
} TblEncoding;

/* One direction per session keeps the DOS resident footprint small. */
typedef struct {
    FILE *fp;
    char name[16];
    unsigned int mode;
    unsigned int flags;
    unsigned int max_code_len;
    unsigned int max_scalars;
    unsigned long fwd_count;
    unsigned long rev_count;
    unsigned long data_off;
    unsigned long file_size;
    unsigned long payload_crc32;
    unsigned long index[TBL_REV_INDEX_COUNT];
    unsigned char first_max[256];
    unsigned long cache_base;
    unsigned int cache_count;
    unsigned char cache[TBL_CACHE_RECORDS * TBL_FWD_RECORD_SIZE];
} TblFile;

extern const TblEncoding tbl_encodings[];
extern const unsigned int tbl_encoding_count;

const TblEncoding *tbl_find_encoding(const char *name);
void tbl_set_program_path(const char *program_path);
int tbl_open(TblFile *tbl, const char *path, unsigned int mode);
int tbl_open_encoding(TblFile *tbl, const char *name, unsigned int mode);
void tbl_close(TblFile *tbl);
const char *tbl_name(const TblFile *tbl);

/* Exact mapping lookups. 1=found, 0=not found, -1=I/O or argument error. */
int tbl_lookup_forward(TblFile *tbl, const unsigned char *code,
                       unsigned int code_len, U32 *scalars,
                       unsigned int scalar_capacity, unsigned int *scalar_count);
int tbl_lookup_reverse(TblFile *tbl, const U32 *scalars,
                       unsigned int scalar_count, unsigned char *code,
                       unsigned int code_capacity, unsigned int *code_len);

/* Streaming wrappers: 1=progress, 0=need more input, -1=invalid/unmapped. */
int tbl_decode_next(TblFile *tbl, const unsigned char *src, unsigned int src_len,
                    unsigned int *src_used, U32 *dst, unsigned int dst_capacity,
                    unsigned int *dst_count, int final);
int tbl_encode_next(TblFile *tbl, const U32 *src, unsigned int src_count,
                    unsigned int *src_used, unsigned char *dst,
                    unsigned int dst_capacity, unsigned int *dst_len,
                    int final);

/* Full payload checksum is optional at open; useful for explicit validation. */
int tbl_verify_crc(TblFile *tbl);

#endif
