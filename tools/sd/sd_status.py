#!/usr/bin/env python3
"""Read-only BayHub 1217:8621 checks; never mounts, sleeps, ejects or changes settings."""
import argparse
import datetime as dt
import hashlib
import os
import plistlib
import re
import stat
import subprocess
import sys
import time


class Unverified(Exception):
    pass


def require(condition, reason):
    if not condition:
        raise Unverified(reason)


def run(*args):
    proc = subprocess.run(args, capture_output=True, timeout=50, env=dict(os.environ, LC_ALL="C"))
    require(proc.returncode == 0 and proc.stdout, f"{args[0]} unavailable or returned no evidence")
    return proc.stdout


def children(entry):
    return entry.get("IORegistryEntryChildren", [])


def walk(entries, path=()):
    for entry in entries:
        yield entry, path
        yield from walk(children(entry), path + (entry,))


def num(v):
    if type(v) is int:
        return v
    if isinstance(v, bytes) and 1 <= len(v) <= 8:
        return int.from_bytes(v, "little")
    return None


def inspect(entries):
    targets = [(node, path) for node, path in walk(entries) if
               node.get("IOObjectClass") == "IOPCIDevice" and
               num(node.get("vendor-id")) == 0x1217 and num(node.get("device-id")) == 0x8621]
    require(len(targets) == 1, "Expected exactly one real 1217:8621 PCI device")
    node, path = targets[0]
    for key, value in [("subsystem-vendor-id", 0x17aa), ("subsystem-id", 0x38f7),
                       ("revision-id", 1), ("class-code", 0x080501)]:
        require(num(node.get(key)) == value, "Unverified PCI " + key)
    pci = [p for p in path if p.get("IOObjectClass") == "IOPCIDevice"]
    parent = pci[-1] if pci else {}
    loc = str(parent.get("IORegistryEntryLocation", "")).lower()
    names = [str(r.get("IORegistryEntryName", "")).upper() for r in (parent, node)]
    route = str(node.get("acpi-path", "")).upper()
    matched = ((loc == "1c,1" and str(node.get("IORegistryEntryLocation", "")) in ("0", "0,0"))
               or names == ["RP02", "PXSX"]
               or re.search(r"\bRP02(?:@[\da-fA-F]+)?[/\\.]PXSX\b", route))
    require(matched, "Unverified RP02/PXSX parent path")
    hosts = [d for d in children(node) if d.get("IOObjectClass") == "AppleSDXC"]
    require(len(hosts) <= 1, "Multiple SD hosts")
    slots = [d for h in hosts for d in children(h) if d.get("IOObjectClass") == "AppleSDXCSlot"]
    require(len(slots) <= 1, "Multiple SD slots")
    whole = [(d, parents) for d, parents in walk(children(node))
             if d.get("IOObjectClass") == "IOMedia" and d.get("Whole") is True]
    require(len(whole) <= 1, "Ambiguous whole media")
    result = dict(host=bool(hosts), slot=bool(slots), media=False, digest=None)
    if whole:
        d, path = whole[0]
        order = [p.get("IOObjectClass") for p in path]
        require(order[:3] == ["AppleSDXC", "AppleSDXCSlot", "AppleSDXCBlockStorageDevice"],
                "Media is not under the expected SDXC block device")
        name = d.get("BSD Name", "")
        size = num(d.get("Size"))
        require(re.fullmatch(r"disk[0-9]+", name) and size and size >= 12288, "Invalid whole media node")
        result.update(media=True, name=name, size=size, locked=d.get("Writable") is False,
                      entry_id=num(d.get("IORegistryEntryID")), minor=num(d.get("BSD Minor")))
    return result


def registry():
    raw = run("/usr/sbin/ioreg", "-p", "IOService", "-a", "-l", "-w", "0")
    return inspect(plistlib.loads(raw))


def geometry(state, disk):
    name = state["name"]
    require(disk.get("DeviceIdentifier") == name and disk.get("WholeDisk", disk.get("Whole")) is True and
            disk.get("DeviceNode") == "/dev/" + name, "diskutil identity mismatch")
    require(disk.get("TotalSize", disk.get("Size")) == state["size"] and
            disk.get("VirtualOrPhysical") == "Physical", "Not the same physical media")
    lock_flags = []
    if "ReadOnlyMedia" in disk:
        lock_flags.append(disk["ReadOnlyMedia"] is True)
    if "WritableMedia" in disk:
        lock_flags.append(disk["WritableMedia"] is False)
    require(lock_flags and all(lock_flags) and state["locked"], "Require hardware write-protected test SD")
    require(state["entry_id"] is not None and state["minor"] is not None, "Missing IOMedia identity")
    block = num(disk.get("DeviceBlockSize"))
    require(block in (512, 1024, 2048, 4096) and state["size"] % block == 0, "Unsupported sector geometry")
    end = state["size"] - 4096
    return (0, (end // 2 // block) * block, end)


def sample(state):
    require(state["media"], "No AppleSDXC whole SD medium")
    disk = plistlib.loads(run("/usr/sbin/diskutil", "info", "-plist", "/dev/" + state["name"]))
    offsets = geometry(state, disk)
    path = "/dev/r" + state["name"]
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_CLOEXEC)
    try:
        status = os.fstat(fd)
        require(stat.S_ISCHR(status.st_mode) and os.minor(status.st_rdev) == state["minor"],
                "Raw SD device changed")
        require(registry() == state, "Media changed before sampling")
        h = hashlib.sha256()
        for offset in offsets:
            data = os.pread(fd, 4096, offset)
            require(len(data) == 4096, "Short read")
            h.update(data)
        require(registry() == state, "Media changed during sampling")
        return h.digest()
    finally:
        os.close(fd)


def boot_time():
    raw = run("/usr/sbin/sysctl", "-n", "kern.boottime")
    t = re.search(rb"\bsec\s*=\s*(\d+)", raw)
    require(t, "No boot time")
    return int(t[1])


def events(text, after, before):
    found = []
    for line in text.splitlines():
        m = re.match(r"^(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d [+-]\d{4})\s+"
                     r"(Sleep|DarkWake|Wake)\s+(.+)$", line)
        if not m:
            continue
        at = int(dt.datetime.strptime(m[1], "%Y-%m-%d %H:%M:%S %z").timestamp())
        if after < at <= before:
            found.append((at, m[2], m[3]))
    return found


def interval(log, start, end):
    ev = events(log, start, end)
    sleep = [i for i in ev if i[1] == "Sleep" and "Entering Sleep" in i[2]]
    wake = [i for i in ev if i[1] == "Wake" and re.search(r"\bWake from\b|\bto FullWake\b", i[2])]
    require(len(sleep) == len(wake) == 1 and sleep[0][0] < wake[0][0],
            "Need one logged Sleep followed by one full Wake in the observation interval")
    a, b = sleep[0][0], wake[0][0]
    dark = [e for e in ev if e[1] == "DarkWake" and a <= e[0] <= b]
    tagged = any(re.search(r"(?i)\b(?:AppleSDXC|SDXC|O2SD|RP02)\b", e[2]) for e in dark + wake)
    return b-a, len(dark), tagged


def summarize(state):
    print("BayHub 1217:8621 / RP02: AppleSDXC={}, slot={}, whole media={}".format(
        state["host"], state["slot"], state["media"]))
    if state["media"]:
        print("Card size={} bytes, hardware read-only reported={}".format(state["size"], state["locked"]))


def snapshot(read):
    state = registry()
    summarize(state)
    if read:
        state["digest"] = sample(state)
        print("Read-only samples: three 4 KiB reads completed, data and digest kept only in memory.")
    return state


def compare(first, last):
    keys = ["host", "slot", "media", "size", "locked", "digest"]
    return [key for key in keys if first.get(key) != last.get(key)]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--cold", action="store_true", help="operator confirms prior full power off and cold boot")
    ap.add_argument("--read", action="store_true", help="sample only a locked SD card, no files opened on it")
    ap.add_argument("--sleep-test", action="store_true", help="observe one manual sleep/wake, never initiates sleep")
    ap.add_argument("--empty", action="store_true", help="operator confirms reader empty for a control run")
    args = ap.parse_args()
    require(sys.platform == "darwin", "Only macOS hardware can be verified")
    require(not (args.read and args.empty), "Choose either --read or --empty")
    boot = boot_time()
    if args.cold:
        now = int(time.time())
        require(0 <= now - boot <= 600, "Collect in first ten minutes after power-on")
        log = run("/usr/bin/pmset", "-g", "log").decode("utf-8", "replace")
        require(not events(log, boot-1, now), "Sleep/wake already seen after boot")
        print("Cold boot reported by operator; OS uptime={} s. Power removal cannot be inferred.".format(now-boot))
    first = snapshot(args.read)
    require(not args.empty or not first["media"], "Unexpected card in empty control")
    if not args.sleep_test:
        if args.read:
            print("Sample reads succeeded at this time. No sleep test.")
            return 0
        print("Enumeration only; no media access or sleep test.")
        return 2
    require(sys.stdin.isatty(), "Interactive terminal required for manual sleep comparison")
    start = int(time.time())
    input("Observe one manual sleep and full wake. Press Return AFTER wake, without changing the card: ")
    require(boot_time() == boot, "Boot session changed")
    end = int(time.time())
    log = run("/usr/bin/pmset", "-g", "log").decode("utf-8", "replace")
    secs, dark, tag = interval(log, start, end)
    print("Logged sleep to full wake: {} seconds, {} DarkWake(s), SD/RP02 token in wake lines={}".format(
        secs, dark, tag))
    print("This observation does not establish wake causation or overnight power draw.")
    last = snapshot(False)
    if args.read and last["media"]:
        last["digest"] = sample(last)
    diff = compare(first, last)
    if diff:
        print("Changed across logged sleep:", ", ".join(diff))
        return 1
    if args.read:
        print("Same SD size and three equal samples across one observed cycle; no full-volume verification.")
        return 0
    if args.empty:
        print("Empty control stable for one observed cycle; no card tested.")
        return 0
    print("Only matching enumeration observed; no media read test.")
    return 2


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (Unverified, OSError, EOFError, subprocess.SubprocessError, ValueError, plistlib.InvalidFileException) as exc:
        print("UNVERIFIED:", exc, file=sys.stderr)
        sys.exit(2)
    except Exception as exc:
        print("UNVERIFIED: unable to interpret evidence:", type(exc).__name__, file=sys.stderr)
        sys.exit(2)
