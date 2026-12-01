"""Build the upstream AirportItlwm-Tahoe target with the macOS Command Line Tools."""
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import argparse
import hashlib
import json
import plistlib
import struct
import subprocess
import tempfile

root = Path.cwd()
build = root.parent / 'wifi-build'
build.mkdir(exist_ok=True)
def output(*cmd):
    return subprocess.check_output(cmd, text=True).strip()

parser = argparse.ArgumentParser()
parser.add_argument('--be200-only', action='store_true',
                    help='Package the GL-C0/FM-C0 firmware variants for this laptop')
parser.add_argument('--25a354-abi', dest='abi_25a354', action='store_true',
                    help='Use the IO80211InfraProtocol slots verified on build 25A354')
args = parser.parse_args()
header = root / 'MacKernelSDK/Headers/IOKit/pci/IOPCIDevice.h'
original = '64a32261140503d1b332dd67ab656d3f79e946f223a730ad739b81fe5bb5ae3a'
if hashlib.sha256(header.read_bytes()).hexdigest() == original:
    subprocess.run(['python3', 'scripts/prepare_tahoe_sdk.py'], check=True)
elif 'OSMetaClassDeclareReservedUsed(IOPCIDevice,  3);' not in header.read_text():
    raise SystemExit('Unexpected IOPCIDevice.h layout')
firmware = root / 'itlwm/firmware'
with tempfile.TemporaryDirectory() as tmp:
    if args.be200_only:
        for suffix in ['-92.ucode', '-92.pnvm', '-86.ucode', '.pnvm']:
            src = firmware / ('iwlwifi-gl-c0-fm-c0' + suffix)
            if not src.is_file():
                raise FileNotFoundError(src)
            (Path(tmp) / src.name).symlink_to(src)
        firmware = Path(tmp)
    subprocess.run(['python3', 'scripts/zlib_compress_fw.py', 'include/FwBinary.cpp',
                    str(firmware)], check=True)
project = output('plutil', '-convert', 'json', '-o', '-', 'itlwm.xcodeproj/project.pbxproj')
objects = json.loads(project)['objects']
target = next(x for x in objects.values() if x.get('isa') == 'PBXNativeTarget' and x.get('name') == 'AirportItlwm-Tahoe')
parents = {child:key for key, group in objects.items() for child in group.get('children', [])}
def resolve(key):
    obj = objects[key]
    prefix = resolve(parents[key]) if key in parents and obj.get('sourceTree') == '<group>' else root
    return prefix / obj.get('path', '')
def phase(name):
    return next(objects[x] for x in target['buildPhases'] if objects[x]['isa'] == name)
files = [objects[x]['fileRef'] for x in phase('PBXSourcesBuildPhase')['files'] if 'fileRef' in objects[x]]
# Clang header maps preserve each header's physical parent for relative includes.
entries = {}
for key, ref in objects.items():
    if ref.get('isa') == 'PBXFileReference' and str(ref.get('path','')).endswith(('.h','.hpp')):
        src = resolve(key)
        if src.is_file():
            entries.setdefault(src.name, src)
count = 1 << (2*len(entries)).bit_length()
buckets = [(0, 0, 0)] * count
strings = bytearray(b'\0')
def intern(value):
    pos = len(strings)
    strings.extend(value.encode() + b'\0')
    return pos
for name,path in entries.items():
    index = sum(ord(c)*13 for c in name.lower()) % count
    while buckets[index][0]: index = (index+1) % count
    buckets[index] = (intern(name),intern(str(path.parent)+'/'),intern(path.name))
hmap = build/'headers.hmap'
hmap.write_bytes(struct.pack('<IHHIIII',0x686d6170,1,0,24+count*12,len(entries),count,max(len(str(p)) for p in entries.values()))+b''.join(struct.pack('<III',*b) for b in buckets)+strings)
sdk = Path(output('xcrun','--sdk','macosx','--show-sdk-path'))
res = Path(output('clang','-print-resource-dir'))
opts = ['-arch','x86_64','-mmacosx-version-min=10.15','-mkernel','-fapple-kext','-fno-builtin','-fno-common','-fno-stack-protector','-fno-exceptions','-fno-rtti','-fno-use-cxa-atexit','-fno-threadsafe-statics','-nostdinc','-std=gnu++14','-Os','-w','-DKERNEL','-DKERNEL_PRIVATE','-DDRIVER_PRIVATE','-DAPPLE','-DNeXT','-D__APPLE_API_PRIVATE','-DITL_AWDL_TARGET','-DAIRPORT_WCL','-DAIRPORT_VTD','-D__IO80211_TARGET=__MAC_26_0','-DAIRPORT','-D__PRIVATE_SPI__','-DIO80211FAMILY_V2','-DIEEE80211_STA_ONLY','-DITL_TAHOE_25D2140','-DITLWM_VERSION="2.4.0"','-DGIT_COMMIT="_8abe571_25A354"','-I'+str(hmap),'-Iinclude','-Iinclude/Airport','-Iitl80211/openbsd','-Iitl80211','-IMacKernelSDK/Headers','-isystem',str(res/'include'),'-isystem',str(sdk/'System/Library/Frameworks/Kernel.framework/Headers'),'-include','itlwm/PrivateSPI.pch']
if args.abi_25a354:
    opts.append('-DITL_TAHOE_25A354')

def compile_file(key):
    path = resolve(key)
    assert path.is_file(), path
    dst = build / (key+'.o')
    proc=subprocess.run(['clang++','-x','c++',*opts,'-c',str(path),'-o',str(dst)],capture_output=True,text=True)
    if proc.returncode: raise RuntimeError(f'{path}\n{proc.stderr[:5000]}')
    return dst
with ThreadPoolExecutor(max_workers=2) as pool:
    units = list(pool.map(compile_file,files))
kmod = build/'kmod.c'
kmod.write_text('''#include <mach/mach_types.h>
extern kern_return_t _start(kmod_info_t *, void *);
extern kern_return_t _stop(kmod_info_t *, void *);
KMOD_EXPLICIT_DECL(com.zxystd.AirportItlwm, "2.4.0", _start, _stop)
__private_extern__ kmod_start_func_t *_realmain = 0;
__private_extern__ kmod_stop_func_t *_antimain = 0;
__private_extern__ int _kext_apple_cc = __APPLE_CC__;
''')
subprocess.run(['clang','-arch','x86_64','-mmacosx-version-min=10.15','-mkernel','-DKERNEL','-DKERNEL_PRIVATE','-nostdinc','-IMacKernelSDK/Headers','-isystem',str(res/'include'),'-c',str(kmod),'-o',str(build/'kmod.o')],check=True)
contents=build/'AirportItlwm.kext/Contents'
(contents/'MacOS').mkdir(parents=True,exist_ok=True)
subprocess.run(['clang++','-arch','x86_64','-mmacosx-version-min=10.15','-nostdlib','-Xlinker','-kext','-Xlinker','-export_dynamic','-Xlinker','-dead_strip',*map(str,units),str(build/'kmod.o'),'-LMacKernelSDK/Library/x86_64','-L'+str(sdk/'usr/lib'),'-lkmodc++','-lkmod',str(res/'lib/darwin/libclang_rt.cc_kext.a'),'-o',str(contents/'MacOS/AirportItlwm')],check=True)
info=(root/'AirportItlwm/WCL/Info.plist').read_text()
for k,v in {'DEVELOPMENT_LANGUAGE':'en','EXECUTABLE_NAME':'AirportItlwm','PRODUCT_BUNDLE_IDENTIFIER':'com.zxystd.AirportItlwm','PRODUCT_NAME':'AirportItlwm','PRODUCT_BUNDLE_PACKAGE_TYPE':'KEXT','MODULE_VERSION':'2.4.0'}.items(): info=info.replace('$('+k+')',v)
assert '$(' not in info
bundle = plistlib.loads(info.encode())
if args.be200_only:
    pci = bundle['IOKitPersonalities']['itlwm']
    pci['IOPCIMatch'] = '0x272b8086'
    pci['IOPCISecondaryMatch'] = '0x00f48086'
(contents/'Info.plist').write_bytes(plistlib.dumps(bundle,sort_keys=False))
print('Built',contents,flush=True)
