from pathlib import Path
import re,json
obs=json.loads(Path('elf-data.json').read_text())
exports={}
for f in Path('.').glob('lib*.map.txt'):
    pkg=f.name[:-8]+'.so'
    for l in f.read_text().splitlines():
        name=re.match(r'^([\w.]+) \{',l)
        if name: ver=name[1]
        sym=re.match(r'^\s+([a-zA-Z_\d]+);\s*(#.*)?$',l)
        if sym:
            tags=(sym[2] or '').split()
            arch=set(('arm','arm64','mips','mips64','x86','x86_64')) & set(tags)
            if arch and 'arm64' not in arch: continue
            exports.setdefault((pkg,sym[1]),[]).append((ver,tags))
for libname,obj in obs.items():
    for sym in obj['exports']:
        exports.setdefault((libname,sym),[]).append(('-',[]))
lines=['iDroid-58d0b3e.apk + vktest arm64-v8a   |   ELF64 AArch64','Compared ELF dynamic imports with AOSP android-10.0.0_r1 arm64 symbol maps and bundled GPU exports.','Missing GLOBAL blocks stock API 29 loading. An unresolved WEAK symbol alone need not block loading.','']
for name,obj in obs.items():
    miss=[]; vndk=[]
    for l,v,b,sym in obj['imports']:
        opts=[(lib,ver,tags) for lib in obj['needed'] if l in ('-',lib) for ver,tags in exports.get((lib,sym),[]) if v in ('-',ver)]
        if not opts: miss.append(f'  {b} missing: {sym}@{v} ({l})')
        elif 'vndk' in opts[0][2]: vndk.append(f'  {b} {sym} present in {opts[0][0]} map but marked VNDK, verify on target.')
    g=sum(x[2]=='GLOBAL' for x in obj['imports'])
    lines.extend([f"{name}  imports: {g} GLOBAL, {len(obj['imports'])-g} WEAK", '  NEEDED: '+', '.join(obj['needed']), *(miss or ['  No missing direct imports detected.']), *vndk, ''])
lines+=['LIBC_R was added in Android 11 (API 30). See https://android.googlesource.com/platform/bionic/+/android-11.0.0_r1/libc/libc.map.txt#1483', 'PanVK exports HMI, vk_icdGetInstanceProcAddr, vk_icdGetPhysicalDeviceProcAddr and vk_icdNegotiateLoaderICDInterfaceVersion.', 'Scope: static import names and symbol versions only. No dlopen, device, GPU or rendering tests. See elf-data.json for full dynamic symbols and SHA256.']
print('\n'.join(lines))
Path('elf-summary.txt').write_text('\n'.join(lines)+'\n',encoding='utf8')
