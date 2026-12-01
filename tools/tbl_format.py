"""Python reader/validator for ENCTBL1 external mapping tables."""
import struct
import zlib
from pathlib import Path

MAGIC = b"ENCTBL1\0"
HEADER_SIZE = 104
FWD_SIZE = 24
REV_SIZE = 24
FWD_INDEX_COUNT = 257
REV_INDEX_COUNT = 273
FWD = struct.Struct("<4sBBH4I")
REV = struct.Struct("<4IBB4sH")
U32 = struct.Struct("<I")


class TblError(ValueError):
    pass


class TblFile:
    def __init__(self, path):
        self.path = Path(path)
        self.data = self.path.read_bytes()
        if len(self.data) < HEADER_SIZE:
            raise TblError("short header")
        h = self.data[:HEADER_SIZE]
        if h[:8] != MAGIC:
            raise TblError("bad magic")
        self.major, self.minor, self.header_size, self.flags = struct.unpack_from("<HHHH", h, 8)
        self.max_code_len, self.max_scalars, self.fwd_size, self.rev_size, _ = struct.unpack_from("<BBHHH", h, 16)
        self.name = h[24:40].split(b"\0", 1)[0].decode("ascii")
        self.python_codec = h[40:56].split(b"\0", 1)[0].decode("ascii")
        fields = struct.unpack_from("<IIIIIIIIII", h, 56)
        (self.fwd_count, self.rev_count, self.fwd_index_count, self.rev_index_count,
         self.fwd_index_off, self.rev_index_off, self.fwd_len_off, self.fwd_off,
         self.rev_off, self.file_size) = fields
        self.crc32 = struct.unpack_from("<I", h, 96)[0]
        if self.major != 1 or self.header_size != HEADER_SIZE:
            raise TblError("unsupported version/header")
        if self.fwd_size != FWD_SIZE or self.rev_size != REV_SIZE:
            raise TblError("unsupported record size")
        if self.fwd_index_count != FWD_INDEX_COUNT or self.rev_index_count != REV_INDEX_COUNT:
            raise TblError("bad index count")
        if self.file_size != len(self.data):
            raise TblError("file size mismatch")
        if zlib.crc32(self.data[HEADER_SIZE:]) & 0xFFFFFFFF != self.crc32:
            raise TblError("payload CRC mismatch")
        expected_fwd_len = self.rev_index_off + self.rev_index_count * 4
        if self.fwd_index_off != HEADER_SIZE or self.fwd_len_off != expected_fwd_len:
            raise TblError("bad index offsets")
        if self.rev_index_off != self.fwd_index_off + self.fwd_index_count * 4:
            raise TblError("bad reverse index offset")
        if self.fwd_off != self.fwd_len_off + 256:
            raise TblError("bad forward data offset")
        if self.rev_off != self.fwd_off + self.fwd_count * FWD_SIZE:
            raise TblError("bad reverse data offset")
        if self.file_size != self.rev_off + self.rev_count * REV_SIZE:
            raise TblError("bad file size field")
        self.fi = self._u32_array(self.fwd_index_off, self.fwd_index_count)
        self.ri = self._u32_array(self.rev_index_off, self.rev_index_count)
        self.first_max = self.data[self.fwd_len_off:self.fwd_len_off + 256]
        self._check_index(self.fi, self.fwd_count, "forward")
        self._check_index(self.ri, self.rev_count, "reverse")

    def _u32_array(self, off, count):
        return [U32.unpack_from(self.data, off + i * 4)[0] for i in range(count)]

    @staticmethod
    def _check_index(idx, count, name):
        if not idx or idx[0] != 0 or idx[-1] != count:
            raise TblError("%s index boundary invalid" % name)
        if any(a > b for a, b in zip(idx, idx[1:])):
            raise TblError("%s index is not monotonic" % name)

    def forward_records(self):
        for i in range(self.fwd_count):
            off = self.fwd_off + i * FWD_SIZE
            key4, code_len, nscalar, reserved, *scalars = FWD.unpack_from(self.data, off)
            if reserved or not 1 <= code_len <= self.max_code_len or not 1 <= nscalar <= self.max_scalars:
                raise TblError("invalid forward record %d" % i)
            yield key4[:code_len], tuple(scalars[:nscalar])

    def reverse_records(self):
        for i in range(self.rev_count):
            off = self.rev_off + i * REV_SIZE
            vals = REV.unpack_from(self.data, off)
            scalars = tuple(vals[:self.max_scalars])
            nscalar, code_len, key4, reserved = vals[4:]
            if reserved or not 1 <= code_len <= self.max_code_len or not 1 <= nscalar <= self.max_scalars:
                raise TblError("invalid reverse record %d" % i)
            yield tuple(scalars[:nscalar]), key4[:code_len]

    def lookup_forward(self, key):
        lo, hi = self.fi[key[0]], self.fi[key[0] + 1]
        while lo < hi:
            mid = lo + (hi - lo) // 2
            k, seq = self._forward_at(mid)
            if k < key: lo = mid + 1
            elif k > key: hi = mid
            else: return seq
        return None

    def _forward_at(self, i):
        off = self.fwd_off + i * FWD_SIZE
        key4, n, sc, _, *s = FWD.unpack_from(self.data, off)
        return key4[:n], tuple(s[:sc])

    def lookup_reverse(self, seq):
        bucket = seq[0] >> 12
        lo, hi = self.ri[bucket], self.ri[bucket + 1]
        while lo < hi:
            mid = lo + (hi - lo) // 2
            s, b = self._reverse_at(mid)
            if s < seq: lo = mid + 1
            elif s > seq: hi = mid
            else: return b
        return None

    def _reverse_at(self, i):
        off = self.rev_off + i * REV_SIZE
        vals = REV.unpack_from(self.data, off)
        n, blen, key4, _ = vals[4:]
        return tuple(vals[:n]), key4[:blen]
