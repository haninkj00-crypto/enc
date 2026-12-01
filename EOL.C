#include "EOL.H"

static void eol_emit_break(int mode, U32 *output, unsigned int *count)
{
    if (mode == EOL_CRLF) output[(*count)++] = 0x0DUL;
    output[(*count)++] = 0x0AUL;
}

void eol_init(EOLState *state, int mode)
{
    if (state == 0) return;
    state->mode = mode;
    state->pending_cr = 0;
}

int eol_push(EOLState *state, U32 scalar,
             U32 output[3], unsigned int *count)
{
    if (state == 0 || output == 0 || count == 0) return 0;
    *count = 0;
    if (state->mode == EOL_KEEP) {
        output[0] = scalar;
        *count = 1;
        return 1;
    }
    if (state->mode != EOL_LF && state->mode != EOL_CRLF) return 0;

    if (state->pending_cr) {
        state->pending_cr = 0;
        eol_emit_break(state->mode, output, count);
        if (scalar == 0x0AUL) return 1;
    }

    if (scalar == 0x0DUL) {
        state->pending_cr = 1;
        return 1;
    }
    if (scalar == 0x0AUL) {
        eol_emit_break(state->mode, output, count);
        return 1;
    }
    output[(*count)++] = scalar;
    return 1;
}

int eol_finish(EOLState *state, U32 output[2], unsigned int *count)
{
    if (state == 0 || output == 0 || count == 0) return 0;
    *count = 0;
    if (state->mode != EOL_KEEP &&
        state->mode != EOL_LF && state->mode != EOL_CRLF) return 0;
    if (state->pending_cr) {
        state->pending_cr = 0;
        eol_emit_break(state->mode, output, count);
    }
    return 1;
}
