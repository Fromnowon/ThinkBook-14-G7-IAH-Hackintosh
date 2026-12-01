"""Create a personalized external-USB EFI in Ready/ without modifying any disk."""
import hashlib
import os
import plistlib
import re
import shutil
import subprocess
import tempfile
import uuid
import zipfile
from pathlib import Path

KIT = Path(__file__).resolve().parent.parent
DEPENDENCIES = [
    ("ECEnabler", 270716619, "https://github.com/averycblack/ECEnabler/releases/download/1.0.6/ECEnabler-1.0.6-RELEASE.zip",
     "e21149519856308c6c4c06e0917aef9e3423ff3e23b6ea77989099f4f2cf0f0a"),
    ("USBToolBox", 263664926, "https://github.com/USBToolBox/kext/releases/download/1.2.0/USBToolBox-1.2.0-RELEASE.zip",
     "c315a3a5acfd496dd97d0d19b4fbd1d487103d2fd541c5651583d4c9cebcfe07"),
    ("SimpleHDA", 779530987, "https://github.com/laobamac/SimpleHDA/releases/download/v1.0.2/SimpleHDA-Tahoe-v1.0.2-RELEASE.zip",
     "4e24a54ea58bc8196c517bd415b263313512832b6e28c455b97e18490a6230f0")]


def main():
    for line in (KIT/"SHA256SUMS").read_text().splitlines():
        sha, name = line.split("  ",1)
        with (KIT/name).open("rb") as stream:
            if hashlib.file_digest(stream,"sha256").hexdigest()!=sha:
                raise SystemExit("Checksum mismatch: "+name)
    target=KIT/"Ready"
    if target.exists():
        raise SystemExit("Ready already exists. Use its EFI, or move it aside to prepare a new identity.")
    with tempfile.TemporaryDirectory(dir=KIT) as work:
        temp=Path(work)
        ready=temp/"Ready"
        oc=ready/"EFI/OC"
        shutil.copytree(KIT/"BootFiles/EFI",ready/"EFI")
        for name,asset,url,sha in DEPENDENCIES:
            file=url.rsplit("/",1)[-1]
            archive=KIT/file
            if not archive.is_file():
                archive=temp/file
                owner_repo = url.split("github.com/", 1)[1].split("/releases/", 1)[0]
                api = f"https://api.github.com/repos/{owner_repo}/releases/assets/{asset}"
                curl = "curl.exe" if os.name=="nt" else "/usr/bin/curl"
                for endpoint in (url, api):
                    result = subprocess.run([curl,"--http1.1","--fail","--location","--connect-timeout","6","--max-time","25","--silent","--show-error","-H","Accept: application/octet-stream","-o",archive,endpoint])
                    if result.returncode==0 and hashlib.sha256(archive.read_bytes()).hexdigest()==sha:
                        break
                else:
                    if name=="SimpleHDA":
                        print("Audio download deferred. The graphics installer will retry.",flush=True)
                        continue
                    raise SystemExit(f"Could not download {url}. Place {file} beside the preparation script and retry.")
            if hashlib.sha256(archive.read_bytes()).hexdigest()!=sha:
                raise SystemExit("Unexpected upstream archive: "+file)
            with zipfile.ZipFile(archive) as z:
                for rel in ["Contents/Info.plist","Contents/MacOS/"+name]:
                    suffix=name+".kext/"+rel
                    members=[m for m in z.namelist() if not m.startswith("__MACOSX/") and (m==suffix or m.endswith("/"+suffix))]
                    if len(members)!=1:raise SystemExit("Unexpected upstream package layout: "+file)
                    dst=oc/"Kexts"/suffix
                    dst.parent.mkdir(parents=True,exist_ok=True)
                    dst.write_bytes(z.read(members[0]))
                    dst.chmod(0o755 if "/MacOS/" in rel else 0o644)
        cfg=plistlib.loads((KIT/"Profiles/FirstBoot.plist").read_bytes())
        tool=KIT/"Tools"/("macserial.exe" if os.name=="nt" else "macserial")
        serial,mlb=(v.strip() for v in subprocess.check_output([str(tool),"-g","-m","MacBookPro16,2","-n","1"],text=True).split("|"))
        if not re.fullmatch(r"[A-Z0-9]{10,12}",serial) or not re.fullmatch(r"[A-Z0-9]{17}",mlb):
            raise SystemExit("Could not generate platform identity.")
        cfg["PlatformInfo"]["Generic"].update(SystemSerialNumber=serial,MLB=mlb,SystemUUID=str(uuid.uuid4()).upper(),ROM=b"\x02"+os.urandom(5))
        for c in (cfg,plistlib.loads((KIT/"Profiles/Accelerated.plist").read_bytes())):
            for item in c["Kernel"]["Add"]:
                for key in ("PlistPath","ExecutablePath"):
                    if item[key] and not (oc/"Kexts"/item["BundlePath"]/item[key]).is_file():
                        raise SystemExit("Missing a required file in "+item["BundlePath"])
        data=plistlib.dumps(cfg,sort_keys=False)
        (oc/"config.plist").write_bytes(data)
        (oc/"config.firstboot.plist").write_bytes(data)
        ready.rename(target)
    print("Ready/EFI is complete. Copy this EFI folder to the root of your external FAT USB.",flush=True)


if __name__=="__main__":
    main()
