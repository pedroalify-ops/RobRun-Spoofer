"""
Build all HWID spoofer targets (x64) with MSVC 14.44 + WDK 10.0.19041 (extracted locally)
+ Windows SDK 10.0.19041.0.

Layout:
  hwid_builds/
    src/<project>/            <- source repos
    toolchain/wdk_19041/      <- extracted WDK 10.1.19041.685 (km headers/libs, WDF, binaries, VSIX)
    bin/<project>/            <- final artifacts
    scripts/build_all.py      <- this file

Usage:
  python build_all.py            # build everything
  python build_all.py btbd       # only btbd_hwid (Kernel.sys + User.exe)
  python build_all.py mutante    # only mutante.sys
  python build_all.py easy       # only EASY-HWID-SPOOFER (kernel + GUI)
"""
import glob
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC_ROOT = os.path.join(ROOT, "src")
BIN_ROOT = os.path.join(ROOT, "bin")
TOOLCHAIN = os.path.join(ROOT, "toolchain", "wdk_19041")

SDK_ROOT = r"C:\Program Files (x86)\Windows Kits\10"
SDK_VER = "10.0.19041.0"
SDK_INC = os.path.join(SDK_ROOT, "Include", SDK_VER)
SDK_LIB = os.path.join(SDK_ROOT, "Lib", SDK_VER)
SDK_RC = os.path.join(SDK_ROOT, "bin", SDK_VER, "x64", "rc.exe")

WDK_INC = os.path.join(TOOLCHAIN, "headers", "Windows Kits", "10", "Include", SDK_VER)
WDK_LIB = os.path.join(TOOLCHAIN, "headers", "Windows Kits", "10", "Lib", SDK_VER, "km", "x64")


def find_msvc():
    patterns = [
        r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\*\bin\Hostx64\x64\cl.exe",
        r"C:\Program Files\Microsoft Visual Studio\2022\*\VC\Tools\MSVC\*\bin\Hostx64\x64\cl.exe",
        r"C:\Program Files (x86)\Microsoft Visual Studio\2022\*\VC\Tools\MSVC\*\bin\Hostx64\x64\cl.exe",
    ]
    found = []
    for p in patterns:
        found += glob.glob(p)
    if not found:
        raise SystemExit("cl.exe not found (install VS Build Tools C++ workload)")
    found.sort()
    cl = found[-1]
    vc_root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(cl))))
    return vc_root


VC = find_msvc()
CL = os.path.join(VC, r"bin\Hostx64\x64\cl.exe")
LINK = os.path.join(VC, r"bin\Hostx64\x64\link.exe")
VC_INC = os.path.join(VC, "include")
VC_LIB = os.path.join(VC, r"lib\x64")


def check_env():
    needed = [CL, LINK, SDK_RC,
              os.path.join(WDK_INC, "km", "ntifs.h"),
              os.path.join(WDK_LIB, "ntoskrnl.lib"),
              os.path.join(SDK_INC, "um", "windows.h")]
    missing = [p for p in needed if not os.path.exists(p)]
    if missing:
        raise SystemExit("Missing toolchain files:\n  " + "\n  ".join(missing))


def run(args):
    print("  >", " ".join('"%s"' % a if " " in a else a for a in args[:6]), "...")
    r = subprocess.run(args)
    if r.returncode != 0:
        raise SystemExit("command failed with rc=%d" % r.returncode)


                                                                                     

def kernel_common_inc():
    return [
        os.path.join(WDK_INC, "km"),
        os.path.join(WDK_INC, r"km\crt"),
        os.path.join(WDK_INC, "shared"),
        os.path.join(WDK_INC, "um"),
        os.path.join(SDK_INC, "shared"),
        os.path.join(SDK_INC, "um"),
        VC_INC,
    ]


KERNEL_DEFINES = [
    "_AMD64_", "AMD64", "_WIN64", "WIN64",
    "WINVER=0x0A00", "_WIN32_WINNT=0x0A00", "NTDDI_VERSION=0x0A000008",
    "POOL_NX_OPTIN=1", "_CRT_SECURE_NO_WARNINGS",
]


def build_kernel(src_dir, sources, out_sys, pdb_name, cxx=False):
    """Compile one or more sources as a WDM x64 kernel driver."""
    out = os.path.join(src_dir, "build")
    os.makedirs(out, exist_ok=True)
    flags = ["/nologo", "/c", "/W3", "/O2", "/Oi", "/Gy", "/GS-", "/kernel",
             "/Zc:inline", "/fp:precise", "/Gm-", "/Zl"]
    if cxx:
        flags += ["/GR-", "/std:c++17"]
    flags += ["/D" + d for d in KERNEL_DEFINES]
    flags += ["/I" + i for i in kernel_common_inc()]
    flags += ["/Fd" + os.path.join(out, pdb_name + ".pdb"), "/Fo" + out + "\\"]

    print("== compile", out_sys)
    run([CL] + flags + [os.path.join(src_dir, s) for s in sources])

    objs = [os.path.join(out, os.path.splitext(os.path.basename(s))[0] + ".obj") for s in sources]
    libs = [os.path.join(WDK_LIB, n) for n in
            ("ntoskrnl.lib", "hal.lib", "BufferOverflowK.lib", "libcntpr.lib", "ntstrsafe.lib")]
    lflags = ["/nologo", "/DRIVER", "/SUBSYSTEM:NATIVE", "/ENTRY:DriverEntry",
              "/NODEFAULTLIB", "/NXCOMPAT", "/DYNAMICBASE", "/OPT:REF", "/OPT:ICF",
              "/MERGE:.rdata=.data", "/ALIGN:4096", "/VERSION:10.0",
              "/LIBPATH:" + WDK_LIB, "/LIBPATH:" + VC_LIB,
              "/OUT:" + os.path.join(out, out_sys),
              "/PDB:" + os.path.join(out, pdb_name + "-link.pdb")]
    print("== link", out_sys)
    run([LINK] + lflags + objs + libs)
    return os.path.join(out, out_sys)


def user_common_inc(src_dir):
    return [
        src_dir,
        os.path.join(SDK_INC, "ucrt"),
        os.path.join(SDK_INC, "shared"),
        os.path.join(SDK_INC, "um"),
        VC_INC,
    ]


def build_user(src_dir, sources, out_exe, pdb_name, subsystem="CONSOLE", rc_file=None,
               defines=(), cxx=False, std=None, libs=()):
    out = os.path.join(src_dir, "build")
    os.makedirs(out, exist_ok=True)
    flags = ["/nologo", "/c", "/W3", "/O2", "/Oi", "/Gy", "/GS", "/MT",
             "/Zc:inline", "/fp:precise", "/Gm-"]
    if cxx:
        flags += ["/EHsc"]
    if std:
        flags += ["/std:" + std]
    flags += ["/D" + d for d in defines]
    flags += ["/I" + i for i in user_common_inc(src_dir)]
    flags += ["/Fd" + os.path.join(out, pdb_name + ".pdb"), "/Fo" + out + "\\"]

    extra_objs = []
    if rc_file:
        res = os.path.join(out, pdb_name + ".res")
        print("== compile resource", rc_file)
        run([SDK_RC, "/nologo", "/fo", res, "/I", src_dir,
             "/I", os.path.join(SDK_INC, "um"), "/I", os.path.join(SDK_INC, "shared"),
             "/I", VC_INC, os.path.join(src_dir, rc_file)])
        extra_objs.append(res)

    print("== compile", out_exe)
    run([CL] + flags + [os.path.join(src_dir, s) for s in sources])

    objs = [os.path.join(out, os.path.splitext(os.path.basename(s))[0] + ".obj") for s in sources] + extra_objs
    lflags = ["/nologo", "/SUBSYSTEM:" + subsystem, "/OPT:REF", "/OPT:ICF", "/DYNAMICBASE", "/NXCOMPAT",
              "/LIBPATH:" + os.path.join(SDK_LIB, r"um\x64"),
              "/LIBPATH:" + os.path.join(SDK_LIB, r"ucrt\x64"),
              "/LIBPATH:" + VC_LIB,
              "/OUT:" + os.path.join(out, out_exe),
              "/PDB:" + os.path.join(out, pdb_name + "-link.pdb")]
    print("== link", out_exe)
    run([LINK] + lflags + objs + list(libs))
    return os.path.join(out, out_exe)


def publish(artifact, dest_dir):
    os.makedirs(dest_dir, exist_ok=True)
    target = os.path.join(dest_dir, os.path.basename(artifact))
    shutil.copy2(artifact, target)
    print("  published:", target, "(%d bytes)" % os.path.getsize(target))


                                                                                      

def project_btbd():
    src = os.path.join(SRC_ROOT, "btbd_hwid")
    kdir, udir = os.path.join(src, "Kernel"), os.path.join(src, "User")
    k = build_kernel(kdir, ["main.c", "util.c"], "Kernel.sys", "Kernel")
    u = build_user(udir, ["main.c", "util.c", "enhance.c"], "User.exe", "User",
                   subsystem="CONSOLE",
                   defines=["WINVER=0x0A00", "_WIN32_WINNT=0x0A00",
                            "NTDDI_VERSION=0x0A000008", "_CRT_SECURE_NO_WARNINGS",
                            "UNICODE", "_UNICODE"],
                   libs=["kernel32.lib", "advapi32.lib", "shlwapi.lib", "user32.lib",
                         "shell32.lib", "ole32.lib"])
    dest = os.path.join(BIN_ROOT, "btbd_hwid")
    publish(k, dest)
    publish(u, dest)


def project_mutante():
    src = os.path.join(SRC_ROOT, "mutante", "mutante", "mutante")
    k = build_kernel(src, ["main.cpp", "disks.cpp", "log.cpp", "smbios.cpp", "utils.cpp"],
                     "mutante.sys", "mutante", cxx=True)
    publish(k, os.path.join(BIN_ROOT, "mutante"))


def project_easy():
    src = os.path.join(SRC_ROOT, "easy_hwid_spoofer")
    kdir, gdir = os.path.join(src, "hwid_spoofer_kernel"), os.path.join(src, "hwid_spoofer_gui")
    k = build_kernel(kdir, ["main.cpp"], "hwid_spoofer_kernel.sys", "spoofk", cxx=True)
    g = build_user(gdir, ["main.cpp", "disk.cpp", "serial.cpp"], "hwid_spoofer_gui.exe", "gui",
                   subsystem="WINDOWS", rc_file="hwid_spoofer_gui.rc",
                   defines=["WINVER=0x0A00", "_WIN32_WINNT=0x0A00", "NTDDI_VERSION=0x0A000008",
                            "_CRT_SECURE_NO_WARNINGS", "_MBCS"],
                   cxx=True, std="c++20",
                   libs=["kernel32.lib", "user32.lib", "gdi32.lib", "comctl32.lib", "advapi32.lib",
                         "shell32.lib", "ole32.lib", "comdlg32.lib", "shlwapi.lib", "uuid.lib"])
    dest = os.path.join(BIN_ROOT, "easy_hwid_spoofer")
    publish(k, dest)
    publish(g, dest)


PROJECTS = {"btbd": project_btbd, "mutante": project_mutante, "easy": project_easy}


def main():
    check_env()
    print("MSVC:", VC)
    print("WDK :", WDK_INC)
    which = sys.argv[1:] or list(PROJECTS)
    for name in which:
        if name not in PROJECTS:
            raise SystemExit("unknown project %r (choose from %s)" % (name, ", ".join(PROJECTS)))
        print("\n########", name)
        PROJECTS[name]()
    print("\nDone.")


if __name__ == "__main__":
    main()
