"""Compare the linked Switch import tables to the staged ARM64 libraries."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import sys
import struct
import shutil

def tool(name):
    return shutil.which('aarch64-none-elf-'+name) or 'C:/devkitPro/devkitA64/bin/aarch64-none-elf-'+name+'.exe'

def inventory(elf, libs):
    tables={'dynlib_functions','firebase_extra_functions','nx_android_compat_functions','unity_dynlib_functions'}
    symbols=subprocess.check_output([tool('nm'),'-S',elf],text=True)
    with TemporaryDirectory() as tmp:
        raw=Path(tmp)/'loader.bin'
        subprocess.run([tool('objcopy'),'-O','binary',elf,raw],check=True)
        image=raw.read_bytes()
    names=set()
    for line in symbols.splitlines():
        fields=line.split()
        if len(fields)!=4 or fields[-1] not in tables:continue
        tables.remove(fields[-1])
        start,size=[int(x,16) for x in fields[:2]]
        for pos in range(start,start+size,16):
            key,fn=struct.unpack_from('<QQ',image,pos)
            if fn:names.add(image[key:image.index(b'\0',key)].decode())
    if tables:raise ValueError(tables)
    imports=set()
    for name in ('libmain.so','libunity.so','libil2cpp.so','libFirebaseCppApp-13_17_0.so','libFirebaseCppAnalytics.so','libFirebaseCppAuth.so','libFirebaseCppDatabase.so','libFirebaseCppMessaging.so','libFirebaseCppCrashlytics.so','libenet.so'):
        for line in subprocess.check_output([tool('nm'),'-D',libs/name],text=True).splitlines():
            fields=line.split()
            if len(fields)<2:continue
            symbol=fields[-1].split('@')[0]
            if fields[-2]=='U':imports.add(symbol)
            elif fields[-2] in 'TDBW':names.add(symbol)
    print(len(imports),'required symbols. Missing:',sorted(imports-names))
    return int(bool(imports-names))

if __name__=='__main__':
    sys.exit(inventory(Path(sys.argv[1]),Path(sys.argv[2])))
