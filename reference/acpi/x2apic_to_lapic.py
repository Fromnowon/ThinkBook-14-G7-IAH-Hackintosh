"""将只含 x2APIC (Type 9) 的原厂 MADT (APIC.aml) 重写为 macOS XNU 可识别的经典 LAPIC (Type 0) 表。"""

import struct
import sys
from pathlib import Path


def convert_madt(src: bytes) -> tuple[bytes, list[str]]:
    if src[:4] != b"APIC":
        raise ValueError("输入文件不是有效的 APIC/MADT 表")
    length = struct.unpack_from("<I", src, 4)[0]
    if length != len(src):
        raise ValueError(f"表头长度 {length} 与实际字节数 {len(src)} 不一致")

    header = bytearray(src[:44])
    rest = bytearray()
    cpus: list[tuple[int, int]] = []
    notes: list[str] = []

    off = 44
    while off < length:
        etype, elen = src[off], src[off + 1]
        if elen < 2 or off + elen > length:
            raise ValueError(f"偏移 {off:#x} 处的 MADT 子表长度非法: {elen}")
        entry = src[off : off + elen]
        if etype == 9:  # Processor Local x2APIC
            x2id, flags, uid = struct.unpack_from("<III", entry, 4)
            if flags & 1:
                if x2id >= 0xFF or uid > 0xFF:
                    raise ValueError(f"x2APIC ID {x2id:#x} / UID {uid} 超出 Type 0 单字节范围")
                cpus.append((uid, x2id))
        elif etype == 0xA:  # Local x2APIC NMI -> Type 4 Local APIC NMI
            nflags, uid, lint = struct.unpack_from("<HIB", entry, 2)
            pid = 0xFF if uid == 0xFFFFFFFF else uid
            rest += struct.pack("<BBBHB", 4, 6, pid, nflags, lint)
            notes.append(f"Type 10 x2APIC NMI (uid={uid:#x}, LINT{lint}) -> Type 4 (pid={pid:#x})")
        elif etype in (1, 2, 3, 4):
            rest += entry
            notes.append(f"保留 Type {etype} ({elen} bytes)")
        elif etype == 0:
            raise ValueError("原厂 MADT 已含 Type 0 表项，无需转换")
        else:
            notes.append(f"丢弃 Type {etype} ({elen} bytes)")
        off += elen

    procs = bytearray()
    for uid, apic_id in cpus:
        procs += struct.pack("<BBBBI", 0, 8, uid, apic_id, 1)

    table = header + procs + rest
    struct.pack_into("<I", table, 4, len(table))
    table[9] = 0
    table[9] = (-sum(table)) & 0xFF
    if sum(table) & 0xFF != 0:
        raise AssertionError("ACPI 校验和计算失败")

    notes.insert(0, f"共转换 {len(cpus)} 个已启用 CPU -> Type 0: " + ", ".join(f"(uid={u}, apic={a})" for u, a in cpus))
    return bytes(table), notes


def main() -> int:
    if len(sys.argv) != 3:
        print("用法: python x2apic_to_lapic.py <APIC.aml> <APIC-legacy.aml>")
        return 2
    src_path = Path(sys.argv[1])
    dst_path = Path(sys.argv[2])
    out_bytes, notes = convert_madt(src_path.read_bytes())
    dst_path.parent.mkdir(parents=True, exist_ok=True)
    dst_path.write_bytes(out_bytes)
    print(f"已生成 {dst_path} ({len(out_bytes)} bytes, checksum=0x{out_bytes[9]:02x})")
    for line in notes:
        print(" -", line)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
