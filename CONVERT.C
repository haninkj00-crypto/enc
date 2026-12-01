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

/* Encode as much of the pending Unicode sequence as the destination permits.
   A TBL encoder may keep a short prefix pending until a longer mapping can be
   ruled out. The same queue handles all current algorithmic encoders. */
static int flush_scalars(EncoderSession *encoder, U32 *queue,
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
        if (rc < 0 || used == 0 || used > *queue_count || wrote == 0 ||
            wrote > sizeof(bytes)) {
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
        if (!final && *queue_count == 0) break;
    }
    return 0;
}

int convert_file(const char *from, const char *to, const char *inpath,
                 const char *outpath, int replace, int eol_mode, ConversionError *error)
{
    static DecoderSession decoder;
    static EncoderSession encoder;
    static unsigned char ibuf[IO_SIZE + TBL_MAX_CODE_BYTES];
    static unsigned char obuf[OUT_SIZE];
    static U32 scalar_queue[SCALAR_QUEUE_SIZE];
    FILE *in, *out;
    unsigned int have, got, pos, used, count, op, detail_n, i;
    unsigned int queue_count;
    unsigned long base, scalar_index;
    U32 decoded[TBL_MAX_SCALARS], normalized[3], final_eol[2];
    unsigned int normalized_count, final_eol_count, j;
    EOLState eol;
    int rc, eof, opened_decoder, opened_encoder;
#ifdef ET_DOS16
    char temp[128];
#else
    char temp[1024];
#endif

    conversion_error_clear(error);
    codec_close_decoder(&decoder);
    codec_close_encoder(&encoder);
    rc = codec_open_decoder(&decoder, from);
    if (rc != 1) {
        conversion_error_simple(error,
            rc < 0 ? "TABLE_OPEN_FAILED" : "UNSUPPORTED_INPUT_ENCODING", from);
        return 2;
    }
    opened_decoder = 1;
    rc = codec_open_encoder(&encoder, to);
    if (rc != 1) {
        conversion_error_simple(error,
            rc < 0 ? "TABLE_OPEN_FAILED" : "UNSUPPORTED_OUTPUT_ENCODING", to);
        codec_close_decoder(&decoder);
        return 2;
    }
    opened_encoder = 1;

    rc = io_open_pair(inpath, outpath, &in, &out, temp);
    if (rc) {
        if (rc == 4) conversion_error_simple(error, "INPUT_OPEN_FAILED", inpath ? inpath : "stdin");
        else if (rc == 5 || rc == 3) conversion_error_simple(error, "OUTPUT_OPEN_FAILED", outpath ? outpath : "stdout");
        else if (rc == 7) conversion_error_simple(error, "STDIN_BINARY_MODE_FAILED", "stdin");
        else if (rc == 11) conversion_error_simple(error, "STDOUT_BINARY_MODE_FAILED", "stdout");
        else conversion_error_simple(error, "OUTPUT_WRITE_FAILED", outpath ? outpath : "stdout");
        codec_close_encoder(&encoder);
        codec_close_decoder(&decoder);
        return rc;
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
    scalar_index = 0;
    queue_count = 0;
    eol_init(&eol, eol_mode);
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
            /* Keep final=0 here: a short table prefix must remain distinguishable
               from an invalid complete code so /REPLACE consumes it as one tail. */
            rc = codec_decode_next(&decoder, ibuf + pos, got - pos,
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
                if (!eol_push(&eol, decoded[i], normalized, &normalized_count) ||
                    queue_count + normalized_count > SCALAR_QUEUE_SIZE) {
                    conversion_error_simple(error, "SCALAR_QUEUE_OVERFLOW", from);
                    rc = 12;
                    break;
                }
                for (j = 0; j < normalized_count; ++j)
                    scalar_queue[queue_count++] = normalized[j];
            }
            if (rc == 12) break;
            rc = flush_scalars(&encoder, scalar_queue, &queue_count,
                               0, out, obuf, &op, replace,
                               error, &scalar_index, to);
            if (rc != 0) break;
        }
        if (rc == 8 || rc == 9 || rc == 10 || rc == 11 || rc == 12 || rc == 7) {
            if (op && !io_write_all(out, obuf, op)) rc = 11;
            break;
        }
        if (eof && pos == got) {
            if (!eol_finish(&eol, final_eol, &final_eol_count) ||
                queue_count + final_eol_count > SCALAR_QUEUE_SIZE) {
                conversion_error_simple(error, "SCALAR_QUEUE_OVERFLOW", from);
                rc = 12;
            } else {
                for (j = 0; j < final_eol_count; ++j)
                    scalar_queue[queue_count++] = final_eol[j];
                rc = flush_scalars(&encoder, scalar_queue, &queue_count, 1,
                                   out, obuf, &op, replace, error, &scalar_index, to);
            }
            if (rc != 0) {
                if (op && !io_write_all(out, obuf, op)) rc = 11;
                break;
            }
        }
        if (op && !io_write_all(out, obuf, op)) { rc = 11; break; }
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
    if (rc == 7) conversion_error_simple(error, "INPUT_READ_FAILED", inpath ? inpath : "stdin");
    else if (rc == 11) conversion_error_simple(error, "OUTPUT_WRITE_FAILED", outpath ? outpath : "stdout");
    rc = io_finish_pair(in, out, temp, outpath, rc);
    if (rc == 7 && error != NULL && error->name == NULL)
        conversion_error_simple(error, "INPUT_CLOSE_FAILED", inpath ? inpath : "stdin");
    else if (rc == 11 && error != NULL && error->name == NULL)
        conversion_error_simple(error, "OUTPUT_COMMIT_FAILED", outpath ? outpath : "stdout");

done:
    if (opened_encoder) codec_close_encoder(&encoder);
    if (opened_decoder) codec_close_decoder(&decoder);
    return rc;
}
