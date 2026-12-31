"""Build a Switch-only copy of Mesa with GM20B compressed texture formats."""
from pathlib import Path
import json,subprocess as sp,sys,shutil,shlex
build=Path(sys.argv[1]).resolve()
out=Path(sys.argv[2]).resolve()
lib=out/'lib'
lib.mkdir(exist_ok=True,parents=True)
entry=next(j for j in json.loads((build/'compile_commands.json').read_text()) if j['file'].endswith('/nvc0_screen.c'))
import ctypes as ct
n=ct.c_int()
parse=ct.windll.shell32.CommandLineToArgvW
parse.restype=ct.POINTER(ct.c_wchar_p)
argv=parse(entry['command'],ct.byref(n))
cmd=argv[:n.value]
source=(build/entry['file']).resolve()
text=source.read_text()
check='nouveau_screen(pscreen)->device->chipset != 0x12b &&'
assert text.count(check)==1
new=out/source.name
new.write_text(text.replace(check,check+'\n       /* Switch libdrm reports NV120 for Tegra GM20B. */\n       nouveau_screen(pscreen)->device->chipset != 0x120 &&'))
obj=out/'nvc0_nvc0_screen.c.o'
args=cmd[:cmd.index('-MD')]+['-I'+str(source.parent),'-o',str(obj),'-c',str(new)]
sp.run(args,cwd=build,check=True)
for a in (Path(__file__).resolve().parents[1]/'third_party/mesa-nx/lib').glob('*.a'):
 shutil.copyfile(a,lib/a.name)
sp.run([str(Path(cmd[0]).with_name('aarch64-none-elf-ar.exe')),'rs',str(lib/'libEGL.a'),str(obj)],check=True)
