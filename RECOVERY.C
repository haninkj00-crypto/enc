#include <stdio.h>
#include <string.h>
#include "CODEC.H"
#include "CODECIO.H"
#include "CONVERT.H"
#include "FILEIO.H"
#include "ERROR.H"
#define IO_SIZE 4096
#define OUT_SIZE 4096
#define SCALAR_QUEUE_SIZE 16

static int recovery_flush(EncoderSession *encoder, U32 *queue,
                         unsigned int *queue_count, int final, FILE *out,
                         unsigned char *obuf, unsigned int *op,
                         int replace, ConversionError *error,
                         unsigned long *scalar_index, const char *to)
{
    unsigned char bytes[8];
    U32 replacement;
    unsigned int used, wrote, i;
    int rc, did_replace;
    while (*queue_count != 0) {
        used = 0;
        wrote = 0;
        rc = codec_encode_next(encoder, queue, *queue_count, &used,
                               bytes, sizeof(bytes), &wrote, final);
        did_replace = 0;
        if (rc == 0) return 0;
        if (rc < 0 || used == 0 || used > *queue_count ||
            wrote == 0 || wrote > sizeof(bytes)) {
            if (!replace) {
                conversion_error_scalar(error, "UNREPRESENTABLE", to,
                                        *scalar_index, queue[0]);
                return 10;
            }
            replacement = 0xFFFDUL;
            used = 0;
            wrote = 0;
            rc = codec_encode_next(encoder, &replacement, 1, &used,
                                   bytes, sizeof(bytes), &wrote, 1);
            if (rc != 1 || used != 1 || wrote == 0) {
                replacement = (U32)'?';
                used = 0;
                wrote = 0;
                rc = codec_encode_next(encoder, &replacement, 1, &used,
                                       bytes, sizeof(bytes), &wrote, 1);
            }
            if (rc != 1 || used != 1 || wrote == 0 || wrote > sizeof(bytes)) {
                conversion_error_scalar(error, "UNREPRESENTABLE", to,
                                        *scalar_index, queue[0]);
                return 10;
            }
            used = 1;
            did_replace = 1;
        }
        if (wrote > OUT_SIZE) return 11;
        if (*op + wrote > OUT_SIZE) {
            if (*op && !io_write_all(out, obuf, *op)) return 11;
            *op = 0;
        }
        memcpy(obuf + *op, bytes, wrote);
        *op += wrote;
        if (did_replace && error != NULL) ++error->replaced_output;
        *scalar_index += used;
        for (i = used; i < *queue_count; ++i)
            queue[i - used] = queue[i];
        *queue_count -= used;
    }
    return 0;
}

static int recovery_emit(EncoderSession *encoder, FILE *out,
                         unsigned char *obuf, unsigned int *op,
                         U32 *queue, unsigned int *queue_count,
                         const U32 *scalars, unsigned int scalar_count,
                         EOLState *eol, int replace, ConversionError *error,
                         unsigned long *output_index, const char *to,
                         int final)
{
    U32 normalized[3];
    unsigned int i, j, normalized_count;
    int rc;
    for (i = 0; i < scalar_count; ++i) {
        if (!eol_push(eol, scalars[i], normalized, &normalized_count) ||
            *queue_count + normalized_count > SCALAR_QUEUE_SIZE)
            return 12;
        for (j = 0; j < normalized_count; ++j)
            queue[(*queue_count)++] = normalized[j];
    }
    rc = recovery_flush(encoder, queue, queue_count, final, out,
                        obuf, op, replace, error, output_index, to);
    return rc;
}

/* A byte produced by the CP437 reinterpretation is fed into the CP949
   decoder. A pending lead byte is retained across calls and bad trails are
   reprocessed rather than discarded. */
static int recovery_feed_byte(DecoderSession *k, EncoderSession *e,
                              FILE *out, unsigned char *obuf, unsigned int *op,
                              U32 *queue, unsigned int *queue_count,
                              unsigned char one, int *mhave,
                              unsigned char *pending_byte,
                              unsigned long *pending_offset,
                              unsigned long *recovered_offset,
                              unsigned long *output_index, EOLState *eol,
                              int replace, ConversionError *error, const char *to)
{
    unsigned char pair[2];
    unsigned int used, count;
    U32 decoded[TBL_MAX_SCALARS], replacement;
    int dr, rc;

    for (;;) {
        if (*mhave) {
            pair[0] = *pending_byte;
            pair[1] = one;
            dr = codec_decode_next(k, pair, 2, &used, decoded,
                                   TBL_MAX_SCALARS, &count, 0);
            if (dr == 1) {
                if (used != 2 || count != 1) {
                    conversion_error_simple(error, "RECOVERY_CODEC_NO_PROGRESS",
                                            "CP949 must decode one scalar from two bytes");
                    return 12;
                }
                *mhave = 0;
                ++*recovered_offset;
                return recovery_emit(e, out, obuf, op, queue, queue_count,
                                     decoded, count, eol, replace, error,
                                     output_index, to, 0);
            }
            if (dr == 0) {
                /* CP949 is verified as at most two bytes at session open.
                   Returning here would discard the current reconstructed byte. */
                conversion_error_simple(error, "RECOVERY_CODEC_NO_PROGRESS",
                                        "unexpected incomplete two-byte CP949 sequence");
                return 12;
            }
            if (!replace) {
                conversion_error_bytes(error, "INVALID_CP949",
                                       "CP949 recovery bytes", *pending_offset,
                                       pair, 2);
                return 14;
            }
            *mhave = 0;
            if (error != NULL) ++error->replaced_recovery;
            replacement = 0xFFFDUL;
            rc = recovery_emit(e, out, obuf, op, queue, queue_count,
                               &replacement, 1, eol, replace, error,
                               output_index, to, 0);
            if (rc) return rc;
            /* Reprocess the current byte as a possible ASCII or lead byte. */
        } else {
            dr = codec_decode_next(k, &one, 1, &used, decoded,
                                   TBL_MAX_SCALARS, &count, 0);
            if (dr == 0) {
                if (used != 0 || count != 0) {
                    conversion_error_simple(error, "RECOVERY_CODEC_NO_PROGRESS",
                                            "CP949 lead-byte decoder contract violated");
                    return 12;
                }
                *pending_byte = one;
                *pending_offset = *recovered_offset;
                *mhave = 1;
                ++*recovered_offset;
                return 0;
            }
            if (dr < 0) {
                if (!replace) {
                    conversion_error_bytes(error, "INVALID_CP949",
                                           "CP949 recovery bytes",
                                           *recovered_offset, &one, 1);
                    return 14;
                }
                ++*recovered_offset;
                if (error != NULL) ++error->replaced_recovery;
                replacement = 0xFFFDUL;
                rc = recovery_emit(e, out, obuf, op, queue, queue_count,
                                   &replacement, 1, eol, replace, error,
                                   output_index, to, 0);
                return rc;
            }
            if (used != 1 || count != 1) {
                conversion_error_simple(error, "RECOVERY_CODEC_NO_PROGRESS",
                                        "CP949 single-byte decoder contract violated");
                return 12;
            }
            ++*recovered_offset;
            return recovery_emit(e, out, obuf, op, queue, queue_count,
                                 decoded, count, eol, replace, error,
                                 output_index, to, 0);
        }
    }
}

int convert_file_recovery(const char *from, const char *to,
                          const char *inpath, const char *outpath, int replace,
                          int eol_mode, ConversionError *error)
{
    static DecoderSession source;
    static EncoderSession cp437;
    static DecoderSession cp949;
    static EncoderSession dest;
    static unsigned char ibuf[IO_SIZE + TBL_MAX_CODE_BYTES];
    static unsigned char obuf[OUT_SIZE];
    static unsigned char midbuf[8];
    static U32 queue[SCALAR_QUEUE_SIZE];
    FILE *in, *out;
    unsigned char pending_byte;
    unsigned int have, got, pos, used, count, wrote, op, detail_n, i;
    unsigned int queue_count;
    unsigned long base, source_index, recovered_offset, pending_offset, output_index;
    U32 decoded[TBL_MAX_SCALARS], scalar, final_eol[2];
    unsigned int final_eol_count, j;
    EOLState eol;
    int rc, eof, opened_source, opened_cp437, opened_cp949, opened_dest;
#ifdef ET_DOS16
    char temp[128];
#else
    char temp[1024];
#endif

    conversion_error_clear(error);
    codec_close_decoder(&source);
    codec_close_encoder(&cp437);
    codec_close_decoder(&cp949);
    codec_close_encoder(&dest);
    rc = codec_open_decoder(&source, from);
    if (rc != 1) {
        conversion_error_simple(error,
            rc < 0 ? "TABLE_OPEN_FAILED" : "UNSUPPORTED_INPUT_ENCODING", from);
        return 2;
    }
    opened_source = 1;
    rc = codec_open_encoder(&cp437, "CP437");
    if (rc != 1) {
        conversion_error_simple(error, "RECOVERY_CODEC_OPEN_FAILED", "CP437");
        codec_close_decoder(&source);
        return 2;
    }
    opened_cp437 = 1;
    rc = codec_open_decoder(&cp949, "CP949");
    if (rc != 1) {
        conversion_error_simple(error, "RECOVERY_CODEC_OPEN_FAILED", "CP949");
        codec_close_encoder(&cp437);
        codec_close_decoder(&source);
        return 2;
    }
    opened_cp949 = 1;
    if (cp437.kind != CODEC_SESSION_TABLE ||
        cp437.table.max_code_len != 1 || cp437.table.max_scalars != 1 ||
        cp949.kind != CODEC_SESSION_TABLE ||
        cp949.table.max_code_len != 2 || cp949.table.max_scalars != 1) {
        conversion_error_simple(error, "RECOVERY_CODEC_INVALID",
                                "CP437 must be SBCS and CP949 must be 1/2-byte scalar mapping");
        codec_close_decoder(&cp949);
        codec_close_encoder(&cp437);
        codec_close_decoder(&source);
        return 2;
    }
    rc = codec_open_encoder(&dest, to);
    if (rc != 1) {
        conversion_error_simple(error,
            rc < 0 ? "TABLE_OPEN_FAILED" : "UNSUPPORTED_OUTPUT_ENCODING", to);
        codec_close_decoder(&cp949);
        codec_close_encoder(&cp437);
        codec_close_decoder(&source);
        return 2;
    }
    opened_dest = 1;

    rc = io_open_pair(inpath, outpath, &in, &out, temp);
    if (rc) {
        if (rc == 4) conversion_error_simple(error, "INPUT_OPEN_FAILED", inpath ? inpath : "stdin");
        else if (rc == 5 || rc == 3) conversion_error_simple(error, "OUTPUT_OPEN_FAILED", outpath ? outpath : "stdout");
        else if (rc == 7) conversion_error_simple(error, "STDIN_BINARY_MODE_FAILED", "stdin");
        else if (rc == 11) conversion_error_simple(error, "STDOUT_BINARY_MODE_FAILED", "stdout");
        else conversion_error_simple(error, "OUTPUT_WRITE_FAILED", outpath ? outpath : "stdout");
        goto done;
    }
    have = 0;
    base = 0;
    if (!io_input_bom(in, from, ibuf, &have, &base)) {
        conversion_error_bytes(error, "BOM_REQUIRED", from, 0, ibuf, have);
        rc = io_finish_pair(in, out, temp, outpath, 6);
        goto done;
    }
    if (!io_output_bom(out, to)) {
        conversion_error_simple(error, "OUTPUT_WRITE_FAILED", outpath ? outpath : "stdout");
        rc = io_finish_pair(in, out, temp, outpath, 11);
        goto done;
    }

    eof = 0;
    rc = 0;
    source_index = 0;
    recovered_offset = 0;
    pending_offset = 0;
    output_index = 0;
    queue_count = 0;
    op = 0;
    eol_init(&eol, eol_mode);
    {
        int mhave;
        mhave = 0;
        while (!eof || have) {
            got = (unsigned int)fread(ibuf + have, 1, IO_SIZE, in);
            if (got < IO_SIZE) {
                if (ferror(in)) { rc = 7; break; }
                eof = 1;
            }
            got += have;
            pos = 0;
            op = 0;
            while (pos < got) {
                used = 0;
                count = 0;
                rc = codec_decode_next(&source, ibuf + pos, got - pos,
                                       &used, decoded, TBL_MAX_SCALARS,
                                       &count, 0);
                if (rc == 0) {
                    if (!eof) break;
                    if (!replace) {
                        detail_n = got - pos;
                        conversion_error_bytes(error, conversion_input_error_name(from),
                                               from, base + pos, ibuf + pos, detail_n);
                        rc = 8;
                        break;
                    }
                    used = conversion_incomplete_consume(from, got - pos);
                    if (used == 0) used = 1;
                    decoded[0] = 0xFFFDUL;
                    count = 1;
                    if (error != NULL) ++error->replaced_input;
                } else if (rc < 0) {
                    if (!replace) {
                        detail_n = got - pos;
                        conversion_error_bytes(error, conversion_input_error_name(from),
                                               from, base + pos, ibuf + pos, detail_n);
                        rc = 9;
                        break;
                    }
                    used = conversion_invalid_consume(from, ibuf + pos, got - pos);
                    if (used == 0) used = 1;
                    decoded[0] = 0xFFFDUL;
                    count = 1;
                    if (error != NULL) ++error->replaced_input;
                }
                if (used > got - pos || (used == 0 && count == 0)) {
                    conversion_error_simple(error, "CODEC_NO_PROGRESS", from);
                    rc = 12;
                    break;
                }
                pos += used;
                for (i = 0; i < count; ++i) {
                    scalar = decoded[i];
                    used = 0;
                    wrote = 0;
                    rc = codec_encode_next(&cp437, &scalar, 1, &used,
                                           midbuf, sizeof(midbuf), &wrote, 1);
                    if (rc != 1 || used != 1 || wrote != 1) {
                        if (!replace) {
                            conversion_error_scalar(error, "CP437_REVERSE",
                                                    "CP437 glyph table",
                                                    source_index, scalar);
                            rc = 13;
                            break;
                        }
                        midbuf[0] = (unsigned char)'?';
                        if (error != NULL) ++error->replaced_recovery;
                    }
                    ++source_index;
                    rc = recovery_feed_byte(&cp949, &dest, out, obuf, &op,
                                            queue, &queue_count, midbuf[0],
                                            &mhave, &pending_byte, &pending_offset,
                                            &recovered_offset, &output_index,
                                            &eol, replace, error, to);
                    if (rc != 0) break;
                }
                if (rc != 0) break;
            }
            if (rc == 8 || rc == 9 || rc == 10 || rc == 11 || rc == 12 ||
                rc == 13 || rc == 14 || rc == 7) {
                if (op && !io_write_all(out, obuf, op)) rc = 11;
                break;
            }
            if (op && !io_write_all(out, obuf, op)) { rc = 11; break; }
            op = 0;
            base += pos;
            have = got - pos;
            if (have > TBL_MAX_CODE_BYTES - 1) { rc = 12; break; }
            if (have) memmove(ibuf, ibuf + pos, have);
            if (eof && have) {
                conversion_error_bytes(error, conversion_input_error_name(from),
                                       from, base, ibuf, have);
                rc = 8;
                break;
            }
        }
        if (rc == 0 && mhave) {
            if (!replace) {
                conversion_error_bytes(error, "INVALID_CP949", "CP949 recovery bytes",
                                       pending_offset, &pending_byte, 1);
                rc = 14;
            } else {
                U32 replacement;
                replacement = 0xFFFDUL;
                if (error != NULL) ++error->replaced_recovery;
                rc = recovery_emit(&dest, out, obuf, &op, queue, &queue_count,
                                   &replacement, 1, &eol, replace, error,
                                   &output_index, to, 0);
            }
        }
        if (rc == 0) {
            if (!eol_finish(&eol, final_eol, &final_eol_count) ||
                queue_count + final_eol_count > SCALAR_QUEUE_SIZE) {
                rc = 12;
            } else {
                for (j = 0; j < final_eol_count; ++j)
                    queue[queue_count++] = final_eol[j];
            }
        }
        if (rc == 0 && queue_count != 0)
            rc = recovery_flush(&dest, queue, &queue_count, 1, out,
                                obuf, &op, replace, error, &output_index, to);
        if (rc == 0 && op && !io_write_all(out, obuf, op)) rc = 11;
    }
    if (rc == 7) conversion_error_simple(error, "INPUT_READ_FAILED", inpath ? inpath : "stdin");
    else if (rc == 11) conversion_error_simple(error, "OUTPUT_WRITE_FAILED", outpath ? outpath : "stdout");
    rc = io_finish_pair(in, out, temp, outpath, rc);
    if (rc == 7 && error != NULL && error->name == NULL)
        conversion_error_simple(error, "INPUT_CLOSE_FAILED", inpath ? inpath : "stdin");
    else if (rc == 11 && error != NULL && error->name == NULL)
        conversion_error_simple(error, "OUTPUT_COMMIT_FAILED", outpath ? outpath : "stdout");

done:
    if (opened_dest) codec_close_encoder(&dest);
    if (opened_cp949) codec_close_decoder(&cp949);
    if (opened_cp437) codec_close_encoder(&cp437);
    if (opened_source) codec_close_decoder(&source);
    return rc;
}
