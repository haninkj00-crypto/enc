#include "CODEC.H"

int codec_name_equal(const char *a, const char *b)
{
    unsigned char ca, cb;
    if (a == 0 || b == 0) return a == b;
    while (*a && *b) {
        ca = (unsigned char)*a++;
        cb = (unsigned char)*b++;
        if (ca >= 'a' && ca <= 'z') ca = (unsigned char)(ca - 'a' + 'A');
        if (cb >= 'a' && cb <= 'z') cb = (unsigned char)(cb - 'a' + 'A');
        if (ca != cb) return 0;
    }
    return *a == *b;
}

/* Unicode transformation formats are algorithmic and do not need TBL files. */
static const Decoder decoders[] = {
    {"ASCII", codec_decode_ascii},
    {"US-ASCII", codec_decode_ascii},
    {"ISO646-US", codec_decode_ascii},
    {"ANSI_X3.4-1968", codec_decode_ascii},
    {"CP20127", codec_decode_ascii},
    {"UTF-8", codec_decode_utf8},
    {"CP65001", codec_decode_utf8},
    {"CP1200", codec_decode_utf16le},
    {"CP1201", codec_decode_utf16be},
    {"UTF-8-BOM", codec_decode_utf8},
    {"UTF-16LE", codec_decode_utf16le},
    {"UTF-16LE-BOM", codec_decode_utf16le},
    {"UTF-16BE", codec_decode_utf16be},
    {"UTF-16BE-BOM", codec_decode_utf16be},
    {0, 0}
};

static const Encoder encoders[] = {
    {"ASCII", codec_encode_ascii},
    {"US-ASCII", codec_encode_ascii},
    {"ISO646-US", codec_encode_ascii},
    {"ANSI_X3.4-1968", codec_encode_ascii},
    {"CP20127", codec_encode_ascii},
    {"UTF-8", codec_encode_utf8},
    {"CP65001", codec_encode_utf8},
    {"CP1200", codec_encode_utf16le},
    {"CP1201", codec_encode_utf16be},
    {"UTF-8-BOM", codec_encode_utf8},
    {"UTF-16LE", codec_encode_utf16le},
    {"UTF-16LE-BOM", codec_encode_utf16le},
    {"UTF-16BE", codec_encode_utf16be},
    {"UTF-16BE-BOM", codec_encode_utf16be},
    {0, 0}
};

const Decoder *codec_find_decoder(const char *name)
{
    int i;
    for (i = 0; decoders[i].name != 0; ++i)
        if (codec_name_equal(name, decoders[i].name)) return &decoders[i];
    return 0;
}

const Encoder *codec_find_encoder(const char *name)
{
    int i;
    for (i = 0; encoders[i].name != 0; ++i)
        if (codec_name_equal(name, encoders[i].name)) return &encoders[i];
    return 0;
}
