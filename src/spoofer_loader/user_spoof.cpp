#include "user_spoof.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>

#include "smbios.hpp"

#include <cstdio>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <string>
#include <vector>

namespace sp_user {
namespace {

std::wstring g_report;
unsigned g_changes = 0;
LogFn g_on_line = nullptr;

void emit(const std::wstring& line) {
    g_report += line;
    g_report += L"\n";
    if (g_on_line) g_on_line(line.c_str());
}

bool random_bytes(void* dst, size_t len) {
    HMODULE adv = GetModuleHandleW(L"advapi32.dll");
    if (!adv) adv = LoadLibraryW(L"advapi32.dll");
    typedef BOOLEAN (WINAPI* PFN_RTLGENRANDOM)(PVOID, ULONG);
    PFN_RTLGENRANDOM gen = adv ? reinterpret_cast<PFN_RTLGENRANDOM>(GetProcAddress(adv, "SystemFunction036")) : nullptr;
    if (gen && gen(dst, static_cast<ULONG>(len))) return true;
    uint8_t* out = static_cast<uint8_t*>(dst);
    uint64_t s = GetTickCount64() ^ (static_cast<uint64_t>(GetCurrentProcessId()) << 32) ^
                 static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&s));
    for (size_t i = 0; i < len; ++i) {
        s = s * 6364136223846793005ull + 1442695040888963407ull;
        out[i] = static_cast<uint8_t>(s >> 33);
    }
    return true;
}

std::wstring lower(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

bool contains_ci(const std::wstring& hay, const wchar_t* needle) {
    return lower(hay).find(lower(needle)) != std::wstring::npos;
}

std::wstring hexw(unsigned long long v) {
    wchar_t b[32];
    std::swprintf(b, 32, L"0x%llX", v);
    return b;
}



bool read_value(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD& type, std::vector<uint8_t>& data) {
    data.clear();
    HKEY k = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return false;
    DWORD sz = 0;
    LONG rc = RegQueryValueExW(k, name, nullptr, &type, nullptr, &sz);
    if (rc != ERROR_SUCCESS) { RegCloseKey(k); return false; }
    data.resize(sz + 4, 0);
    DWORD got = static_cast<DWORD>(data.size());
    rc = RegQueryValueExW(k, name, nullptr, &type, data.data(), &got);
    RegCloseKey(k);
    if (rc != ERROR_SUCCESS) { data.clear(); return false; }
    data.resize(got);
    return true;
}

bool write_value(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD type, const void* data, DWORD size) {
    HKEY k = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS) return false;
    LONG rc = RegSetValueExW(k, name, 0, type, static_cast<const BYTE*>(data), size);
    RegCloseKey(k);
    return rc == ERROR_SUCCESS;
}

bool delete_value(HKEY root, const wchar_t* subkey, const wchar_t* name) {
    HKEY k = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS) return false;
    LONG rc = RegDeleteValueW(k, name);
    RegCloseKey(k);
    return rc == ERROR_SUCCESS;
}



std::wstring format_guid(const uint8_t g[16], bool braces, bool upper) {
    uint32_t a = (uint32_t(g[0]) << 24) | (uint32_t(g[1]) << 16) | (uint32_t(g[2]) << 8) | g[3];
    uint32_t b = (uint32_t(g[4]) << 8) | g[5];
    uint32_t c = (uint32_t(g[6]) << 8) | g[7];
    uint32_t d = (uint32_t(g[8]) << 8) | g[9];
    uint64_t e = 0;
    for (int i = 10; i < 16; ++i) e = (e << 8) | g[i];
    wchar_t buf[64];
    std::swprintf(buf, 64, L"%08X-%04X-%04X-%04X-%012llX",
                  static_cast<unsigned>(a), static_cast<unsigned>(b), static_cast<unsigned>(c),
                  static_cast<unsigned>(d), static_cast<unsigned long long>(e));
    std::wstring s = buf;
    if (!upper) for (auto& ch : s) ch = static_cast<wchar_t>(std::towlower(ch));
    if (braces) s = L"{" + s + L"}";
    return s;
}

std::wstring new_guid(bool braces, bool upper) {
    uint8_t g[16];
    random_bytes(g, sizeof(g));
    g[6] = static_cast<uint8_t>((g[6] & 0x0F) | 0x40); 
    g[8] = static_cast<uint8_t>((g[8] & 0x3F) | 0x80); 
    return format_guid(g, braces, upper);
}

bool parse_guid_text(const std::wstring& in, bool& braces, bool& upper) {
    std::wstring s = in;
    while (!s.empty() && (s.back() == L'\0' || s.back() == L'\r' || s.back() == L'\n')) s.pop_back();
    if (s.size() < 36) return false;
    braces = (s.front() == L'{' && s.back() == L'}');
    std::wstring inner = braces ? s.substr(1, s.size() - 2) : s;
    if (inner.size() != 36) return false;
    static const int hyphen[4] = { 8, 13, 18, 23 };
    for (int i = 0; i < 36; ++i) {
        wchar_t ch = inner[i];
        bool shouldHyphen = (i == hyphen[0] || i == hyphen[1] || i == hyphen[2] || i == hyphen[3]);
        if (shouldHyphen) {
            if (ch != L'-') return false;
        } else if (!std::iswxdigit(ch)) {
            return false;
        }
    }
    upper = true;
    for (wchar_t ch : inner) {
        if (ch >= L'a' && ch <= L'f') { upper = false; break; }
        if (ch >= L'A' && ch <= L'F') { upper = true; break; }
    }
    return true;
}

std::wstring rotate_guid_text(const std::wstring& old) {
    bool braces = false, upper = true;
    if (!parse_guid_text(old, braces, upper)) return {};
    return new_guid(braces, upper);
}



bool rot_guid(HKEY root, const wchar_t* subkey, const wchar_t* name, bool optional = true) {
    DWORD type = 0;
    std::vector<uint8_t> data;
    if (!read_value(root, subkey, name, type, data)) {
        if (!optional) emit(L"missing " + std::wstring(name));
        return false;
    }
    if (type != REG_SZ && type != REG_EXPAND_SZ) return false;
    std::wstring old(reinterpret_cast<const wchar_t*>(data.data()), data.size() / sizeof(wchar_t));
    while (!old.empty() && old.back() == L'\0') old.pop_back();
    std::wstring fresh = rotate_guid_text(old);
    if (fresh.empty()) return false;
    if (fresh == old) return false;
    std::vector<wchar_t> buf(fresh.begin(), fresh.end());
    buf.push_back(0);
    if (!write_value(root, subkey, name, type, buf.data(), static_cast<DWORD>(buf.size() * sizeof(wchar_t)))) return false;
    ++g_changes;
    emit(L"guid " + std::wstring(name) + L": " + old + L" -> " + fresh);
    return true;
}

bool rot_multi_guid(HKEY root, const wchar_t* subkey, const wchar_t* name, bool optional = true) {
    DWORD type = 0;
    std::vector<uint8_t> data;
    if (!read_value(root, subkey, name, type, data)) {
        if (!optional) emit(L"missing " + std::wstring(name));
        return false;
    }
    if (type != REG_MULTI_SZ || data.size() < 4) return false;
    const wchar_t* p = reinterpret_cast<const wchar_t*>(data.data());
    size_t total = data.size() / sizeof(wchar_t);
    std::vector<std::wstring> out;
    size_t i = 0;
    unsigned changed = 0;
    while (i < total) {
        size_t start = i;
        while (i < total && p[i] != 0) ++i;
        std::wstring item(p + start, i - start);
        std::wstring rotated = rotate_guid_text(item);
        if (!rotated.empty() && rotated != item) { ++changed; item = rotated; }
        out.push_back(item);
        if (i < total && p[i] == 0) ++i;
        if (i < total && p[i] == 0) break;
    }
    std::vector<wchar_t> flat;
    for (const auto& s : out) {
        flat.insert(flat.end(), s.begin(), s.end());
        flat.push_back(0);
    }
    flat.push_back(0);
    if (!write_value(root, subkey, name, REG_MULTI_SZ, flat.data(), static_cast<DWORD>(flat.size() * sizeof(wchar_t)))) return false;
    if (changed) {
        g_changes += changed;
        emit(L"multi " + std::wstring(name) + L": " + std::to_wstring(changed) + L" guids rotated");
    }
    return changed > 0;
}

bool rot_binary(HKEY root, const wchar_t* subkey, const wchar_t* name, bool optional = true) {
    DWORD type = 0;
    std::vector<uint8_t> data;
    if (!read_value(root, subkey, name, type, data)) {
        if (!optional) emit(L"missing " + std::wstring(name));
        return false;
    }
    if (type != REG_BINARY || data.empty()) return false;
    random_bytes(data.data(), data.size());
    if (!write_value(root, subkey, name, type, data.data(), static_cast<DWORD>(data.size()))) return false;
    ++g_changes;
    emit(L"binary " + std::wstring(name) + L": rotated " + std::to_wstring(data.size()) + L" bytes");
    return true;
}



bool edid_patch(std::vector<uint8_t>& buf) {
    if (buf.size() < 128 || (buf.size() % 128) != 0) return false;
    if (buf[0] != 0x00 || buf[1] != 0xFF || buf[2] != 0xFF || buf[3] != 0xFF ||
        buf[4] != 0xFF || buf[5] != 0xFF || buf[6] != 0xFF || buf[7] != 0x00) return false;
    
    random_bytes(buf.data() + 12, 4);
    static const size_t offs[4] = { 54, 72, 90, 108 };
    static const wchar_t alphabet[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    for (size_t k = 0; k < 4; ++k) {
        size_t o = offs[k];
        if (o + 18 > 128 || buf[o + 3] != 0xFF) continue;
        buf[o + 4] = 0x00;
        for (size_t j = 0; j < 13; ++j) {
            uint8_t r = 0;
            random_bytes(&r, 1);
            buf[o + 5 + j] = static_cast<uint8_t>(alphabet[r % (sizeof(alphabet) / sizeof(alphabet[0]) - 1)]);
        }
    }
    
    for (size_t off = 0; off < buf.size(); off += 128) {
        uint8_t sum = 0;
        for (size_t i = 0; i < 127; ++i) sum = static_cast<uint8_t>(sum + buf[off + i]);
        buf[off + 127] = static_cast<uint8_t>(0x100 - sum);
    }
    return true;
}

unsigned patch_edid_key(HKEY key) {
    unsigned patched = 0;
    DWORD idx = 0;
    for (;;) {
        wchar_t vname[256];
        DWORD vlen = 256;
        LONG rc = RegEnumValueW(key, idx++, vname, &vlen, nullptr, nullptr, nullptr, nullptr);
        if (rc == ERROR_NO_MORE_ITEMS) break;
        if (rc != ERROR_SUCCESS) continue;
        if (!contains_ci(vname, L"EDID")) continue;
        DWORD type = 0;
        std::vector<uint8_t> data;
        DWORD sz = 0;
        if (RegQueryValueExW(key, vname, nullptr, &type, nullptr, &sz) != ERROR_SUCCESS) continue;
        if (type != REG_BINARY || sz < 128 || (sz % 128) != 0) continue;
        data.resize(sz);
        DWORD got = sz;
        if (RegQueryValueExW(key, vname, nullptr, &type, data.data(), &got) != ERROR_SUCCESS) continue;
        data.resize(got);
        if (!edid_patch(data)) continue;
        if (RegSetValueExW(key, vname, 0, REG_BINARY, data.data(), got) != ERROR_SUCCESS) continue;
        ++patched;
        emit(L"edid " + std::wstring(vname) + L": patched " + std::to_wstring(got) + L" bytes");
    }
    return patched;
}

void walk_edid(HKEY key, int depth, unsigned& patched) {
    if (depth > 8) return;
    DWORD idx = 0;
    for (;;) {
        wchar_t name[256];
        DWORD nlen = 256;
        LONG rc = RegEnumKeyExW(key, idx++, name, &nlen, nullptr, nullptr, nullptr, nullptr);
        if (rc == ERROR_NO_MORE_ITEMS) break;
        if (rc != ERROR_SUCCESS) continue;
        HKEY sub = nullptr;
        if (RegOpenKeyExW(key, name, 0, KEY_READ | KEY_SET_VALUE, &sub) != ERROR_SUCCESS) {
            if (RegOpenKeyExW(key, name, 0, KEY_READ, &sub) != ERROR_SUCCESS) continue;
        }
        if (contains_ci(name, L"Device Parameters")) {
            patched += patch_edid_key(sub);
        }
        walk_edid(sub, depth + 1, patched);
        RegCloseKey(sub);
    }
}



bool nic_desc_virtual(const std::wstring& desc) {
    static const wchar_t* blocked[] = {
        L"virtual", L"loopback", L"tunnel", L"kernel debug", L"wi-fi direct",
        L"bluetooth", L"wan miniport", L"hyper-v", L"tap-", L"wireguard",
        L"openvpn", L"zerotier", L"tailscale", L"hamachi", L"pseudo", L"vpn",
    };
    for (const wchar_t* b : blocked) if (contains_ci(desc, b)) return true;
    return false;
}

const wchar_t* nic_oui(const std::wstring& desc) {
    if (contains_ci(desc, L"intel")) return L"001B21";
    if (contains_ci(desc, L"realtek")) return L"00E04C";
    if (contains_ci(desc, L"broadcom")) return L"001018";
    if (contains_ci(desc, L"atheros")) return L"00037F";
    return L"02"; 
}

struct NicCurrent {
    std::wstring desc;
    std::wstring mac;
};




std::vector<NicCurrent> current_nic_macs() {
    std::vector<NicCurrent> out;
    ULONG sz = 0;
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, nullptr, &sz);
    if (!sz) return out;
    std::vector<uint8_t> buf(sz + 16, 0);
    auto addrs = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data());
    if (GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, addrs, &sz) != NO_ERROR) return out;
    static const wchar_t* hx = L"0123456789ABCDEF";
    for (auto a = addrs; a; a = a->Next) {
        if (a->PhysicalAddressLength < 6) continue;
        NicCurrent nc;
        nc.desc = a->Description ? a->Description : L"";
        wchar_t mac[13] = { 0 };
        for (int i = 0; i < 6; ++i) {
            mac[i * 2] = hx[a->PhysicalAddress[i] >> 4];
            mac[i * 2 + 1] = hx[a->PhysicalAddress[i] & 15];
        }
        nc.mac = mac;
        out.push_back(nc);
    }
    return out;
}

unsigned patch_nics(bool align_kernel) {
    std::vector<NicCurrent> live;
    if (align_kernel) live = current_nic_macs();
    const wchar_t* kpath = L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4D36E972-E325-11CE-BFC1-08002BE10318}";
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kpath, 0, KEY_READ, &root) != ERROR_SUCCESS) return 0;
    unsigned patched = 0;
    DWORD idx = 0;
    for (;;) {
        wchar_t name[256];
        DWORD nlen = 256;
        LONG rc = RegEnumKeyExW(root, idx++, name, &nlen, nullptr, nullptr, nullptr, nullptr);
        if (rc == ERROR_NO_MORE_ITEMS) break;
        if (rc != ERROR_SUCCESS) continue;
        std::wstring n = name;
        if (n.size() != 4) continue;
        bool digits = true;
        for (wchar_t c : n) if (!std::iswdigit(c)) { digits = false; break; }
        if (!digits) continue;
        std::wstring subpath = std::wstring(kpath) + L"\\" + n;
        DWORD dtype = 0;
        std::vector<uint8_t> ddata;
        if (!read_value(HKEY_LOCAL_MACHINE, subpath.c_str(), L"DriverDesc", dtype, ddata) || dtype != REG_SZ) continue;
        std::wstring desc(reinterpret_cast<const wchar_t*>(ddata.data()), ddata.size() / sizeof(wchar_t));
        while (!desc.empty() && desc.back() == L'\0') desc.pop_back();
        if (nic_desc_virtual(desc)) continue;
        wchar_t mac[13] = { 0 };
        bool aligned = false;
        if (align_kernel) {
            std::wstring ld = lower(desc);
            for (const auto& nc : live) {
                if (lower(nc.desc) == ld && nc.mac.size() == 12) {
                    std::memcpy(mac, nc.mac.c_str(), 12 * sizeof(wchar_t));
                    mac[12] = 0;
                    aligned = true;
                    break;
                }
            }
        }
        if (!aligned) {
            const wchar_t* oui = nic_oui(desc);
            size_t ouiLen = std::wcslen(oui);
            if (ouiLen == 6) {
                std::memcpy(mac, oui, 6 * sizeof(wchar_t));
            } else {
                mac[0] = L'0'; mac[1] = L'2'; mac[2] = L'0';
                mac[3] = L'0'; mac[4] = L'0'; mac[5] = L'0';
                ouiLen = 6;
            }
            static const wchar_t* hx = L"0123456789ABCDEF";
            uint8_t rnd[3];
            random_bytes(rnd, sizeof(rnd));
            for (int i = 0; i < 3; ++i) {
                mac[6 + i * 2] = hx[rnd[i] >> 4];
                mac[7 + i * 2] = hx[rnd[i] & 15];
            }
            mac[12] = 0;
        }
        if (write_value(HKEY_LOCAL_MACHINE, subpath.c_str(), L"NetworkAddress", REG_SZ, mac,
                        static_cast<DWORD>((12 + 1) * sizeof(wchar_t)))) {
            ++patched;
            emit(L"nic " + desc + L": NetworkAddress=" + mac + (aligned ? L" (kernel active)" : L""));
        }
    }
    RegCloseKey(root);
    return patched;
}



std::wstring read_sz(HKEY root, const wchar_t* subkey, const wchar_t* name) {
    DWORD type = 0;
    std::vector<uint8_t> data;
    if (!read_value(root, subkey, name, type, data)) return {};
    if (type != REG_SZ && type != REG_EXPAND_SZ) return {};
    std::wstring s(reinterpret_cast<const wchar_t*>(data.data()), data.size() / sizeof(wchar_t));
    while (!s.empty() && s.back() == L'\0') s.pop_back();
    return s;
}

bool write_sz(HKEY root, const wchar_t* subkey, const wchar_t* name, const std::wstring& v) {
    return write_value(root, subkey, name, REG_SZ, v.c_str(),
                       static_cast<DWORD>((v.size() + 1) * sizeof(wchar_t)));
}

std::wstring random_chars(const wchar_t* alphabet, size_t count) {
    std::wstring out;
    size_t n = std::wcslen(alphabet);
    if (!n) return out;
    for (size_t i = 0; i < count; ++i) {
        uint8_t r = 0;
        random_bytes(&r, 1);
        out.push_back(alphabet[r % n]);
    }
    return out;
}

uint32_t random_range(uint32_t mod) {
    uint32_t x = 0;
    random_bytes(&x, sizeof(x));
    return mod ? (x % mod) : 0;
}

bool rotate_computer_name() {
    const wchar_t* kCN = L"SYSTEM\\CurrentControlSet\\Control\\ComputerName\\ComputerName";
    const wchar_t* kAC = L"SYSTEM\\CurrentControlSet\\Control\\ComputerName\\ActiveComputerName";
    std::wstring old = read_sz(HKEY_LOCAL_MACHINE, kAC, L"ComputerName");
    if (old.empty()) old = read_sz(HKEY_LOCAL_MACHINE, kCN, L"ComputerName");
    if (old.empty()) return false;
    static const wchar_t alpha[] = L"ABCDEFGHJKLMNPQRSTUVWXYZ0123456789";
    std::wstring fresh;
    for (int attempt = 0; attempt < 8; ++attempt) {
        fresh = L"DESKTOP-" + random_chars(alpha, 7);
        if (fresh != old) break;
    }
    if (fresh == old) return false;
    
    SetComputerNameExW(ComputerNamePhysicalDnsHostname, fresh.c_str());
    SetComputerNameExW(ComputerNameNetBIOS, fresh.c_str());
    bool ok = write_sz(HKEY_LOCAL_MACHINE, kCN, L"ComputerName", fresh);
    ok = write_sz(HKEY_LOCAL_MACHINE, kAC, L"ComputerName", fresh) && ok;
    
    
    std::wstring fresh_low = fresh;
    for (auto& c : fresh_low) c = static_cast<wchar_t>(std::towlower(c));
    ok = write_sz(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters", L"Hostname", fresh_low) && ok;
    ok = write_sz(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters", L"NV Hostname", fresh) && ok;
    if (!ok) { emit(L"compname: write failed"); return false; }
    ++g_changes;
    emit(L"compname: " + old + L" -> " + fresh);
    return true;
}

bool rotate_product_id() {
    const wchar_t* sub = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    std::wstring old = read_sz(HKEY_LOCAL_MACHINE, sub, L"ProductId");
    if (old.empty()) return false;
    static const wchar_t letters[] = L"ABCDEFGHJKLMNPQRSTUVWXYZ";
    wchar_t fresh[64];
    std::swprintf(fresh, 64, L"%05u-%05u-%05u-%c%c%03u",
                  10000u + random_range(90000u), 10000u + random_range(90000u),
                  10000u + random_range(90000u),
                  letters[random_range(24)], letters[random_range(24)],
                  random_range(1000u));
    if (!write_sz(HKEY_LOCAL_MACHINE, sub, L"ProductId", fresh)) return false;
    ++g_changes;
    emit(L"productid: " + old + L" -> " + fresh);
    return true;
}





bool sync_bios_registry() {
    const wchar_t* sub = L"HARDWARE\\DESCRIPTION\\System\\BIOS";
    sp_smbios::Info sm = sp_smbios::read();
    bool any = false;
    auto set_str = [&](const wchar_t* name, const std::wstring& nv) {
        if (nv.empty()) return;
        std::wstring old = read_sz(HKEY_LOCAL_MACHINE, sub, name);
        if (old == nv) return;
        if (write_sz(HKEY_LOCAL_MACHINE, sub, name, nv)) {
            ++g_changes;
            any = true;
            emit(L"biosreg " + std::wstring(name) + L": " + old + L" -> " + nv);
        }
    };
    if (sm.ok) {
        set_str(L"BIOSVendor", sm.biosVendor);
        set_str(L"BIOSVersion", sm.biosVersion);
        set_str(L"BIOSReleaseDate", sm.biosDate);
        set_str(L"SystemManufacturer", sm.sysMfr);
        set_str(L"SystemProductName", sm.sysProduct);
        set_str(L"SystemVersion", sm.sysVersion);
        set_str(L"SystemSerialNumber", sm.sysSerial);
        set_str(L"SystemSKU", sm.sysSku);
        set_str(L"SystemFamily", sm.sysFamily);
        set_str(L"BaseBoardManufacturer", sm.boardMfr);
        set_str(L"BaseBoardProduct", sm.boardProduct);
        set_str(L"BaseBoardVersion", sm.boardVersion);
        set_str(L"BaseBoardSerialNumber", sm.boardSerial);
        set_str(L"ChassisSerialNumber", sm.chassisSerial);
    } else {
        static const wchar_t alnum[] = L"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
        for (const wchar_t* nm : { L"SystemSerialNumber", L"BaseBoardSerialNumber", L"ChassisSerialNumber" }) {
            std::wstring old = read_sz(HKEY_LOCAL_MACHINE, sub, nm);
            if (old.empty()) continue;
            std::wstring fresh;
            for (int attempt = 0; attempt < 4; ++attempt) {
                fresh = random_chars(alnum, 12);
                if (fresh != old) break;
            }
            set_str(nm, fresh);
        }
    }
    return any;
}

bool rotate_disk_ids() {
    const wchar_t* root = L"SYSTEM\\CurrentControlSet\\Enum\\SCSI";
    HKEY hroot = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, root, 0, KEY_READ, &hroot) != ERROR_SUCCESS) return false;
    bool any = false;
    for (DWORD i = 0;; ++i) {
        wchar_t dev[512];
        DWORD dl = 512;
        LONG rc = RegEnumKeyExW(hroot, i, dev, &dl, nullptr, nullptr, nullptr, nullptr);
        if (rc == ERROR_NO_MORE_ITEMS) break;
        if (rc != ERROR_SUCCESS) continue;
        HKEY hdev = nullptr;
        if (RegOpenKeyExW(hroot, dev, 0, KEY_READ, &hdev) != ERROR_SUCCESS) continue;
        for (DWORD j = 0;; ++j) {
            wchar_t inst[512];
            DWORD il = 512;
            LONG rc2 = RegEnumKeyExW(hdev, j, inst, &il, nullptr, nullptr, nullptr, nullptr);
            if (rc2 == ERROR_NO_MORE_ITEMS) break;
            if (rc2 != ERROR_SUCCESS) continue;
            std::wstring part = std::wstring(root) + L"\\" + dev + L"\\" + inst + L"\\Device Parameters\\Partmgr";
            std::wstring old = read_sz(HKEY_LOCAL_MACHINE, part.c_str(), L"DiskId");
            if (old.empty()) continue;
            bool braces = false, upper = true;
            if (!parse_guid_text(old, braces, upper)) continue;
            std::wstring fresh = new_guid(braces, upper);
            if (fresh == old) continue;
            if (write_sz(HKEY_LOCAL_MACHINE, part.c_str(), L"DiskId", fresh)) {
                ++g_changes;
                any = true;
                emit(L"diskid " + std::wstring(dev) + L"\\" + inst + L": " + old + L" -> " + fresh);
            }
        }
        RegCloseKey(hdev);
    }
    RegCloseKey(hroot);
    return any;
}



bool wait_service_state(SC_HANDLE svc, DWORD want, int tries) {
    for (int i = 0; i < tries; ++i) {
        SERVICE_STATUS_PROCESS ssp{};
        DWORD need = 0;
        if (!QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&ssp), sizeof(ssp), &need)) return false;
        if (ssp.dwCurrentState == want) return true;
        Sleep(200);
    }
    return false;
}



void restart_wmi() {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) { emit(L"service winmgmt: open manager failed " + hexw(GetLastError())); return; }
    SC_HANDLE svc = OpenServiceW(scm, L"winmgmt",
        SERVICE_STOP | SERVICE_START | SERVICE_QUERY_STATUS);
    if (!svc) { emit(L"service winmgmt: open failed " + hexw(GetLastError())); CloseServiceHandle(scm); return; }
    SERVICE_STATUS st{};
    bool stopped = wait_service_state(svc, SERVICE_STOPPED, 1);
    if (!stopped) {
        if (ControlService(svc, SERVICE_CONTROL_STOP, &st)) stopped = wait_service_state(svc, SERVICE_STOPPED, 100);
        else stopped = (GetLastError() == ERROR_SERVICE_NOT_ACTIVE);
    }
    bool started = false;
    if (stopped) {
        if (StartServiceW(svc, 0, nullptr)) started = wait_service_state(svc, SERVICE_RUNNING, 100);
        else {
            DWORD e = GetLastError();
            started = (e == ERROR_SERVICE_ALREADY_RUNNING);
        }
    }
    emit(stopped && started ? L"service winmgmt restarted (WMI cache refreshed)" :
         (stopped ? L"service winmgmt stopped, start failed " + hexw(GetLastError()) :
                    L"service winmgmt stop failed " + hexw(GetLastError())));
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
}

} 

bool apply(bool rotate_volume_serial, std::wstring& report, LogFn on_line, bool kernel_mapped) {
    g_report.clear();
    g_changes = 0;
    g_on_line = on_line;
    emit(L"[user] rotation start");

    
    rot_guid(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid", false);
    rot_guid(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\IDConfigDB\\Hardware Profiles\\0001", L"HwProfileGuid");
    rot_guid(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\SystemInformation", L"ComputerHardwareId");
    rot_multi_guid(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\SystemInformation", L"ComputerHardwareIds");
    rot_guid(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\SQMClient", L"MachineId");
    rot_guid(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"BuildGUID");
    rot_guid(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\WindowsUpdate", L"SusClientId");
    rot_guid(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\WindowsUpdate", L"PingID");
    rot_binary(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\WindowsUpdate", L"SusClientIdValidation");
    rot_guid(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}\\0000", L"UserModeDriverGUID");
    rot_guid(HKEY_LOCAL_MACHINE, L"SOFTWARE\\NVIDIA Corporation\\Global", L"ClientUUID");
    rot_guid(HKEY_LOCAL_MACHINE, L"SOFTWARE\\NVIDIA Corporation\\Global", L"PersistenceIdentifier");
    rot_guid(HKEY_LOCAL_MACHINE, L"SOFTWARE\\NVIDIA Corporation\\Global\\CoProcManager", L"ChipsetMatchID");

    
    rot_binary(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\TPM\\WMI", L"WindowsAIKHash");
    rot_binary(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\TPM\\ODUID", L"RandomSeed");
    rot_binary(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\Tcpip6\\Parameters", L"Dhcpv6DUID");

    
    rotate_computer_name();
    rotate_product_id();
    sync_bios_registry();
    rotate_disk_ids();

    
    
    if (delete_value(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\mssmbios\\Data", L"SMBiosData")) {
        ++g_changes;
        emit(L"smbios: SMBiosData removed");
    }
    restart_wmi();

    
    {
        HKEY disp = nullptr;
        unsigned patched = 0;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Enum\\DISPLAY", 0, KEY_READ, &disp) == ERROR_SUCCESS) {
            walk_edid(disp, 0, patched);
            RegCloseKey(disp);
        }
        if (patched) { g_changes += patched; emit(L"edid: " + std::to_wstring(patched) + L" value(s) patched"); }
        else emit(L"edid: no EDID values patched");
    }

    
    
    {
        unsigned n = patch_nics(kernel_mapped);
        if (n) { g_changes += n; emit(L"nic: " + std::to_wstring(n) + L" adapter(s) patched"); }
        else emit(L"nic: no physical adapter patched");
    }

    
    
    if (rotate_volume_serial) {
        ++g_changes;
        emit(L"volume serial: kernel hook active (live, no reboot)");
    }

    emit(L"[user] changes=" + std::to_wstring(g_changes));
    g_on_line = nullptr;
    report = g_report;
    return g_changes > 0;
}

} 
