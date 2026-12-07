#!/usr/bin/env python3
"""
imptool.py - PE32 import-table DLL redirector & XP wzcdlg compatibility checker.

Usage:
  python imptool.py redirect <src.dll> <dst.dll> OldDll.dll=new.dll ...
  python imptool.py check <wzcdlg.dll>
"""
import sys, struct

def rva_to_off(data, rva):
    pe = struct.unpack_from('<I', data, 0x3C)[0]
    nsec = struct.unpack_from('<H', data, pe + 6)[0]
    opth = struct.unpack_from('<H', data, pe + 20)[0]
    sec = pe + 24 + opth
    for i in range(nsec):
        s = sec + i * 40
        vs, va, rs, ro = struct.unpack_from('<4I', data, s + 8)
        if va <= rva < va + max(vs, rs):
            return ro + (rva - va)
    return None

def calc_pe_checksum(buf):
    pe = struct.unpack_from('<I', buf, 0x3C)[0]
    ck_off = pe + 24 + 64
    total = 0
    padded = buf + (b'\x00' if len(buf) % 2 else b'')
    for i in range(0, len(padded), 2):
        if i == ck_off or i == ck_off + 2:
            continue
        total += struct.unpack_from('<H', padded, i)[0]
        total = (total & 0xFFFF) + (total >> 16)
    total = (total & 0xFFFF) + (total >> 16)
    return total + len(buf)

def cmd_redirect(src, dst, pairs):
    mapping = {}
    for p in pairs:
        old, new = p.split('=', 1)
        mapping[old.lower()] = new.encode('ascii')

    buf = bytearray(open(src, 'rb').read())
    pe = struct.unpack_from('<I', buf, 0x3C)[0]
    imp_rva, _ = struct.unpack_from('<2I', buf, pe + 24 + 96 + 8)
    off = rva_to_off(buf, imp_rva)
    changed = 0
    while off is not None:
        ilt, ts, fwd, nr, iat = struct.unpack_from('<5I', buf, off)
        if not nr:
            break
        no = rva_to_off(buf, nr)
        end = buf.find(b'\x00', no)
        old_name = bytes(buf[no:end]).decode('ascii', 'replace')
        rep = mapping.get(old_name.lower())
        if rep is not None:
            if len(rep) > (end - no):
                raise ValueError(f"Replacement {rep!r} longer than {old_name!r}")
            buf[no:end + 1] = rep + b'\x00' * (end - no + 1 - len(rep))
            print(f"  redirect {old_name} -> {rep.decode('ascii')}")
            changed += 1
        off += 20

    # Zero then recompute PE checksum
    ck_off = pe + 24 + 64
    struct.pack_into('<I', buf, ck_off, calc_pe_checksum(buf))
    open(dst, 'wb').write(buf)
    print(f"wrote {dst} ({changed} import DLLs redirected)")

def cmd_check(path):
    buf = open(path, 'rb').read()
    checks = [
        (0x267D5, bytes([0x75, 0x65]), "in-range gate"),
        (0x31A5A, bytes([0x0D]),       "no-EAP return"),
        (0x22CDD, bytes([0x0F, 0x84]), "connect policy check"),
        (0x3390C, bytes([0x8D, 0x45, 0xEC]), "connected-status selector"),
    ]
    all_ok = True
    for rva, expected, label in checks:
        off = rva_to_off(buf, rva)
        got = bytes(buf[off:off + len(expected)]) if off is not None else b''
        ok = (got == expected)
        if not ok:
            all_ok = False
        print(f"  RVA 0x{rva:05x} ({label}): {'OK' if ok else f'MISMATCH got={got.hex()} expected={expected.hex()}'}")
    print("COMPATIBLE with vanq.c (XP SP2 layout)" if all_ok else "INCOMPATIBLE: RVA/opcode mismatch (likely SP3/different build)")
    sys.exit(0 if all_ok else 1)

if __name__ == '__main__':
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(2)
    cmd = sys.argv[1]
    if cmd == 'redirect':
        cmd_redirect(sys.argv[2], sys.argv[3], sys.argv[4:])
    elif cmd == 'check':
        cmd_check(sys.argv[2])
    else:
        print(__doc__)
        sys.exit(2)
