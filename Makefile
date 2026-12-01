CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra -Werror -std=c89 -pedantic
COMMON_SRC = FILEIO.C ERROR.C EOL.C CONVERT.C RECOVERY.C REGISTRY.C CODECIO.C TBL.C TBLREG.C FROM/UTF8.C FROM/UTF16.C TO/UTF8.C TO/UTF16.C FROM/ASCII.C TO/ASCII.C
COMMON_OBJ = $(COMMON_SRC:.C=.o)
PROD_OBJ = MAIN.o $(COMMON_OBJ)
TEST_OBJ = MAINTEST.o $(COMMON_OBJ) TEST.o

all: ENC
.PHONY: all clean test

# Production executable deliberately excludes TEST.C and its large test buffers.
ENC: $(PROD_OBJ)
	@set -e; trap 'rm -f ENC.NEW' 0; \
	  $(CC) $(CFLAGS) -o ENC.NEW $(PROD_OBJ); \
	  mv -f ENC.NEW ENC; \
	  trap - 0

# Self-test executable contains the test harness but is not the shipped program.
ENCCHK: $(TEST_OBJ)
	@set -e; trap 'rm -f ENCCHK.NEW' 0; \
	  $(CC) $(CFLAGS) -o ENCCHK.NEW $(TEST_OBJ); \
	  ./ENCCHK.NEW /TEST; \
	  mv -f ENCCHK.NEW ENCCHK; \
	  trap - 0

%.o: %.C
	$(CC) $(CFLAGS) -x c -c $< -o $@

MAINTEST.o: MAIN.C CODEC.H CONVERT.H EOL.H ERROR.H
	$(CC) $(CFLAGS) -DENC_SELFTEST -x c -c MAIN.C -o $@

MAIN.o: CODEC.H CONVERT.H EOL.H ERROR.H
FILEIO.o: CODEC.H FILEIO.H
ERROR.o: CODEC.H ERROR.H
EOL.o: CODEC.H EOL.H
CONVERT.o: CODEC.H CODECIO.H CONVERT.H EOL.H FILEIO.H ERROR.H TBL.H
RECOVERY.o: CODEC.H CODECIO.H CONVERT.H EOL.H FILEIO.H ERROR.H TBL.H
REGISTRY.o: CODEC.H
CODECIO.o: CODEC.H CODECIO.H TBL.H
TBL.o: CODEC.H TBL.H
TBLREG.o: TBL.H
TEST.o: CODEC.H CODECIO.H CONVERT.H EOL.H ERROR.H TBL.H
FROM/UTF8.o FROM/UTF16.o TO/UTF8.o TO/UTF16.o FROM/ASCII.o TO/ASCII.o: CODEC.H

test: ENC ENCCHK
	./ENCCHK /TEST
	python3 tools/test_runtime.py
	python3 tools/test_cli.py
	python3 tools/test_tbl.py TBL

clean:
	rm -f $(PROD_OBJ) MAINTEST.o TEST.o ENC ENC.NEW ENCCHK ENCCHK.NEW tools/tblruntime_test
