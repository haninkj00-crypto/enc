#ifndef EOL_H
#define EOL_H
#include "CODEC.H"

#define EOL_KEEP 0
#define EOL_LF 1
#define EOL_CRLF 2

typedef struct {
    int mode;
    int pending_cr;
} EOLState;

void eol_init(EOLState *state, int mode);
int eol_push(EOLState *state, U32 scalar,
             U32 output[3], unsigned int *count);
int eol_finish(EOLState *state, U32 output[2], unsigned int *count);

#endif
