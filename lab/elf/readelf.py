import struct,io,zipfile,pathlib,collections,hashlib,re,json
from pathlib import Path

def process(buf):
    assert buf[:6] == b'\x7fELF\x02\x01'
    def u(fmt, off):
        return struct.unpack_from('<'+fmt,buf,off)
    e=u('16sHHIQQQIHHHHHH',0)
    assert e[2]==183
    s=[u('IIQQQQIIQQ',e[6]+i*e[11]) for i in range(e[12])]
    def cstr(section,off):
        x=section[4]+off
        return buf[x:buf.index(b'\x00',x)].decode('utf-8')
    sections={cstr(s[e[13]],sh[0]):sh for sh in s}
    def strdyn(off): return cstr(sections['.dynstr'],off)
    def rows(section,fmt):
        sh=sections[section]
        return [u(fmt,x) for x in range(sh[4],sh[4]+sh[5],sh[-1])]
    dep=[];soname=''
    for typ,val in rows('.dynamic','qQ'):
        if typ==1: dep.append(strdyn(val))
        if typ==14: soname=strdyn(val)
    versions={}
    if '.gnu.version_r' in sections:
        sh=sections['.gnu.version_r']
        pos=sh[4]
        while True:
            ver,num,file,aux,nxt=u('HHIII',pos)
            a=pos+aux
            for i in range(num):
                hs,flags,idx,name,nxa=u('IHHII',a)
                versions[idx&32767]=(strdyn(file),strdyn(name))
                a+=nxa
            if nxt==0: break
            pos+=nxt
    imports=[];exports=[]
    for i,(nm,info,other,idx,val,size) in enumerate(rows('.dynsym','IBBHQQ')):
        if not nm: continue
        sym=strdyn(nm)
        v=u('H',sections['.gnu.version'][4]+2*i)[0]&32767 if '.gnu.version' in sections else 1
        lib,vs=versions.get(v,('-','-'))
        binding={0:'LOCAL',1:'GLOBAL',2:'WEAK'}.get(info>>4,str(info>>4))
        if idx==0: imports.append((lib,vs,binding,sym))
        else: exports.append(sym)
    return dict(size=len(buf), sha256=hashlib.sha256(buf).hexdigest(),soname=soname,needed=dep,imports=sorted(imports),exports=sorted(exports))

import argparse
cli=argparse.ArgumentParser()
cli.add_argument('--apk', required=True)
cli.add_argument('--panvk', required=True)
args=cli.parse_args()
with zipfile.ZipFile(args.apk) as z:
    obs={n:process(z.read('lib/arm64-v8a/'+n)) for n in ('libgpuhost.so','libreims_vgpu.so','libreims_vgpu_compile.so')}
p=Path(args.panvk)
obs[p.name]=process(p.read_bytes())
Path('elf-data.json').write_text(json.dumps(obs,indent=2),encoding='utf8')
for name,obj in obs.items():
    print(name,'NEEDED',*obj['needed'],'SONAME',obj['soname'])
    print(collections.Counter((lib,vs,b) for lib,vs,b,sym in obj['imports']))
    print('special', [(sym, v,b) for l,v,b,sym in obj['imports'] if v=='-' or re.search(r'_(R|S|T|U|V|W|[3-9]\d)[._0-9]*$',v)])
