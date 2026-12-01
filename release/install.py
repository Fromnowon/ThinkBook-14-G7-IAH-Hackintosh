"""Install the 21TK release on its tested Intel Tahoe build. Run via Install.command."""
import argparse
import atexit
import fcntl
import hashlib
import json
import os
import platform
import plistlib
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import uuid
import zipfile
from pathlib import Path

KIT = Path(__file__).resolve().parent.parent
STATE = Path("/Library/ThinkBook21TK")
BACKUP = STATE / "original"
JOURNAL = STATE / "transaction.json"
KC = Path("/Library/KernelCollections/AuxiliaryKernelExtensions.kc")
CONFIG = Path("EFI/OC/config.plist")
LABEL = "21TK-25A354-v0.1.0"
ID_KEYS = ("SystemUUID", "SystemSerialNumber", "MLB", "ROM")
KEXTS = ("XeGfx", "XeGfxAccel", "XeGfxDisplay", "XeGfxAGDC", "XeGfxIntelFB")
GATES = {k: v.to_bytes(4, "little") for k, v in
         {"phase": 2, "trial": 1, "fail": 0, "starts": 0, "bootarm": 0,
          "expose": 1, "kms": 3, "swcursor": 1}.items()}
GATES["bootmode"] = bytes.fromhex("58424d31c0d40100000c000080070000")
AUDIO_URL = "https://github.com/laobamac/SimpleHDA/releases/download/v1.0.2/SimpleHDA-Tahoe-v1.0.2-RELEASE.zip"
AUDIO_HASH = "4e24a54ea58bc8196c517bd415b263313512832b6e28c455b97e18490a6230f0"


def run(*cmd):
    return subprocess.check_output([str(x) for x in cmd])


def plist(path):
    return plistlib.loads(path.read_bytes())


def save(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
        tmp.write(data)
        tmp.flush()
        os.fsync(tmp.fileno())
    os.replace(tmp.name, path)


def disk_info(path):
    return plistlib.loads(run("/usr/sbin/diskutil", "info", "-plist", path))


def find_usb(given, mount=True):
    partitions = plistlib.loads(run("/usr/sbin/diskutil", "list", "-plist", "external", "physical"))
    found = []
    for disk in partitions.get("AllDisksAndPartitions", []):
        for part in disk.get("Partitions", [disk]):
            if part.get("Content") not in ("EFI", "DOS_FAT_32", "DOS_FAT_16", "DOS_FAT_16_Hidden", "Windows_FAT_32", "Windows_FAT_16", "Microsoft Basic Data"):
                continue
            ident = part["DeviceIdentifier"]
            info = disk_info(ident)
            if info.get("Internal") is not False:
                continue
            mounted_here = False
            manual = None
            if not info.get("MountPoint") and mount and given is None:
                result = subprocess.run(["/usr/sbin/diskutil", "mount", ident], capture_output=True)
                if result.returncode:
                    if part.get("Content") not in ("DOS_FAT_16_Hidden", "EFI"):
                        continue
                    manual = Path(tempfile.mkdtemp(prefix="thinkbook-efi-", dir="/private/tmp"))
                    if subprocess.run(["/sbin/mount_msdos", "/dev/"+ident, manual], capture_output=True).returncode:
                        manual.rmdir()
                        continue
                mounted_here = True
                info = disk_info(ident)
            location = manual or info.get("MountPoint")
            if not location:
                continue
            volume = Path(location)
            def release_mount(device=ident, directory=manual):
                subprocess.run(["/usr/sbin/diskutil", "unmount", device], capture_output=True)
                if directory and not os.path.ismount(directory):
                    directory.rmdir()
            marker = volume / "EFI/OC/ThinkBook-21TK-release.txt"
            is_fat = manual is not None or info.get("FilesystemType", "").lower() == "msdos"
            if is_fat and marker.is_file() and marker.read_text().strip() == LABEL and (given is None or volume.resolve() == given.resolve()):
                found.append(volume)
                if mounted_here:
                    atexit.register(release_mount)
            elif mounted_here:
                release_mount()
    if len(found) != 1:
        raise RuntimeError("Mount the external FAT volume containing this kit's EFI. If several are mounted, pass --usb /Volumes/NAME.")
    return found[0]


def check_machine():
    if platform.system() != "Darwin" or platform.machine() != "x86_64":
        raise RuntimeError("Requires the Intel ThinkBook and macOS Tahoe.")
    build = run("/usr/bin/sw_vers", "-buildVersion").decode().strip()
    cpu = run("/usr/sbin/sysctl", "-n", "machdep.cpu.brand_string").decode().strip()
    if build != "25A354" or "285H" not in cpu:
        raise RuntimeError(f"Tested target is 285H / 25A354. Detected {cpu} / {build}.")
    print(f"Target: {cpu}, Tahoe {build}", flush=True)


def verify():
    for line in (KIT / "SHA256SUMS").read_text().splitlines():
        expected, name = line.split("  ", 1)
        with (KIT / name).open("rb") as f:
            actual = hashlib.file_digest(f, "sha256").hexdigest()
        if actual != expected:
            raise RuntimeError("Checksum mismatch: " + name)


def target_paths():
    paths = [Path("/Library/Extensions") / (name + ".kext") for name in KEXTS]
    paths += [Path("/Library/GPUBundles") / n for n in ("XeMTLDriver.bundle", "xemtl", "xemtl-allow.txt")]
    paths += [Path("/Library/LaunchDaemons") / ("com.xegfx." + n + ".plist") for n in ("m4a2bootguard", "slpc-tune", "ws-iop-sync")]
    paths += [Path("/usr/local/xegfx") / n for n in ("m3db-bounded-probe.py", "m3db-health.py", "m3db-ws-report.py", "m4a2-bootguard.sh", "ws-iop-sync.sh", "slpc-tune.sh")]
    return paths


def aux_entries(path):
    if not path.exists():
        return {}
    output = run("/usr/bin/kmutil", "inspect", "-a", "x86_64", "-A", path).decode()
    entries = dict(re.findall(r"^([A-Za-z][A-Za-z0-9_.-]+)\t([^\t\n]+)\t", output, re.M))
    if not entries and path.stat().st_size > 0:
        # An empty AuxKC is valid. If identifiers are present, reject an unknown output format.
        if re.search(r"\b(?:com|org|as)\.[a-zA-Z]", output):
            raise RuntimeError("Could not parse the existing auxiliary collection.")
    return entries


def rebuild(old):
    candidate = STATE / "candidate.kc"
    candidate.unlink(missing_ok=True)
    cmd = ["/usr/bin/kmutil", "create", "-n", "aux", "--volume-root", "/", "--allow-missing-kdk",
           "-B", "/System/Library/KernelCollections/BootKernelExtensions.kc",
           "-S", "/System/Library/KernelCollections/SystemKernelExtensions.kc",
           "--repository", "/Library/Extensions", "--repository", "/Library/Apple/System/Library/Extensions",
           "-A", candidate, "-z"]
    kernel = Path("/System/Library/Kernels/kernel")
    if kernel.is_file():
        cmd += ["--kernel", kernel]
    run(*cmd)
    wanted = {}
    for name in KEXTS:
        info = plist(Path("/Library/Extensions") / (name + ".kext") / "Contents/Info.plist")
        wanted[info["CFBundleIdentifier"]] = info["CFBundleVersion"]
    new = aux_entries(candidate)
    for key, value in (old | wanted).items():
        if new.get(key) != value:
            raise RuntimeError("AuxKC failed to preserve or include " + key)
    if set(new) - (set(wanted) | set(old)):
        raise RuntimeError("Unexpected kext added to AuxKC. Review pending third-party updates.")
    os.chmod(candidate, 0o744)
    KC.parent.mkdir(parents=True, exist_ok=True)
    os.replace(candidate, KC)


def ditto(src, dst):
    dst.parent.mkdir(parents=True, exist_ok=True)
    run("/usr/bin/ditto", "--noqtn", src, dst)


def remove(p):
    if p.is_symlink() or p.is_file():
        p.unlink()
    elif p.is_dir():
        shutil.rmtree(p)


def write_gate(name, value):
    key = "xegfx-disp-" + name
    if value is None:
        current = plistlib.loads(run("/usr/sbin/nvram", "-xp"))
        if key in current:
            run("/usr/sbin/nvram", "-d", key)
    elif isinstance(value, bytes):
        run("/usr/sbin/nvram", key + "=" + "".join(f"%{b:02x}" for b in value))
    else:
        run("/usr/sbin/nvram", key + "=" + str(value))


def identity(profile):
    g = profile["PlatformInfo"]["Generic"]
    if g["SystemSerialNumber"] != "W00000000001":
        return {k: g[k] for k in ID_KEYS}
    serial, mlb = (v.strip() for v in run(KIT / "Tools/macserial", "-g", "-m", "MacBookPro16,2", "-n", "1").decode().split("|"))
    if not re.fullmatch(r"[A-Z0-9]{10,12}", serial) or not re.fullmatch(r"[A-Z0-9]{17}", mlb):
        raise RuntimeError("macserial returned an unexpected result")
    return dict(SystemSerialNumber=serial, MLB=mlb, ROM=b"\x02"+os.urandom(5), SystemUUID=str(uuid.uuid4()).upper())


def audio_files(temp):
    local = KIT / "SimpleHDA-Tahoe-v1.0.2-RELEASE.zip"
    package = local if local.exists() else temp / "audio.zip"
    if not local.exists():
        r = subprocess.run(["/usr/bin/curl", "-fLsS", "--connect-timeout", "6", "--max-time", "45", "-o", package, AUDIO_URL])
        if r.returncode:
            print("Audio download unavailable. Graphics installation can continue. Use the audio command later.", flush=True)
            return None
    if hashlib.sha256(package.read_bytes()).hexdigest() != AUDIO_HASH:
        raise RuntimeError("SimpleHDA archive checksum mismatch")
    source = temp / "SimpleHDA.kext"
    with zipfile.ZipFile(package) as z:
        for name in ["Contents/Info.plist", "Contents/MacOS/SimpleHDA"]:
            dst = source / name
            dst.parent.mkdir(parents=True, exist_ok=True)
            dst.write_bytes(z.read("SimpleHDA-Tahoe-v1.0.2-RELEASE/SimpleHDA.kext/"+name))
            dst.chmod(0o755 if "/MacOS/" in name else 0o644)
    return source


def add_audio(profile):
    items = profile["Kernel"]["Add"]
    if not any(k["BundlePath"] == "SimpleHDA.kext" for k in items):
        index = next(i for i,k in enumerate(items) if k["BundlePath"] == "AppleALC.kext")
        items.insert(index+1, plist(KIT / "Tools/audio-entry.plist"))


def snapshot(volume):
    if BACKUP.exists():
        shutil.rmtree(BACKUP)
    BACKUP.mkdir(mode=0o700)
    paths = target_paths() + [KC]
    existing = []
    for i,p in enumerate(paths):
        if p.is_symlink():
            raise RuntimeError("Unexpected symlink at " + str(p))
        if p.exists():
            ditto(p, BACKUP / str(i))
            existing.append(i)
    for rel,tag in [(CONFIG,"config.plist"),(Path("EFI/OC/Kexts/SimpleHDA.kext"),"audio.kext")]:
        if (volume/rel).exists():
            ditto(volume/rel, BACKUP/tag)
    nv = plistlib.loads(run("/usr/sbin/nvram", "-xp"))
    save(BACKUP/"gates.plist", plistlib.dumps({k:nv["xegfx-disp-"+k] for k in GATES if "xegfx-disp-"+k in nv}))
    return {"phase":"installing", "existing":existing, "volume":disk_info(volume).get("VolumeUUID",""), "version":LABEL}


def restore(volume, state):
    if state["volume"] and disk_info(volume).get("VolumeUUID") != state["volume"]:
        raise RuntimeError("Rollback requires the same external USB.")
    save(volume/CONFIG, (BACKUP/"config.plist").read_bytes())
    prior = plist(BACKUP/"gates.plist")
    for key in GATES:
        write_gate(key, prior.get(key))
    for i,p in enumerate(target_paths()+[KC]):
        remove(p)
        if i in state["existing"]:
            ditto(BACKUP/str(i), p)
    audio = volume / "EFI/OC/Kexts/SimpleHDA.kext"
    remove(audio)
    if (BACKUP/"audio.kext").exists():
        ditto(BACKUP/"audio.kext",audio)
    remove(STATE/"python")
    state["phase"] = "restored"
    save(JOURNAL,json.dumps(state).encode())
    print("Original files, USB profile, graphics NVRAM and AuxKC restored. Restart when ready.")


def install(volume, temp):
    current = plist(volume/CONFIG)
    first = plist(KIT/"Profiles/FirstBoot.plist")
    expected = plistlib.loads(plistlib.dumps(current))
    for key in ID_KEYS:
        expected["PlatformInfo"]["Generic"][key] = first["PlatformInfo"]["Generic"][key]
    if expected != first:
        raise RuntimeError("USB config differs from this kit’s FirstBoot profile. Use a fresh copy on an external USB.")
    ids = identity(current)
    usb_audio = volume/"EFI/OC/Kexts/SimpleHDA.kext"
    audio_hashes = {"Contents/MacOS/SimpleHDA": "78914c0dc1c8ad7143e35b2e9d329be35d30b24df32f69843096a8aa1eb92833",
                    "Contents/Info.plist": "bae79bd8a2b91bcecd38cb3c92577a7b44a8eee2339ab56f65c52d9fd9ed9da5"}
    prepared_audio = all((usb_audio/k).is_file() and hashlib.sha256((usb_audio/k).read_bytes()).hexdigest()==v for k,v in audio_hashes.items())
    audio = None if prepared_audio else audio_files(temp)
    before = aux_entries(KC)
    stage = temp / "stage"
    with tarfile.open(KIT/"Payload/graphics.tgz") as archive:
        archive.extractall(stage,filter="data")
    for p in target_paths():
        if not (stage / p.relative_to("/")).exists():
            raise RuntimeError("Missing payload: "+str(p))
    if (STATE/"python").exists():
        raise RuntimeError("Unexpected previous runtime in "+str(STATE))
    state = snapshot(volume)
    save(JOURNAL,json.dumps(state).encode())
    try:
        # The bootguard uses this private interpreter before anyone can log in.
        ditto(Path(sys.base_prefix), STATE/"python")
        for p in target_paths():
            remove(p)
            ditto(stage/p.relative_to("/"),p)
        Path("/Library/XeGfxTrial").mkdir(exist_ok=True)
        for n in ("aircache","spvcache"):
            cache = Path("/Library/GPUBundles/xemtl")/n
            cache.mkdir(exist_ok=True)
            cache.chmod(0o1777)
        rebuild(before)
        acc = plist(KIT/"Profiles/Accelerated.plist")
        acc["PlatformInfo"]["Generic"].update(ids)
        if audio:
            ditto(audio, usb_audio)
        if prepared_audio or audio:
            add_audio(acc)
        for k,v in GATES.items():
            write_gate(k,v)
        save(volume/CONFIG,plistlib.dumps(acc,sort_keys=False))
        state["phase"]="installed"
        save(JOURNAL,json.dumps(state).encode())
    except BaseException:
        restore(volume,state)
        raise
    print("Installed. Restart via this external USB, keep the lid open and allow the bootguard to finish.")


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("action",choices=["install","rollback","check","audio"],nargs="?",default="install")
    parser.add_argument("--usb",type=Path)
    args=parser.parse_args()
    check_machine()
    verify()
    volume=find_usb(args.usb,mount=args.action!="check")
    print("External EFI:",volume,flush=True)
    if args.action=="check":
        print("Build, payload integrity and external USB marker verified.");return
    if os.geteuid()!=0:
        raise RuntimeError("Administrator privileges required.")
    STATE.mkdir(mode=0o700,parents=True,exist_ok=True)
    if STATE.is_symlink() or STATE.stat().st_uid!=0 or STATE.stat().st_mode & 0o022:
        raise RuntimeError("Unsafe ownership or permissions on transaction directory.")
    with (STATE/"lock").open("a") as lock, tempfile.TemporaryDirectory(prefix="21tk-") as tmp:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        state=json.loads(JOURNAL.read_text()) if JOURNAL.exists() else {}
        if args.action=="rollback":
            if state.get("phase") not in ("installing","installed"):raise RuntimeError("No installation to roll back.")
            restore(volume,state);return
        if args.action=="audio":
            if state.get("phase")!="installed" or (state["volume"] and disk_info(volume).get("VolumeUUID")!=state["volume"]):raise RuntimeError("Use the installed kit and matching USB first.")
            src=audio_files(Path(tmp))
            if not src:raise RuntimeError("Download the pinned audio ZIP beside Install.command and retry.")
            profile=plist(volume/CONFIG);ditto(src,volume/"EFI/OC/Kexts/SimpleHDA.kext");add_audio(profile);save(volume/CONFIG,plistlib.dumps(profile,sort_keys=False));print("Audio enabled for next boot.");return
        if state.get("phase") in ("installing","installed"):
            raise RuntimeError("An installation already exists. Use rollback before reinstalling.")
        install(volume,Path(tmp))


if __name__=="__main__":
    try:main()
    except (RuntimeError,OSError,ValueError,subprocess.CalledProcessError) as exc:
        sys.exit(str(exc))
