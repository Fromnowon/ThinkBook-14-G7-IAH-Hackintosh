#!/usr/bin/env python3
"""Offline synthetic tests. Does not access ioreg, pmset or any disk device."""
from pathlib import Path
import runpy
import unittest

api = runpy.run_path(str(Path(__file__).with_name("sd_status.py")))
inspect, geometry, interval, compare, skip = (api[k] for k in (
    "inspect", "geometry", "interval", "compare", "Unverified"))


def node(cls, kids=(), **kwargs):
    return dict(IOObjectClass=cls, IORegistryEntryChildren=list(kids), **kwargs)


def tree(media=True, host=True, version=1):
    card = node("IOMedia", Whole=True, Writable=False, Size=1024*1024, IORegistryEntryID=51,
                **{"BSD Name": "disk7", "BSD Minor": 7})
    disk = node("IOBlockStorageDriver", [card] if media else [])
    slot = node("AppleSDXCSlot", [node("AppleSDXCBlockStorageDevice", [disk])])
    o2 = node("IOPCIDevice", [node("AppleSDXC", [slot])] if host else [], IORegistryEntryLocation="0",
              **{key: value.to_bytes(4, "little") for key, value in
                 (("vendor-id", 0x1217), ("device-id", 0x8621), ("subsystem-vendor-id", 0x17aa),
                  ("subsystem-id", 0x38f7), ("revision-id", version), ("class-code", 0x080501))})
    usb = node("IOUSBHostDevice", [node("IOMedia", Whole=True, Size=1234, **{"BSD Name": "disk3"})])
    return [node("IOPCIDevice", [o2], IORegistryEntryLocation="1C,1"), usb]


def disk():
    return dict(WholeDisk=True, TotalSize=1024*1024, DeviceNode="/dev/disk7", DeviceIdentifier="disk7",
                DeviceBlockSize=512, VirtualOrPhysical="Physical", WritableMedia=False)


LOG = """2026-12-15 20:01:01 +0800 Sleep   Entering Sleep state due to Manual Sleep
2026-12-15 20:01:45 +0800 DarkWake DarkWake from Normal Sleep due to RTC
2026-12-15 20:02:01 +0800 Wake    DarkWake to FullWake from Normal Sleep due to RP02
"""


class Synthetic(unittest.TestCase):
    def test_controller(self):
        self.assertTrue(inspect(tree())["slot"])
        self.assertEqual(inspect(tree())["name"], "disk7")
        self.assertFalse(inspect(tree(False, False))["host"])
        self.assertFalse(inspect(tree(False))["media"])

    def test_identity(self):
        for rows in (tree()[1:], tree() + tree(), tree(version=2)):
            with self.assertRaises(skip):
                inspect(rows)
        rows = tree()
        rows[0]["IORegistryEntryLocation"] = "1D,1"
        with self.assertRaises(skip):
            inspect(rows)

    def test_false_branch(self):
        rows = tree()
        o2 = rows[0]["IORegistryEntryChildren"][0]
        o2["IORegistryEntryChildren"].append(rows[1])
        with self.assertRaises(skip):
            inspect(rows)

    def test_blocks(self):
        state = inspect(tree())
        self.assertEqual(geometry(state, disk()), (0, 522240, 1044480))
        for kwargs in [dict(WritableMedia=True), dict(ReadOnlyMedia=False), dict(WholeDisk=False),
                       dict(DeviceIdentifier="disk3"), dict(TotalSize=16), dict(VirtualOrPhysical="Virtual"),
                       dict(DeviceBlockSize=511)]:
            with self.assertRaises(skip):
                geometry(state, dict(disk(), **kwargs))
        with self.assertRaises(skip):
            geometry(dict(state, locked=False), disk())

    def test_single_wake(self):
        self.assertEqual(interval(LOG, 0, 2000000000), (60, 1, True))
        for data in (LOG + LOG, "", LOG.replace("Wake    ", "Unknown    ")):
            with self.assertRaises(skip):
                interval(data, 0, 2000000000)
        with self.assertRaises(skip):
            interval(LOG, 2000000000, 2100000000)

    def test_read_drift(self):
        first = dict(inspect(tree()), digest=b"one")
        self.assertEqual(compare(first, dict(first, digest=b"two")), ["digest"])
        self.assertIn("media", compare(first, inspect(tree(False))))
        self.assertEqual(compare(first, dict(first, name="disk11")), [])


if __name__ == "__main__":
    unittest.main()
