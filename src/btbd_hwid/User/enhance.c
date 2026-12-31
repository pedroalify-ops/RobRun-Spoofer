#include "stdafx.h"
#include <winioctl.h>










 

 

static const WCHAR *kTrackAll[] = {
    L"spoof", L"VesperCleaner", L"AMKSPOOFER.exe", NULL
};
static const WCHAR *kTrackNeedles[] = {
    L"loader", L"publicspoofer", L"spoofniger", L"nyxspoofer",
    L"vesperspoofer", L"kdmapper", L"nyxo", L"cheatengine",
    NULL
};

static WCHAR g_selfExe[MAX_PATH] = { 0 };
static BOOL g_selfExeReady = FALSE;

static BOOL EnsureSelfExe(void) {
    if (!g_selfExeReady) {
        WCHAR buf[MAX_PATH] = { 0 };
        if (GetModuleFileNameW(NULL, buf, sizeof(buf)) && buf[0] != 0) {
            wsprintf(g_selfExe, sizeof(g_selfExe), L"%ws", buf);
            g_selfExeReady = TRUE;
        }
    }
    return g_selfExeReady;
}

 
static BOOL WIContains(LPCWSTR a, LPCWSTR b) {
    if (!a || !b) return FALSE;
    return StrStrW(a, b) != NULL;
}

static BOOL HasTrackNeedle(LPCWSTR name) {
    if (!name) return FALSE;
    if (WIContains(name, L"spoof")) return TRUE;
    for (DWORD i = 0; kTrackAll[i]; ++i) {
        if (WIContains(name, kTrackAll[i])) return TRUE;
    }
    for (DWORD i = 0; kTrackNeedles[i]; ++i) {
        if (WIContains(name, kTrackNeedles[i])) return TRUE;
    }
    if (!g_selfExeReady) EnsureSelfExe();
    if (g_selfExeReady && WIContains(name, g_selfExe)) return TRUE;
    return FALSE;
}

 

static BOOL EdidHeaderValid(const BYTE *b) {
    if (b[0] != 0x00 || b[1] != 0xFF || b[2] != 0xFF || b[3] != 0xFF) return FALSE;
    if (b[4] != 0x00 || b[5] != 0xFF || b[6] != 0x00) return FALSE;
    if (b[7] != 0x00) return FALSE;
    return TRUE;
}

static VOID EdidFixBlockChecksums(BYTE *buf, DWORD size) {
    for (DWORD off = 0; off < size; off += 128) {
        BYTE sum = 0;
        for (DWORD i = 0; i < 127; ++i) sum = (BYTE)(sum + buf[off + i]);
        buf[off + 127] = (BYTE)((BYTE)(0x100 - (sum & 0xFF)));
    }
}

static VOID EdidPatchSerialDescriptors(BYTE *buf, DWORD size) {
     
    static const DWORD offs[4] = { 54, 72, 90, 108 };
    for (DWORD i = 0; i < 4; ++i) {
        DWORD o = offs[i];
        if (size < 128 || o + 18 > size || buf[o + 3] != 0xFF) continue;
        buf[o + 5] = 'S';
        buf[o + 6] = 'N';
        for (DWORD j = 7; j < 18; ++j) buf[o + j] = (BYTE)('0' + (j % 10));
    }
}

BOOL PatchEdidBuffer(BYTE *buf, DWORD size) {
    if (!buf || size < 128 || size % 128) return FALSE;
    if (!EdidHeaderValid(buf)) return FALSE;
    for (DWORD i = 0; i < 4; ++i) buf[12 + i] = (BYTE)(rand() & 0xFF);
    EdidPatchSerialDescriptors(buf, size);
    EdidFixBlockChecksums(buf, size);
    return TRUE;
}

BOOL PatchEdidRegistryValue(HKEY key, LPCWSTR value) {
    BYTE buf[MAX_PATH] = { 0 };
    DWORD size = sizeof(buf);
    if (!GetKeyValue(key, value, (LPBYTE)buf, &size)) {
        printf("PatchEdidRegistryValue: failed to read value %ws\n\n", value);
        return FALSE;
    }
    if (!PatchEdidBuffer(buf, size)) {
        printf("PatchEdidRegistryValue: invalid EDID binary for %ws\n\n", value);
        return FALSE;
    }
    if (ERROR_SUCCESS != RegSetValueEx(key, value, 0, REG_BINARY, buf, size)) {
        printf("PatchEdidRegistryValue: failed to write value %ws\n\n", value);
        return FALSE;
    }
    printf("PatchEdidRegistryValue: %ws patched (%d bytes, checksums fixed)\n", value, (int)size);
    return TRUE;
}

 

typedef struct {
    const WCHAR *vendor;
    const WCHAR *oui;
} OUI_INFO;

static const OUI_INFO g_ouis[] = {
    { L"intel", L"001B21" },
    { L"realtek", L"00E04C" },
    { L"broadcom", L"001018" },
    { L"Atheros", L"00037F" }
};

static BOOL DriverDescIsVirtual(LPCWSTR desc) {
    if (!desc) return FALSE;
    if (WIContains(desc, L"Virtual")) return TRUE;
    if (WIContains(desc, L"Loopback")) return TRUE;
    if (WIContains(desc, L"Tunnel")) return TRUE;
    if (WIContains(desc, L"Kernel Debug")) return TRUE;
    if (WIContains(desc, L"Wi-Fi Direct")) return TRUE;
    if (WIContains(desc, L"Bluetooth")) return TRUE;
    return FALSE;
}

static BYTE OuItoByte(LPCWSTR oui, DWORD i) {
    WCHAR a = oui[2 * i];
    WCHAR b = oui[2 * i + 1];
    return (BYTE)(((a - '0') * 16) + (b - '0'));
}

static VOID FormatMac(const BYTE *b, WCHAR *out, DWORD outSize) {
    DWORD p = 0;
    for (DWORD i = 0; i < 6; ++i) {
        swprintf(out + p, outSize - p, L"%02X", b[i]);
        p += 2;
        if (i < 5) { out[p] = L':'; ++p; }
    }
    out[p] = 0;
}

static VOID SpoofNicSubkey(HKEY key, LPCWSTR subname) {
    DWORD idx = 0;
    WCHAR name[MAX_PATH];
    DWORD len = sizeof(name);
    DWORD total = 0;
    while (RegEnumKeyExW(key, idx, name, &len, &total, NULL, NULL, NULL)) {
        if (len >= sizeof(name) - 1) len = sizeof(name) - 1;
        name[len] = 0;
        if (_wcslen(name) == 4) {
            BOOL allDigits = TRUE;
            for (DWORD i = 0; i < 4; ++i) {
                if (!_iswdigit((int)name[i])) { allDigits = FALSE; break; }
            }
            if (allDigits) {
                WCHAR desc[512] = { 0 };
                HKEY sub = 0;
                if (RegOpenKeyExW(key, name, 0, KEY_READ | KEY_SET_VALUE, &sub) == ERROR_SUCCESS) {
                    DWORD dlen = sizeof(desc);
                    if (RegQueryValueEx(sub, L"DriverDesc", 0, 0, (LPBYTE)desc, &dlen) == ERROR_SUCCESS
                        && !DriverDescIsVirtual(desc)) {
                        LPCWSTR oui = L"000000";
                        for (DWORD i = 0; i < (DWORD)(sizeof(g_ouis) / sizeof(g_ouis[0])); ++i) {
                            if (WIContains(desc, g_ouis[i].vendor)) { oui = g_ouis[i].oui; break; }
                        }
                        BYTE mac[6];
                        for (DWORD i = 0; i < 3; ++i) mac[i] = OuItoByte(oui, i);
                        for (DWORD i = 3; i < 6; ++i) mac[i] = (BYTE)(rand() & 0xFF);
                        WCHAR macstr[18] = { 0 };
                        FormatMac(mac, macstr, sizeof(macstr));
                        DWORD ml = 18;
                        if (ml > 0 && ERROR_SUCCESS == RegSetValueEx(sub, L"NetworkAddress", 0, REG_SZ, (BYTE *)macstr, ml)) {
                            printf("[+] MAC spoof for %s: %s (OUI %s)\n", desc, macstr, oui);
                        } else {
                            printf("[-] MAC spoof failed for %s\n", desc);
                        }
                        RegCloseKey(sub);
                        continue;
                    }
                    RegCloseKey(sub);
                }
            }
        }
        ++idx;
    }
}

VOID EnhanceSpoofMacOui(VOID) {
    HKEY root = RegOpenKeyEx(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4D36E972-E325-11CE-BFC1-08002BE10318}", 0, KEY_READ, &root);
    if (root == NULL) { printf("EnhanceSpoofMacOui: failed to open NIC class\n"); return; }
    DWORD idx = 0;
    WCHAR name[MAX_PATH];
    DWORD len = sizeof(name);
    DWORD total = 0;
    while (RegEnumKeyExW(root, idx, name, &len, &total, NULL, NULL, NULL)) {
        if (len >= sizeof(name) - 1) len = sizeof(name) - 1;
        name[len] = 0;
        if (_wcslen(name) == 4) {
            BOOL allDigits = TRUE;
            for (DWORD i = 0; i < 4; ++i) {
                if (!_iswdigit((int)name[i])) { allDigits = FALSE; break; }
            }
            if (allDigits) {
                SpoofNicSubkey(root, name);
            }
        }
        ++idx;
    }
    RegCloseKey(root);
}

 

static VOID RunCmd(LPCWSTR cmd) {
    WCHAR buf[MAX_PATH * 2];
    swprintf(buf, sizeof(buf), L"cmd /c %s", cmd);
    STARTUPINFOW si = { 0 };
    PROCESS_INFORMATION pi = { 0 };
    si.cb = sizeof(si);
    if (!CreateProcessW(NULL, buf, NULL, NULL, FALSE, CREATE_NO_WINDOW, 0, NULL, &si, &pi)) {
        printf("RunCmd: CreateProcess failed for %s\n", cmd);
        return;
    }
    WaitForSingleObject(pi.hThread, 5000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}

static VOID DeleteSubkeysAtPath(LPCWSTR path) {
    HKEY key = 0;
    if (RegOpenKeyEx(HKEY_LOCAL_MACHINE, path, 0, KEY_READ, &key) != ERROR_SUCCESS) return;
    DWORD idx = 0;
    WCHAR name[MAX_PATH];
    DWORD len = sizeof(name);
    DWORD total = 0;
    while (RegEnumKeyExW(key, idx, name, &len, &total, NULL, NULL, NULL)) {
        if (len >= sizeof(name) - 1) len = sizeof(name) - 1;
        name[len] = 0;
        SHDeleteKey(key, name);
    }
    RegCloseKey(key);
}

 
static VOID ScrubValuesMatching(HKEY key) {
    DWORD idx = 0;
    while (1) {
        WCHAR name[1024];
        DWORD len = sizeof(name);
        BOOL ok = RegEnumValueW(key, idx, name, &len);
        if (!ok) break;
        if (len >= sizeof(name) - 1) len = sizeof(name) - 1;
        name[len] = 0;
        if (HasTrackNeedle(name)) {
            RegDeleteValueW(key, name);
        } else {
            ++idx;
        }
    }
}

static VOID ScrubAppCompatCache(VOID) {
    HKEY key = 0;
    if (RegOpenKeyEx(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\AppCompatCache", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        ScrubValuesMatching(key);
        RegCloseKey(key);
    }
}

static VOID ScrubPrefetch(VOID) {
    WCHAR sysroot[MAX_PATH] = { 0 };
    GetEnvironmentVariableW(L"SystemRoot", sysroot, sizeof(sysroot));
    WCHAR dir[MAX_PATH] = { 0 };
    swprintf(dir, sizeof(dir), L"%ws\\Prefetch", sysroot);
    WCHAR path[MAX_PATH * 2] = { 0 };
    WIN32_FIND_DATA fd;
    WCHAR pat[MAX_PATH] = { 0 };
    swprintf(pat, sizeof(pat), L"%ws\\*.pf", dir);
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] != '.' && HasTrackNeedle(fd.cFileName)) {
            swprintf(path, sizeof(path), L"%ws\\%ws", dir, fd.cFileName);
            ForceDeleteFile(path);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static VOID RotateAmcache(VOID) {
    WCHAR sysroot[MAX_PATH] = { 0 };
    GetEnvironmentVariableW(L"SystemRoot", sysroot, sizeof(sysroot));
    WCHAR path[MAX_PATH] = { 0 };
    swprintf(path, sizeof(path), L"%ws\\AppCompat\\Programs\\Amcache.hve", sysroot);
    if (!PathFileExistsW(path)) return;
    WCHAR bak[MAX_PATH] = { 0 };
    swprintf(bak, sizeof(bak), L"%ws.bak", path);
    if (MoveFileW(path, bak) == 0) {
        printf("RotateAmcache: failed to move Amcache.hve to %s\n", bak);
    }
}

static VOID ScrubBamDam(VOID) {
    const WCHAR *paths[] = {
        L"SYSTEM\\CurrentControlSet\\Services\\bam\\State\\UserSettings",
        L"SYSTEM\\CurrentControlSet\\Services\\bam\\UserSettings",
        L"SYSTEM\\CurrentControlSet\\Services\\dam\\State\\UserSettings",
        NULL
    };
    for (DWORD i = 0; paths[i]; ++i) {
        HKEY key = 0;
        if (RegOpenKeyEx(HKEY_LOCAL_MACHINE, paths[i], 0, KEY_READ, &key) != ERROR_SUCCESS) continue;
        DWORD idx = 0;
        while (1) {
            WCHAR sub[MAX_PATH];
            DWORD len = sizeof(sub);
            DWORD total = 0;
            if (!RegEnumKeyExW(key, idx, sub, &len, &total, NULL, NULL, NULL)) break;
            if (len >= sizeof(sub) - 1) len = sizeof(sub) - 1;
            sub[len] = 0;
            HKEY subkey = 0;
            if (RegOpenKeyExW(key, sub, 0, KEY_READ, &subkey) == ERROR_SUCCESS) {
                ScrubValuesMatching(subkey);
                RegCloseKey(subkey);
            }
            SHDeleteKey(key, sub);
        }
        RegCloseKey(key);
    }
}

static VOID ScrubMuiCache(VOID) {
    HKEY key = 0;
    if (RegOpenKeyEx(HKEY_USERS, L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\Shell\\MuiCache", 0, KEY_READ, &key) != ERROR_SUCCESS) return;
    ScrubValuesMatching(key);
    RegCloseKey(key);
}

static VOID ScrubJumpLists(VOID) {
    WCHAR appdata[MAX_PATH] = { 0 };
    SHGetFolderPath(0, CSIDL_APPDATA, 0, SHGFP_TYPE_DEFAULT, appdata);
    const WCHAR *dirs[] = {
        L"Microsoft\\Windows\\Recent\\AutomaticDestinations",
        L"Microsoft\\Windows\\Recent\\CustomDestinations",
        NULL
    };
    for (DWORD i = 0; dirs[i]; ++i) {
        WCHAR dir[MAX_PATH] = { 0 };
        swprintf(dir, sizeof(dir), L"%ws\\%ws", appdata, dirs[i]);
        WCHAR path[MAX_PATH * 2] = { 0 };
        WCHAR pat[MAX_PATH] = { 0 };
        swprintf(pat, sizeof(pat), L"%ws\\*", dir);
        WIN32_FIND_DATA fd;
        HANDLE h = FindFirstFileW(pat, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            swprintf(path, sizeof(path), L"%ws\\%ws", dir, fd.cFileName);
            ForceDeleteFile(path);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
}

static VOID ScrubDefenderHistory(VOID) {
    WCHAR programdata[MAX_PATH] = { 0 };
    SHGetFolderPath(0, CSIDL_PROGRAMDATA, 0, SHGFP_TYPE_DEFAULT, programdata);
    const WCHAR *dirs[] = {
        L"Microsoft\\Windows Defender\\Scans\\History\\Service\\DetectionHistory",
        L"Microsoft\\Windows Defender\\Scans\\History\\Store",
        NULL
    };
    for (DWORD i = 0; dirs[i]; ++i) {
        WCHAR dir[MAX_PATH] = { 0 };
        swprintf(dir, sizeof(dir), L"%ws\\%ws", programdata, dirs[i]);
        ForceDeleteFile(dir);
    }
}

static VOID EnhanceCleanForensics(VOID) {
    printf("EnhanceCleanForensics: running\n");
    ScrubAppCompatCache();
    ScrubBamDam();
    ScrubMuiCache();
    ScrubPrefetch();
    RotateAmcache();
    ScrubJumpLists();
    ScrubDefenderHistory();
}

 

static VOID FlushDnsApi(void) {
    HMODULE h = LoadLibraryW(L"dnsapi.dll");
    if (!h) return;
    typedef void (WINAPI *FN)();
    FN f = (FN)GetProcAddress(h, "DnsFlushResolverCache");
    if (f) f();
    FreeLibrary(h);
}

static VOID WipeNetworkList(VOID) {
    DeleteSubkeysAtPath(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\NetworkList\\Signatures\\Unmanaged");
    DeleteSubkeysAtPath(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\NetworkList\\Signatures\\Managed");
    DeleteSubkeysAtPath(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\NetworkList\\Nla\\Cache\\Intranet");
}

static VOID EnhanceWipeNetwork(VOID) {
    printf("EnhanceWipeNetwork: running\n");
    WipeNetworkList();
    FlushDnsApi();
    RunCmd(L"ipconfig /flushdns");
    RunCmd(L"arp -d *");
    RunCmd(L"nbtstat -R");
    HKEY key = 0;
    if (RegOpenKeyEx(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters", 0, KEY_READ | KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
        DWORD data = 30;
        RegSetValueEx(key, L"TcpTimedWaitDelay", 0, REG_DWORD, (BYTE *)&data, sizeof(data));
        RegCloseKey(key);
    }
}

 

static VOID DelPathsInList(const WCHAR *paths[]) {
    for (DWORD i = 0; paths[i]; ++i) {
        WCHAR expanded[MAX_PATH * 2] = { 0 };
        ExpandEnvironmentStringsW(paths[i], expanded, sizeof(expanded));
        ForceDeleteFile(expanded);
    }
}

static VOID RemoveGameRegistryKeys(VOID) {
    SHDeleteKey(HKEY_USERS, L"Software\\Facepunch Studios LTD\\Rust");
    SHDeleteKey(HKEY_USERS, L"Software\\Epic Games");
}

static VOID RemoveSteamUserdata(VOID) {
    WCHAR steampath[MAX_PATH] = { 0 };
    HKEY key = 0;
    if (RegOpenKeyEx(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        WCHAR val[MAX_PATH];
        DWORD vlen = sizeof(val);
        if (RegQueryValueEx(key, L"InstallPath", 0, 0, (LPBYTE)val, &vlen) == ERROR_SUCCESS) {
            wsprintf(steampath, sizeof(steampath), L"%ws", val);
        }
        RegCloseKey(key);
    }
    WCHAR ud[MAX_PATH] = { 0 };
    DWORD idx = 0;
    while (steampath[idx] && steampath[idx] != '\\') idx++;
    if (idx == 0) return;
    WCHAR userdata[MAX_PATH];
    swprintf(userdata, sizeof(userdata), L"%.*s\\userdata", (int)idx, steampath);
    WCHAR udir[MAX_PATH];
    WCHAR pat[MAX_PATH] = { 0 };
    swprintf(pat, sizeof(pat), L"%ws\\*", userdata);
    WIN32_FIND_DATA fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        swprintf(udir, sizeof(udir), L"%ws\\%ws", userdata, fd.cFileName);
        ForceDeleteFile(udir);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static VOID EnhanceWipeEacAndGameTraces(VOID) {
    printf("EnhanceWipeEacAndGameTraces: running\n");
    const WCHAR *paths[] = {
        L"C:\\ProgramData\\EasyAntiCheat",
        L"%LOCALAPPDATA%\\EasyAntiCheat",
        L"C:\\ProgramData\\EasyAntiCheat_EOS",
        L"%LOCALAPPDATA%\\EasyAntiCheat_EOS",
        L"%APPDATA%\\EasyAntiCheat",
        L"%SystemRoot%\\System32\\drivers\\EasyAntiCheat.sys",
        L"%SystemRoot%\\System32\\drivers\\EasyAntiCheat_EOS.sys",
        L"%SystemRoot%\\AppCompat\\Programs\\RecentFileCache.bcf",
        L"%USERPROFILE%\\AppData\\LocalLow\\Facepunch Studios LTD\\Rust",
        L"%LOCALAPPDATA%\\EpicGamesLauncher",
        NULL
    };
    DelPathsInList(paths);
    RemoveGameRegistryKeys();
    RemoveSteamUserdata();
}

 

static VOID RemoveWifiDirect(VOID) {
    HKEY root = RegOpenKeyEx(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4D36E972-E325-11CE-BFC1-08002BE10318}", 0, KEY_READ, &root);
    if (root == NULL) return;
    DWORD idx = 0;
    WCHAR name[MAX_PATH];
    DWORD len = sizeof(name);
    DWORD total = 0;
    while (RegEnumKeyExW(root, idx, name, &len, &total, NULL, NULL, NULL)) {
        if (len >= sizeof(name) - 1) len = sizeof(name) - 1;
        name[len] = 0;
        HKEY sub = 0;
        if (RegOpenKeyExW(root, name, 0, KEY_READ, &sub) == ERROR_SUCCESS) {
            WCHAR desc[512] = { 0 };
            DWORD dlen = sizeof(desc);
            if (RegQueryValueEx(sub, L"DriverDesc", 0, 0, (LPBYTE)desc, &dlen) == ERROR_SUCCESS
                && WIContains(desc, L"Wi-Fi Direct Virtual")) {
                SHDeleteKey(root, name);
            }
            RegCloseKey(sub);
        }
        ++idx;
    }
    RegCloseKey(root);
    RunCmd(L"pnputil /remove-device \"ROOT\\VWIFIMP\\*\"");
}

 

static DWORD ReadSeedFile(void) {
    WCHAR programdata[MAX_PATH] = { 0 };
    if (!GetEnvironmentVariableW(L"ProgramData", programdata, sizeof(programdata))) return 0;
    WCHAR full[MAX_PATH];
    swprintf(full, sizeof(full), L"%ws\\HwidProfile.dat", programdata);
    BYTE buf[8];
    HANDLE h = CreateFileW(full, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD got = 0;
    if (!ReadFile(h, buf, sizeof(buf), &got, NULL) || got != sizeof(buf)) {
        CloseHandle(h);
        return 0;
    }
    CloseHandle(h);
    if (buf[0] != 0x75 || buf[1] != 0x50 || buf[2] != 0x4C || buf[3] != 0x46) return 0;
    DWORD seed = (DWORD)buf[4] | ((DWORD)buf[5] << 8) | ((DWORD)buf[6] << 16) | ((DWORD)buf[7] << 24);
    if (!seed) return 0;
    return seed;
}

static VOID WriteSeedFile(DWORD seed) {
    WCHAR programdata[MAX_PATH] = { 0 };
    if (!GetEnvironmentVariableW(L"ProgramData", programdata, sizeof(programdata))) return;
    WCHAR full[MAX_PATH];
    swprintf(full, sizeof(full), L"%ws\\HwidProfile.dat", programdata);
    BYTE buf[8];
    DWORD magic = 0x464C5075;
    memcpy(buf, &magic, 4);
    memcpy(buf + 4, &seed, 4);
    HANDLE h = CreateFileW(full, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(h, buf, sizeof(buf), &written, NULL);
    CloseHandle(h);
}

DWORD EnhanceLoadSeed(BOOL rotate) {
    (void)rotate;
    DWORD seed = ReadSeedFile();
    if (!seed) {
        seed = (DWORD)rand() | ((DWORD)rand() << 16);
        if (!seed) seed = 0x424242;
        WriteSeedFile(seed);
    }
    printf("EnhanceLoadSeed: identity seed %08X\n", seed);
    return seed;
}

 

static BOOL WalkEdidForKey(HKEY key) {
    DWORD idx = 0;
    WCHAR name[MAX_PATH];
    DWORD len = sizeof(name);
    DWORD total = 0;
    while (RegEnumKeyExW(key, idx, name, &len, &total, NULL, NULL, NULL)) {
        if (len >= sizeof(name) - 1) len = sizeof(name) - 1;
        name[len] = 0;
        if (name[0] != '.') {
            HKEY sub = 0;
            if (RegOpenKeyExW(key, name, 0, KEY_READ, &sub) == ERROR_SUCCESS) {
                DWORD sidx = 0;
                WCHAR sname[MAX_PATH];
                DWORD slen = sizeof(sname);
                DWORD total = 0;
                while (RegEnumKeyExW(sub, sidx, sname, &slen, &total, NULL, NULL, NULL)) {
                    if (slen >= sizeof(sname) - 1) slen = sizeof(sname) - 1;
                    sname[slen] = 0;
                    if (WIContains(sname, L"Device Parameters")) {
                        HKEY dp = 0;
                        if (RegOpenKeyExW(sub, sname, 0, KEY_READ, &dp) == ERROR_SUCCESS) {
                            DWORD vidx = 0;
                            WCHAR vname[MAX_PATH];
                            DWORD vlen = sizeof(vname);
                            DWORD total = 0;
                            while (RegEnumValueEx(dp, vidx, vname, &vlen, &total, NULL, NULL, NULL)) {
                                if (vlen >= sizeof(vname) - 1) vlen = sizeof(vname) - 1;
                                vname[vlen] = 0;
                                if (WIContains(vname, L"EDID")) {
                                    PatchEdidRegistryValue(dp, vname);
                                } else {
                                    ++vidx;
                                }
                            }
                        }
                    }
                    ++sidx;
                }
                RegCloseKey(sub);
            }
        }
        ++idx;
    }
    return TRUE;
}

VOID EnhancePatchEdidRegistry(VOID) {
    HKEY root = RegOpenKeyEx(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Enum\\DISPLAY", 0, KEY_READ, &root);
    if (root == NULL) {
        printf("EnhancePatchEdidRegistry: failed to open DISPLAY key\n");
        return;
    }
    WalkEdidForKey(root);
    RegCloseKey(root);
}

VOID EnhanceRunAll(VOID) {
    EnhancePatchEdidRegistry();
    EnhanceSpoofMacOui();
    EnhanceCleanForensics();
    EnhanceWipeNetwork();
    EnhanceWipeEacAndGameTraces();
    RemoveWifiDirect();
}
