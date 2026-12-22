"""UNO R4 WiFi 用の .ota を作る:  python3 bin2ota.py in.bin out.ota"""
import struct, sys, zlib

N, F, MAGIC = 2048, 17, 0x23411002   # LZSSの窓・最大一致長、R4 WiFi の VID/PID

def lzss(data):
    hist = b" " * (N - F) + data
    out, acc, bits = bytearray(), 0, 0
    pos, end = N - F, len(hist)
    while pos < end:
        lo, best, at = max(0, pos - (N - F)), 1, 0
        limit = min(F, end - pos)
        while best < limit:
            j = hist.rfind(hist[pos:pos + best + 1], lo, pos)
            if j < 0:
                break
            best += 1
            while best < limit and j + best < pos and hist[j + best] == hist[pos + best]:
                best += 1
            at = j
        if best >= 2:
            code, n = ((at % N) << 4) | (best - 2), 16
        else:
            code, n = 0x100 | hist[pos], 9
        pos += best
        acc, bits = (acc << n) | code, bits + n
        while bits >= 8:
            bits -= 8
            out.append(acc >> bits)
            acc &= (1 << bits) - 1
    if bits:
        out.append(acc << (8 - bits))
    return bytes(out)

def make(data):
    body = struct.pack("<I", MAGIC) + bytes([0, 0, 0, 0, 0, 0, 0, 0x40]) + lzss(data)
    return struct.pack("<II", len(body), zlib.crc32(body)) + body

if __name__ == "__main__":
    src, dst = sys.argv[1:]
    raw = open(src, "rb").read()
    ota = make(raw)
    open(dst, "wb").write(ota)
    print(f"{len(raw)} -> {len(ota)} bytes")
