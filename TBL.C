#include <stdio.h>
#include <string.h>
#include "TBL.H"

#define TBL_PATH_MAX 128

#ifdef ET_DOS16
/* MS C 5.1/6.0 CRT initializes this to the full executable path. */
extern char far *_pgmptr;
#endif

static char tbl_program_dir[TBL_PATH_MAX];
static int tbl_program_path_invalid;

#define TBL_HEADER_SIZE 104
#define TBL_MAGIC "ENCTBL1\0"
#define TBL_VERSION_MAJOR 1
#define TBL_VERSION_MINOR 0
#define TBL_FWD_INDEX_OFF 104UL
#define TBL_REV_INDEX_OFF (TBL_FWD_INDEX_OFF + 257UL * 4UL)
#define TBL_FWD_LEN_OFF (TBL_REV_INDEX_OFF + 273UL * 4UL)
#define TBL_FWD_DATA_OFF (TBL_FWD_LEN_OFF + 256UL)

/*
 * Remember the directory containing ENC.EXE.  Under Microsoft C for DOS,
 * _pgmptr is used instead of argv[0]: COMMAND.COM can invoke an executable
 * through PATH while argv[0] is not guaranteed to retain the resolved path.
 * Host builds use argv[0], which is sufficient for the test harness and for
 * invocations that supply a path. An overlong path is rejected rather
 * than silently reverting to the caller's current working directory.
 */
void tbl_set_program_path(const char *program_path)
{
#ifdef ET_DOS16
    const char far *source;
#else
    const char *source;
#endif
    unsigned int i, last_sep;
    int have_sep;

#ifdef ET_DOS16
    source = _pgmptr;
    if (source == NULL || *source == '\0') source = program_path;
#else
    source = program_path;
#endif

    tbl_program_dir[0] = '\0';
    tbl_program_path_invalid = 0;
    if (source == NULL || *source == '\0') return;

    last_sep = 0;
    have_sep = 0;
    for (i = 0; source[i] != '\0'; ++i) {
        if (source[i] == '\\' || source[i] == '/') {
            last_sep = (unsigned int)(i + 1);
            have_sep = 1;
        }
        if (i >= TBL_PATH_MAX - 1) {
            /* Never silently fall back to CWD on a truncated path. */
            tbl_program_path_invalid = 1;
            return;
        }
    }
    if (!have_sep || last_sep >= TBL_PATH_MAX) return;
    for (i = 0; i < last_sep; ++i) tbl_program_dir[i] = source[i];
    tbl_program_dir[last_sep] = '\0';
}

static int append_path(char *dst, unsigned int capacity,
                       unsigned int *used, const char *part)
{
    unsigned int i;
    for (i = 0; part[i] != '\0'; ++i) {
        if (*used + 1 >= capacity) return 0;
        dst[(*used)++] = part[i];
    }
    dst[*used] = '\0';
    return 1;
}

static int make_table_path(char *path, unsigned int capacity,
                           const char *file_name)
{
    unsigned int used;
#ifdef ET_DOS16
    const char *separator = "\\";
#else
    const char *separator = "/";
#endif
    if (tbl_program_path_invalid) return 0;
    path[0] = '\0';
    used = 0;
    if (!append_path(path, capacity, &used, tbl_program_dir)) return 0;
    if (used != 0 && path[used - 1] != '\\' && path[used - 1] != '/')
        if (!append_path(path, capacity, &used, separator)) return 0;
    if (!append_path(path, capacity, &used, "TBL") ||
        !append_path(path, capacity, &used, separator) ||
        !append_path(path, capacity, &used, file_name)) return 0;
    return 1;
}

static unsigned int get_u16(const unsigned char *p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8);
}

static unsigned long get_u32(const unsigned char *p)
{
    return (unsigned long)p[0] |
           ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) |
           ((unsigned long)p[3] << 24);
}

static int read_at(TblFile *tbl, unsigned long off, unsigned char *p,
                   unsigned int n)
{
    if (tbl == NULL || tbl->fp == NULL || off > 0x7FFFFFFFUL ||
        off > tbl->file_size || (unsigned long)n > tbl->file_size - off)
        return 0;
    if (fseek(tbl->fp, (long)off, SEEK_SET) != 0) return 0;
    return fread(p, 1, n, tbl->fp) == n;
}

static int valid_scalar(U32 c)
{
    return c <= 0x10FFFFUL && !(c >= 0xD800UL && c <= 0xDFFFUL);
}

static int valid_record(const unsigned char *rec, unsigned int mode,
                        unsigned int max_code_len, unsigned int max_scalars)
{
    unsigned int i, count;
    U32 c;
    if (mode == TBL_OPEN_DECODE) {
        if (rec[4] < 1 || rec[4] > max_code_len ||
            rec[5] < 1 || rec[5] > max_scalars || rec[6] || rec[7])
            return 0;
        count = rec[5];
        for (i = 0; i < count; ++i) {
            c = get_u32(rec + 8 + i * 4);
            if (!valid_scalar(c)) return 0;
        }
        for (; i < TBL_MAX_SCALARS; ++i)
            if (get_u32(rec + 8 + i * 4) != 0) return 0;
        for (i = rec[4]; i < TBL_MAX_CODE_BYTES; ++i)
            if (rec[i] != 0) return 0;
        return 1;
    }
    if (rec[16] < 1 || rec[16] > max_scalars ||
        rec[17] < 1 || rec[17] > max_code_len || rec[22] || rec[23])
        return 0;
    count = rec[16];
    for (i = 0; i < count; ++i) {
        c = get_u32(rec + i * 4);
        if (!valid_scalar(c)) return 0;
    }
    for (; i < TBL_MAX_SCALARS; ++i)
        if (get_u32(rec + i * 4) != 0) return 0;
    for (i = rec[17]; i < TBL_MAX_CODE_BYTES; ++i)
        if (rec[18 + i] != 0) return 0;
    return 1;
}

static int read_record(TblFile *tbl, unsigned long index, unsigned char *rec)
{
    unsigned long base, offset, remaining, total_count;
    unsigned int count, record_size;
    if (tbl->mode == TBL_OPEN_DECODE) {
        if (index >= tbl->fwd_count) return 0;
        record_size = TBL_FWD_RECORD_SIZE;
        offset = tbl->data_off;
    } else {
        if (index >= tbl->rev_count) return 0;
        record_size = TBL_REV_RECORD_SIZE;
        offset = tbl->data_off;
    }
    if (tbl->cache_count == 0 || index < tbl->cache_base ||
        index >= tbl->cache_base + tbl->cache_count) {
        base = (index / TBL_CACHE_RECORDS) * TBL_CACHE_RECORDS;
        total_count = tbl->mode == TBL_OPEN_DECODE ?
                      tbl->fwd_count : tbl->rev_count;
        remaining = total_count - base;
        count = remaining > TBL_CACHE_RECORDS ?
                TBL_CACHE_RECORDS : (unsigned int)remaining;
        if (base > 0x7FFFFFFFUL / record_size ||
        offset > 0x7FFFFFFFUL - base * record_size ||
        !read_at(tbl, offset + base * record_size, tbl->cache,
                 count * record_size)) return 0;
        tbl->cache_base = base;
        tbl->cache_count = count;
    }
    memcpy(rec, tbl->cache +
           (unsigned int)(index - tbl->cache_base) * record_size,
           record_size);
    return 1;
}

static int cmp_code(const unsigned char *a, unsigned int an,
                    const unsigned char *b, unsigned int bn)
{
    unsigned int i, n;
    n = an < bn ? an : bn;
    for (i = 0; i < n; ++i) {
        if (a[i] < b[i]) return -1;
        if (a[i] > b[i]) return 1;
    }
    if (an < bn) return -1;
    if (an > bn) return 1;
    return 0;
}

static int cmp_scalars(const U32 *a, unsigned int an,
                       const unsigned char *rec)
{
    unsigned int i, rn;
    U32 b;
    rn = rec[16];
    for (i = 0; i < an && i < rn; ++i) {
        b = get_u32(rec + i * 4);
        if (a[i] < b) return -1;
        if (a[i] > b) return 1;
    }
    if (an < rn) return -1;
    if (an > rn) return 1;
    return 0;
}

static unsigned char name_char(unsigned char c)
{
    if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
    return c;
}

static int normalized_equal(const char *a, const char *b)
{
    unsigned char ca, cb;
    for (;;) {
        while (*a == '-' || *a == '_' || *a == ' ' || *a == '.') ++a;
        while (*b == '-' || *b == '_' || *b == ' ' || *b == '.') ++b;
        ca = name_char((unsigned char)*a);
        cb = name_char((unsigned char)*b);
        if (ca != cb) return 0;
        if (ca == 0) return 1;
        ++a;
        ++b;
    }
}

static int normalized_equal_token(const char *name, const char *start,
                                  const char *end)
{
    unsigned char a, b;
    while (1) {
        while (*name == '-' || *name == '_' || *name == ' ' || *name == '.')
            ++name;
        while (start < end && (*start == '-' || *start == '_' ||
                               *start == ' ' || *start == '.')) ++start;
        if (start == end) return *name == '\0';
        if (*name == '\0') return 0;
        a = name_char((unsigned char)*name++);
        b = name_char((unsigned char)*start++);
        if (a != b) return 0;
    }
}

const TblEncoding *tbl_find_encoding(const char *name)
{
    const TblEncoding *entry;
    const char *p, *start;
    unsigned int i;
    if (name == NULL || *name == '\0') return NULL;
    for (i = 0; i < tbl_encoding_count; ++i) {
        entry = &tbl_encodings[i];
        if (normalized_equal(name, entry->name)) return entry;
        p = entry->aliases;
        while (p != NULL && *p) {
            start = p;
            while (*p && *p != '|') ++p;
            if (normalized_equal_token(name, start, p)) return entry;
            if (*p == '|') ++p;
        }
    }
    return NULL;
}

int tbl_open_encoding(TblFile *tbl, const char *name, unsigned int mode)
{
    const TblEncoding *entry;
    char path[TBL_PATH_MAX];
    entry = tbl_find_encoding(name);
    if (entry == NULL) return 0;
    if (!make_table_path(path, sizeof(path), entry->file_name)) return 0;
    if (!tbl_open(tbl, path, mode)) return 0;
    if (!normalized_equal(tbl_name(tbl), entry->name)) {
        tbl_close(tbl);
        return 0;
    }
    return 1;
}

int tbl_open(TblFile *tbl, const char *path, unsigned int mode)
{
    unsigned char h[TBL_HEADER_SIZE];
    unsigned char word[4];
    unsigned long i, actual_size;
    unsigned int major, minor, hsize, fwdsize, revsize;
    unsigned long fwd_index_off, rev_index_off, fwd_len_off;
    unsigned long fwd_data_off, rev_data_off, stated_size;
    if (tbl == NULL || path == NULL ||
        (mode != TBL_OPEN_DECODE && mode != TBL_OPEN_ENCODE)) return 0;
    memset(tbl, 0, sizeof(*tbl));
    tbl->mode = mode;
    tbl->fp = fopen(path, "rb");
    if (tbl->fp == NULL) return 0;
    if (fread(h, 1, TBL_HEADER_SIZE, tbl->fp) != TBL_HEADER_SIZE) {
        tbl_close(tbl); return 0;
    }
    if (memcmp(h, TBL_MAGIC, 8) != 0) { tbl_close(tbl); return 0; }
    major = get_u16(h + 8);
    minor = get_u16(h + 10);
    hsize = get_u16(h + 12);
    if (major != TBL_VERSION_MAJOR || minor > TBL_VERSION_MINOR ||
        hsize != TBL_HEADER_SIZE) { tbl_close(tbl); return 0; }
    tbl->flags = get_u16(h + 14);
    if ((tbl->flags & ~7U) != 0 || get_u16(h + 22) != 0 ||
        get_u32(h + 100) != 0) { tbl_close(tbl); return 0; }
    tbl->max_code_len = h[16];
    tbl->max_scalars = h[17];
    fwdsize = get_u16(h + 18);
    revsize = get_u16(h + 20);
    if (tbl->max_code_len < 1 || tbl->max_code_len > TBL_MAX_CODE_BYTES ||
        tbl->max_scalars < 1 || tbl->max_scalars > TBL_MAX_SCALARS ||
        fwdsize != TBL_FWD_RECORD_SIZE || revsize != TBL_REV_RECORD_SIZE) {
        tbl_close(tbl); return 0;
    }
    memcpy(tbl->name, h + 24, 16);
    tbl->name[15] = '\0';
    tbl->fwd_count = get_u32(h + 56);
    tbl->rev_count = get_u32(h + 60);
    if (tbl->fwd_count == 0 || tbl->rev_count == 0 ||
        ((tbl->flags & 1U) != (tbl->max_code_len > 1 ? 1U : 0U)) ||
        ((tbl->flags & 2U) != (tbl->max_scalars > 1 ? 2U : 0U)) ||
        ((tbl->flags & 4U) != (tbl->max_code_len > 2 ? 4U : 0U))) {
        tbl_close(tbl); return 0;
    }
    if (get_u32(h + 64) != TBL_FWD_INDEX_COUNT ||
        get_u32(h + 68) != TBL_REV_INDEX_COUNT) { tbl_close(tbl); return 0; }
    fwd_index_off = get_u32(h + 72);
    rev_index_off = get_u32(h + 76);
    fwd_len_off = get_u32(h + 80);
    fwd_data_off = get_u32(h + 84);
    rev_data_off = get_u32(h + 88);
    stated_size = get_u32(h + 92);
    if (fwd_index_off != TBL_FWD_INDEX_OFF ||
        rev_index_off != TBL_REV_INDEX_OFF ||
        fwd_len_off != TBL_FWD_LEN_OFF ||
        fwd_data_off != TBL_FWD_DATA_OFF ||
        tbl->fwd_count > (0x7FFFFFFFUL - fwd_data_off) / TBL_FWD_RECORD_SIZE) {
        tbl_close(tbl); return 0;
    }
    if (rev_data_off != fwd_data_off + tbl->fwd_count * TBL_FWD_RECORD_SIZE ||
        rev_data_off > 0x7FFFFFFFUL ||
        tbl->rev_count > (0x7FFFFFFFUL - rev_data_off) / TBL_REV_RECORD_SIZE ||
        stated_size != rev_data_off + tbl->rev_count * TBL_REV_RECORD_SIZE ||
        stated_size < TBL_HEADER_SIZE || stated_size > 0x7FFFFFFFUL) {
        tbl_close(tbl); return 0;
    }
    tbl->file_size = stated_size;
    tbl->payload_crc32 = get_u32(h + 96);

    if (fseek(tbl->fp, 0L, SEEK_END) != 0) { tbl_close(tbl); return 0; }
    {
        long end_pos;
        end_pos = ftell(tbl->fp);
        if (end_pos < 0) { tbl_close(tbl); return 0; }
        actual_size = (unsigned long)end_pos;
    }
    if (actual_size != stated_size) { tbl_close(tbl); return 0; }

    if (mode == TBL_OPEN_DECODE) {
        for (i = 0; i < TBL_FWD_INDEX_COUNT; ++i) {
            if (!read_at(tbl, fwd_index_off + i * 4UL, word, 4)) { tbl_close(tbl); return 0; }
            tbl->index[i] = get_u32(word);
            if (tbl->index[i] > tbl->fwd_count ||
                (i && tbl->index[i] < tbl->index[i - 1])) {
                tbl_close(tbl); return 0;
            }
        }
        if (tbl->index[0] != 0 || tbl->index[TBL_FWD_INDEX_COUNT - 1] != tbl->fwd_count) {
            tbl_close(tbl); return 0;
        }
        tbl->data_off = fwd_data_off;
        if (!read_at(tbl, fwd_len_off, tbl->first_max, 256)) {
            tbl_close(tbl); return 0;
        }
        for (i = 0; i < 256; ++i) {
            if (tbl->first_max[i] > tbl->max_code_len ||
                (tbl->index[i] == tbl->index[i + 1] && tbl->first_max[i] != 0) ||
                (tbl->index[i] != tbl->index[i + 1] && tbl->first_max[i] == 0)) {
                tbl_close(tbl); return 0;
            }
        }
    } else {
        for (i = 0; i < TBL_REV_INDEX_COUNT; ++i) {
            if (!read_at(tbl, rev_index_off + i * 4UL, word, 4)) { tbl_close(tbl); return 0; }
            tbl->index[i] = get_u32(word);
            if (tbl->index[i] > tbl->rev_count ||
                (i && tbl->index[i] < tbl->index[i - 1])) {
                tbl_close(tbl); return 0;
            }
        }
        if (tbl->index[0] != 0 || tbl->index[TBL_REV_INDEX_COUNT - 1] != tbl->rev_count) {
            tbl_close(tbl); return 0;
        }
        tbl->data_off = rev_data_off;
    }
    tbl->cache_count = 0;
    return 1;
}

void tbl_close(TblFile *tbl)
{
    if (tbl != NULL && tbl->fp != NULL) {
        fclose(tbl->fp);
        tbl->fp = NULL;
    }
}

const char *tbl_name(const TblFile *tbl)
{
    return tbl == NULL ? "" : tbl->name;
}

int tbl_lookup_forward(TblFile *tbl, const unsigned char *code,
                       unsigned int code_len, U32 *scalars,
                       unsigned int scalar_capacity, unsigned int *scalar_count)
{
    unsigned long lo, hi, mid;
    unsigned char rec[TBL_FWD_RECORD_SIZE];
    unsigned int i, n, rn;
    int cmp;
    if (scalar_count != NULL) *scalar_count = 0;
    if (tbl == NULL || tbl->fp == NULL || tbl->mode != TBL_OPEN_DECODE ||
        code == NULL || scalars == NULL || scalar_count == NULL ||
        code_len < 1 || code_len > tbl->max_code_len) return -1;
    lo = tbl->index[code[0]];
    hi = tbl->index[(unsigned int)code[0] + 1];
    while (lo < hi) {
        mid = lo + (hi - lo) / 2;
        if (!read_record(tbl, mid, rec) ||
            !valid_record(rec, TBL_OPEN_DECODE, tbl->max_code_len,
                          tbl->max_scalars)) return -1;
        n = rec[4];
        cmp = cmp_code(rec, n, code, code_len);
        if (cmp < 0) lo = mid + 1;
        else if (cmp > 0) hi = mid;
        else {
            rn = rec[5];
            if (rn > scalar_capacity) return -1;
            for (i = 0; i < rn; ++i) scalars[i] = get_u32(rec + 8 + i * 4);
            *scalar_count = rn;
            return 1;
        }
    }
    return 0;
}

int tbl_lookup_reverse(TblFile *tbl, const U32 *scalars,
                       unsigned int scalar_count, unsigned char *code,
                       unsigned int code_capacity, unsigned int *code_len)
{
    unsigned long lo, hi, mid;
    unsigned char rec[TBL_REV_RECORD_SIZE];
    unsigned int i, bytes;
    int cmp;
    if (code_len != NULL) *code_len = 0;
    if (tbl == NULL || tbl->fp == NULL || tbl->mode != TBL_OPEN_ENCODE ||
        scalars == NULL || code == NULL || code_len == NULL ||
        scalar_count < 1 || scalar_count > tbl->max_scalars) return -1;
    for (i = 0; i < scalar_count; ++i)
        if (!valid_scalar(scalars[i])) return -1;
    lo = tbl->index[(unsigned int)(scalars[0] >> 12)];
    hi = tbl->index[(unsigned int)(scalars[0] >> 12) + 1];
    while (lo < hi) {
        mid = lo + (hi - lo) / 2;
        if (!read_record(tbl, mid, rec) ||
            !valid_record(rec, TBL_OPEN_ENCODE, tbl->max_code_len,
                          tbl->max_scalars)) return -1;
        cmp = cmp_scalars(scalars, scalar_count, rec);
        if (cmp > 0) lo = mid + 1;
        else if (cmp < 0) hi = mid;
        else {
            bytes = rec[17];
            if (bytes > code_capacity) return -1;
            for (i = 0; i < bytes; ++i) code[i] = rec[18 + i];
            *code_len = bytes;
            return 1;
        }
    }
    return 0;
}

static int has_longer_code_prefix(TblFile *tbl, const unsigned char *src,
                                  unsigned int src_len)
{
    unsigned long lo, hi, mid;
    unsigned char rec[TBL_FWD_RECORD_SIZE];
    unsigned int code_len, common;
    int cmp;

    if (src_len == 0) return 0;
    lo = tbl->index[src[0]];
    hi = tbl->index[(unsigned int)src[0] + 1];
    while (lo < hi) {
        mid = lo + (hi - lo) / 2;
        if (!read_record(tbl, mid, rec) ||
            !valid_record(rec, TBL_OPEN_DECODE, tbl->max_code_len,
                          tbl->max_scalars)) return -1;
        code_len = rec[4];
        common = code_len < src_len ? code_len : src_len;
        cmp = memcmp(rec, src, common);
        if (cmp == 0) {
            if (code_len < src_len) cmp = -1;
            else cmp = 0;
        }
        if (cmp < 0) lo = mid + 1;
        else hi = mid;
    }
    if (lo >= tbl->index[(unsigned int)src[0] + 1]) return 0;
    if (!read_record(tbl, lo, rec) ||
        !valid_record(rec, TBL_OPEN_DECODE, tbl->max_code_len,
                      tbl->max_scalars)) return -1;
    return rec[4] > src_len &&
           memcmp(rec, src, src_len) == 0 ? 1 : 0;
}

int tbl_decode_next(TblFile *tbl, const unsigned char *src, unsigned int src_len,
                    unsigned int *src_used, U32 *dst, unsigned int dst_capacity,
                    unsigned int *dst_count, int final)
{
    unsigned int n, count;
    unsigned int limit;
    int rc;
    if (tbl == NULL || tbl->fp == NULL || tbl->mode != TBL_OPEN_DECODE ||
        src == NULL || src_used == NULL || dst == NULL || dst_count == NULL ||
        dst_capacity == 0) return -1;
    *src_used = 0;
    *dst_count = 0;
    if (src_len == 0) return final ? -1 : 0;
    limit = tbl->first_max[src[0]];
    if (limit == 0) return -1;
    n = src_len < limit ? src_len : limit;
    while (n > 0) {
        rc = tbl_lookup_forward(tbl, src, n, dst, dst_capacity, &count);
        if (rc < 0) return -1;
        if (rc == 1) {
            *src_used = n;
            *dst_count = count;
            return 1;
        }
        --n;
    }
    if (src_len < limit) {
        rc = has_longer_code_prefix(tbl, src, src_len);
        if (rc < 0) return -1;
        if (rc > 0) return final ? -1 : 0;
    }
    return -1;
}

static int has_longer_reverse_prefix(TblFile *tbl, const U32 *src,
                                      unsigned int src_count)
{
    unsigned long lo, hi, mid;
    unsigned char rec[TBL_REV_RECORD_SIZE];
    unsigned int i, record_count;
    U32 c;
    int cmp;

    if (src_count == 0) return 0;
    lo = tbl->index[(unsigned int)(src[0] >> 12)];
    hi = tbl->index[(unsigned int)(src[0] >> 12) + 1];

    /* Find the first reverse key not less than this scalar prefix. */
    while (lo < hi) {
        mid = lo + (hi - lo) / 2;
        if (!read_record(tbl, mid, rec) ||
            !valid_record(rec, TBL_OPEN_ENCODE, tbl->max_code_len,
                          tbl->max_scalars)) return -1;
        cmp = cmp_scalars(src, src_count, rec);
        if (cmp > 0) lo = mid + 1;
        else hi = mid;
    }

    /* Exact one-scalar mappings sort before longer keys sharing that prefix. */
    hi = tbl->index[(unsigned int)(src[0] >> 12) + 1];
    while (lo < hi) {
        if (!read_record(tbl, lo, rec) ||
            !valid_record(rec, TBL_OPEN_ENCODE, tbl->max_code_len,
                          tbl->max_scalars)) return -1;
        record_count = rec[16];
        for (i = 0; i < src_count && i < record_count; ++i) {
            c = get_u32(rec + i * 4);
            if (src[i] != c) break;
        }
        if (i < src_count) return 0;
        if (record_count > src_count) return 1;
        ++lo;
    }
    return 0;
}

int tbl_encode_next(TblFile *tbl, const U32 *src, unsigned int src_count,
                    unsigned int *src_used, unsigned char *dst,
                    unsigned int dst_capacity, unsigned int *dst_len,
                    int final)
{
    unsigned int n, used, i;
    unsigned int limit;
    int rc;
    if (tbl == NULL || tbl->fp == NULL || tbl->mode != TBL_OPEN_ENCODE ||
        src_used == NULL || dst == NULL || dst_len == NULL ||
        dst_capacity == 0 || (src_count != 0 && src == NULL)) return -1;
    *src_used = 0;
    *dst_len = 0;
    if (src_count == 0) return final ? -1 : 0;
    for (i = 0; i < src_count; ++i)
        if (!valid_scalar(src[i])) return -1;
    limit = src_count < tbl->max_scalars ? src_count : tbl->max_scalars;
    if (!final && src_count < tbl->max_scalars) {
        rc = has_longer_reverse_prefix(tbl, src, src_count);
        if (rc < 0) return -1;
        if (rc > 0) return 0;
    }
    n = limit;
    while (n > 0) {
        rc = tbl_lookup_reverse(tbl, src, n, dst, dst_capacity, &used);
        if (rc < 0) return -1;
        if (rc == 1) {
            *src_used = n;
            *dst_len = used;
            return 1;
        }
        --n;
    }
    return -1;
}

int tbl_verify_crc(TblFile *tbl)
{
    unsigned char buf[512];
    unsigned long crc, off, remain;
    unsigned int n, i, bit;
    if (tbl == NULL || tbl->fp == NULL) return 0;
    crc = 0xFFFFFFFFUL;
    off = TBL_HEADER_SIZE;
    remain = tbl->file_size - TBL_HEADER_SIZE;
    while (remain) {
        n = remain > sizeof(buf) ? sizeof(buf) : (unsigned int)remain;
        if (!read_at(tbl, off, buf, n)) return 0;
        for (i = 0; i < n; ++i) {
            crc ^= (unsigned long)buf[i];
            for (bit = 0; bit < 8; ++bit) {
                if (crc & 1UL) crc = (crc >> 1) ^ 0xEDB88320UL;
                else crc >>= 1;
            }
        }
        off += n;
        remain -= n;
    }
    crc ^= 0xFFFFFFFFUL;
    return crc == tbl->payload_crc32;
}
