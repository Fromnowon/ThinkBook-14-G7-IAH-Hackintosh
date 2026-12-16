# BayHub SD reader checks

This optional Python 3 tool targets the ThinkBook reader at RP02 (1217:8621, subsystem 17aa:38f7, revision 1). It observes the AppleSDXC path. It does not install a driver, mount media, initiate sleep, or change power settings.

Run from the repository root. The synthetic tests only use in-memory fixtures.

```sh
python3 -IB tools/sd/test_sd_offline.py
```

## Optional checks on macOS

- `python3 -IB tools/sd/sd_status.py` reports controller, host, slot and whole-media enumeration. Enumeration alone returns 2.
- `--cold` records the operator's confirmation of a full power-off. Run within ten minutes of boot, before any sleep. Uptime alone cannot prove a cold boot.
- `--empty --sleep-test` observes an empty-slot control. Confirm physically that no card is inserted. A missing host or slot still needs investigation even if enumeration stays unchanged.
- `--read --sleep-test` requires a hardware write-protected test card and permission to read its raw device. Check the lock before insertion. Keep the same card inserted. The script checks identity and geometry, samples three 4 KiB regions, and compares their in-memory digests across one cycle. Avoid personal media. Neither sampled data nor digests are printed.
- With `--sleep-test`, wait for the prompt, manually put the machine to sleep, wake it fully once, then press Return. Keep power and peripherals unchanged between control and card runs.

Exit 0 means the requested sample or empty control completed, 1 means a comparison changed, and 2 means insufficient evidence or invalid options. A matching sample covers only three regions. A wake-log token alone cannot attribute a wake to the reader. Measure energy separately with the project S0ix tools.
