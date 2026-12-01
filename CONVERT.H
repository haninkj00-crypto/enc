#ifndef CONVERT_H
#define CONVERT_H
#include "CODEC.H"
#include "EOL.H"
int convert_file(const char *from, const char *to,
                 const char *inpath, const char *outpath, int replace, int eol_mode,
                 ConversionError *error);
int convert_file_recovery(const char *from, const char *to,
                          const char *inpath, const char *outpath, int replace, int eol_mode,
                          ConversionError *error);
#endif
