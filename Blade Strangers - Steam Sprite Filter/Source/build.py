"""Builds ..\\Filter\\winmm.dll. Needs Python with the ziglang and pefile packages.
Usage: python build.py [source.c output.dll]"""
import os, subprocess, sys, pefile

here = os.path.dirname(os.path.abspath(__file__))
os.chdir(here)

# Shader files become string constants inside the DLL.
with open("shaders.h", "w", newline="\n") as out:
    for name, file in (("SMAA", "SMAA-Sprite.glsl"), ("VERT", "Sprite.vert"), ("COLOR", "Color.frag"), ("FSR", "SpriteFSR.frag")):
        out.write(f"static const char {name}[]=\n")
        for line in open(file, encoding="ascii", errors="ignore").read().splitlines():
            out.write('"' + line.replace("\\", "\\\\").replace('"', '\\"').replace("?", "\\?") + '\\n"\n')
        out.write(";\n")

# Every export of the Windows winmm.dll is passed through by a small jump.
system = pefile.PE(os.path.join(os.environ["SystemRoot"], "SysWOW64", "winmm.dll"))
exports = system.DIRECTORY_ENTRY_EXPORT.symbols
with open("proxy.h", "w", newline="\n") as h, open("winmm.def", "w", newline="\n") as d:
    d.write("LIBRARY winmm\nEXPORTS\n")
    h.write(f"#define EXPORTS {len(exports)}\nvoid *forward[EXPORTS];\nstatic const char *const exportName[EXPORTS]={{\n")
    for i, e in enumerate(exports):
        h.write(f' "{e.name.decode()}",\n' if e.name else f" (const char*){e.ordinal},\n")
        d.write(f" {e.name.decode()}=pass{i}\n" if e.name else f" ordinal{e.ordinal}=pass{i} @{e.ordinal} NONAME\n")
    h.write("};\n__asm__(\".text\\n\"\n")
    for i in range(len(exports)):
        h.write(f'".globl _pass{i}\\n_pass{i}: jmp *_forward+{4 * i}\\n"\n')
    h.write(");\n")

source, output = sys.argv[1:3] if len(sys.argv) > 2 else ("filter.c", r"..\Filter\winmm.dll")
r = subprocess.run([sys.executable, "-m", "ziglang", "cc", "-target", "x86-windows-gnu", "-O2", "-w", "-fno-strict-aliasing",
                    "-fno-sanitize=undefined", "-shared", "-s", "-I", here, source, "winmm.def", "-o", output, "-lopengl32", "-lgdi32"],
                   capture_output=True, text=True)
print("\n".join(l for l in r.stderr.splitlines() if "error" in l)[:3000])
print("build", "ok" if r.returncode == 0 else "FAILED")
stem = os.path.join(os.path.dirname(output), os.path.splitext(os.path.basename(source))[0])
for leftover in (stem + ".lib", stem + ".pdb", "shaders.h", "proxy.h", "winmm.def"):
    if os.path.exists(leftover):
        os.remove(leftover)
sys.exit(r.returncode)
