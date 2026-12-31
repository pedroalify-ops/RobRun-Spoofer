"""Build RobRunSpoofer (console core + WPF front-end).

Core   : MSVC cl/link + SDK 10.0.19041 headers/libs + WDK resource (llvm-rc or rc.exe).
GUI    : in-box .NET Framework 4.x csc.exe (WPF).
Both artifact names stay RobRunSpooferCore.exe + RobRunSpoofer.exe so the
front-end can launch the core next to it.

Overrides (optional):
  XYZ_VC       MSVC toolchain root (folder containing bin/HostX64/x64/cl.exe)
  XYZ_SDK_INC  Windows SDK include root (folder with um/shared/ucrt)
  XYZ_SDK_LIB  Windows SDK lib root (folder with um/x64 and ucrt/x64)
  XYZ_RC       rc.exe or llvm-rc.exe
  CSC_EXE      csc.exe (defaults to the in-box .NET Framework 4.x one)
"""
import glob
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "src", "spoofer_loader")
GUI_CS = sorted(glob.glob(os.path.join(ROOT, "src", "gui_cs", "RobRunSpoofer*.cs")))
BUILD = os.path.join(SRC, "build")
DEST = os.path.join(ROOT, "bin", "RobRunSpoofer")
CSC = os.environ.get("CSC_EXE") or r"C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
WPF = os.path.join(os.path.dirname(CSC), "WPF")
SDK_FALLBACK = os.path.join(os.environ.get("LOCALAPPDATA", ""), "sdk_nuget")


def find_vc():
    if os.environ.get("XYZ_VC"):
        return os.environ["XYZ_VC"]
    pats = [
        r"D:\msbuild\VC\Tools\MSVC\14.29.30133",
        r"D:\msbuild\VC\Tools\MSVC\14.52.37025",
        r"C:\Program Files (x86)\Microsoft Visual Studio\2022\*\VC\Tools\MSVC\*",
        r"C:\Program Files\Microsoft Visual Studio\2022\*\VC\Tools\MSVC\*",
        r"C:\Program Files (x86)\Microsoft Visual Studio\2019\*\VC\Tools\MSVC\*",
    ]
    found = []
    for p in pats:
        for cand in glob.glob(p):
            if os.path.exists(os.path.join(cand, r"bin\HostX64\x64\cl.exe")):
                found.append(cand)
    if found:
                                                                      
        found.sort(key=lambda s: ("14.29" not in s, s))
        return found[0]
    raise SystemExit("MSVC cl.exe not found (set XYZ_VC)")


def find_sdk():
    inc = os.environ.get("XYZ_SDK_INC")
    lib = os.environ.get("XYZ_SDK_LIB")
    cands = []
    if inc and lib:
        cands.append((inc, lib))
    cands.append((os.path.join(SDK_FALLBACK, "inc"), os.path.join(SDK_FALLBACK, "x64")))
    k = r"C:\Program Files (x86)\Windows Kits\10"
    for ver in ("10.0.19041.0", "10.0.22621.0", "10.0.26100.0"):
        cands.append((os.path.join(k, "Include", ver), os.path.join(k, "Lib", ver)))
    for i, l in cands:
        if os.path.exists(os.path.join(i, "um", "windows.h")) and \
           os.path.exists(os.path.join(i, "ucrt", "stdio.h")) and \
           os.path.exists(os.path.join(l, "um", "x64", "kernel32.lib")) and \
           os.path.exists(os.path.join(l, "ucrt", "x64", "libucrt.lib")):
            return i, l
    raise SystemExit("Windows SDK headers/libs not found (set XYZ_SDK_INC/XYZ_SDK_LIB); "
                     "expected seed at %s" % os.path.join(SDK_FALLBACK, "inc"))


def find_rc():
    if os.environ.get("XYZ_RC"):
        return os.environ["XYZ_RC"]
    for p in (r"D:\cs private\.tools\LLVM-22.1.8\bin\llvm-rc.exe",
              r"C:\Program Files (x86)\Windows Kits\10\bin\10.0.19041.0\x64\rc.exe",
              r"C:\Program Files (x86)\Windows Kits\10\bin\x64\rc.exe"):
        if os.path.exists(p):
            return p
    for name in ("llvm-rc.exe", "rc.exe"):
        p = shutil.which(name)
        if p:
            return p
    raise SystemExit("rc not found (set XYZ_RC)")


if not os.path.exists(CSC):
    raise SystemExit("csc not found: %s (set CSC_EXE)" % CSC)
os.makedirs(BUILD, exist_ok=True)
GUI_ONLY = "--gui-only" in sys.argv


def run(args, cwd=SRC):
    print("  >", " ".join(args[:8]), "...")
    r = subprocess.run(args, cwd=cwd)
    if r.returncode != 0:
        raise SystemExit("command failed rc=%d" % r.returncode)


                                                                        
core_exe = os.path.join(BUILD, "RobRunSpooferCore.exe")
if GUI_ONLY:
    if not os.path.exists(core_exe):
        raise SystemExit("--gui-only: %s missing" % core_exe)
    print("  (skipping core build, reusing %s)" % core_exe)
else:
    VC = find_vc()
    SDK_INC, SDK_LIB = find_sdk()
    RC = find_rc()
    CL = os.path.join(VC, r"bin\HostX64\x64\cl.exe")
    LINK = os.path.join(VC, r"bin\HostX64\x64\link.exe")
    VC_INC = os.path.join(VC, "include")
    VC_LIB = os.path.join(VC, "lib", "x64")
    out_dir = os.path.join(BUILD, "obj")
    os.makedirs(out_dir, exist_ok=True)
    res = os.path.join(out_dir, "spoofer_loader.res")
    rc_args = [RC, "/nologo", "/fo", res, "/I", os.path.join(SDK_INC, "um"),
               "/I", os.path.join(SDK_INC, "shared"), os.path.join(SRC, "spoofer_loader.rc")]
    if os.path.basename(RC).lower().startswith("llvm-rc"):
        rc_args = [a for a in rc_args if a != "/nologo"]
    run(rc_args)
    srcs = ["main.cpp", "user_spoof.cpp", "trace_clean.cpp", "identity.cpp", "core_main.cpp"]
    flags = [
        "/nologo", "/c", "/W3", "/O2", "/Oi", "/Gy", "/GS", "/MT", "/EHsc",
        "/std:c++17", "/Zc:inline", "/fp:precise", "/Gm-",
        "/DUNICODE", "/D_UNICODE", "/DWINVER=0x0A00", "/D_WIN32_WINNT=0x0A00",
        "/DNTDDI_VERSION=0x0A000008", "/DNOMINMAX",
        "/I" + SRC,
        "/I" + os.path.join(SDK_INC, "ucrt"),
        "/I" + os.path.join(SDK_INC, "shared"),
        "/I" + os.path.join(SDK_INC, "um"),
        "/I" + VC_INC,
        "/Fo" + out_dir + "\\",
        "/Fd" + os.path.join(out_dir, "core.pdb"),
    ]
    run([CL] + flags + [os.path.join(SRC, s) for s in srcs])
    objs = [os.path.join(out_dir, os.path.splitext(s)[0] + ".obj") for s in srcs] + [res]
    run([LINK, "/nologo", "/SUBSYSTEM:CONSOLE", "/OPT:REF", "/OPT:ICF",
         "/DYNAMICBASE", "/NXCOMPAT",
         "/LIBPATH:" + os.path.join(SDK_LIB, "ucrt", "x64"),
         "/LIBPATH:" + os.path.join(SDK_LIB, "um", "x64"),
         "/LIBPATH:" + VC_LIB,
         "/OUT:" + core_exe,
         "/PDB:" + os.path.join(out_dir, "core-link.pdb")] + objs +
        ["advapi32.lib", "shell32.lib", "user32.lib", "ole32.lib", "kernel32.lib",
         "iphlpapi.lib", "winhttp.lib"])

                                                                         
gui_exe = os.path.join(BUILD, "RobRunSpoofer.exe")
cs_flags = [
    "/nologo", "/target:winexe", "/optimize+", "/codepage:65001",
    "/out:" + gui_exe,
    "/r:" + os.path.join(WPF, "PresentationFramework.dll"),
    "/r:" + os.path.join(WPF, "PresentationCore.dll"),
    "/r:" + os.path.join(WPF, "WindowsBase.dll"),
    "/r:" + os.path.join(os.path.dirname(CSC), "System.Xaml.dll"),
    "/r:" + os.path.join(os.path.dirname(CSC), "System.Core.dll"),
]
run([CSC] + cs_flags + GUI_CS, cwd=BUILD)

os.makedirs(DEST, exist_ok=True)
for src, name in ((core_exe, "RobRunSpooferCore.exe"), (gui_exe, "RobRunSpoofer.exe")):
    target = os.path.join(DEST, name)
    shutil.copy2(src, target)
    print("published:", target, "(%d bytes)" % os.path.getsize(target))
