#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winioctl.h>
#include <winhttp.h>
#include <iphlpapi.h>

#include "identity.hpp"
#include "smbios.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <map>
#include <string>
#include <vector>

namespace sp_ident {
namespace {

std::wstring lower(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

std::wstring reg_sz(HKEY root, const std::wstring& sub, const wchar_t* name) {
    HKEY k = nullptr;
    if (RegOpenKeyExW(root, sub.c_str(), 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return {};
    wchar_t buf[1024];
    DWORD type = 0, sz = sizeof(buf);
    LONG rc = RegQueryValueExW(k, name, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &sz);
    RegCloseKey(k);
    if (rc != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return {};
    std::wstring s(buf, sz / sizeof(wchar_t));
    while (!s.empty() && s.back() == L'\0') s.pop_back();
    return s;
}

std::wstring compact_guid(const std::wstring& in) {
    std::wstring out;
    for (wchar_t c : in) {
        if (c == L'{' || c == L'}' || c == L'-' || c == L' ' || c == L'\t') continue;
        out.push_back(static_cast<wchar_t>(std::towlower(c)));
    }
    return out;
}

std::vector<std::wstring> disk_ids() {
    std::vector<std::wstring> out;
    const wchar_t* root = L"SYSTEM\\CurrentControlSet\\Enum\\SCSI";
    HKEY hroot = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, root, 0, KEY_READ, &hroot) != ERROR_SUCCESS) return out;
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
            std::wstring sub = std::wstring(root) + L"\\" + dev + L"\\" + inst + L"\\Device Parameters\\Partmgr";
            std::wstring id = reg_sz(HKEY_LOCAL_MACHINE, sub, L"DiskId");
            if (!id.empty()) out.push_back(id);
        }
        RegCloseKey(hdev);
    }
    RegCloseKey(hroot);
    return out;
}

std::wstring disk_serial(int idx) {
    wchar_t path[64];
    std::swprintf(path, 64, L"\\\\.\\PhysicalDrive%d", idx);
    HANDLE h = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    STORAGE_PROPERTY_QUERY q{};
    q.PropertyId = StorageDeviceProperty;
    q.QueryType = PropertyStandardQuery;
    std::vector<uint8_t> out(1024, 0);
    DWORD ret = 0;
    std::wstring res;
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q), out.data(),
                        static_cast<DWORD>(out.size()), &ret, nullptr) &&
        ret > sizeof(STORAGE_DEVICE_DESCRIPTOR)) {
        auto d = reinterpret_cast<STORAGE_DEVICE_DESCRIPTOR*>(out.data());
        if (d->SerialNumberOffset && d->SerialNumberOffset < ret) {
            const char* s = reinterpret_cast<const char*>(out.data()) + d->SerialNumberOffset;
            size_t maxlen = ret - d->SerialNumberOffset;
            std::string t;
            for (size_t i = 0; i < maxlen && s[i]; ++i) t.push_back(s[i]);
            while (!t.empty() && (t.back() == ' ' || t.back() == '\t' || t.back() == '\r' || t.back() == '\n')) t.pop_back();
            res = sp_smbios::widen_ascii(t.c_str());
        }
    }
    CloseHandle(h);
    return res;
}

std::wstring volume_serial(wchar_t letter) {
    wchar_t root[8];
    std::swprintf(root, 8, L"%c:\\", letter);
    DWORD serial = 0;
    if (!GetVolumeInformationW(root, nullptr, 0, &serial, nullptr, nullptr, nullptr, 0)) return {};
    
    wchar_t b[16];
    std::swprintf(b, 16, L"%04X%04X", (serial >> 16) & 0xFFFFu, serial & 0xFFFFu);
    return b;
}

bool is_virtual_desc(const std::wstring& desc) {
    static const wchar_t* blocked[] = {
        L"virtual", L"loopback", L"tunnel", L"kernel debug", L"wi-fi direct",
        L"bluetooth", L"wan miniport", L"hyper-v", L"tap-", L"wireguard",
        L"openvpn", L"zerotier", L"tailscale", L"hamachi", L"pseudo", L"vpn",
        L"pda", L"npcap", L"wireshark", L"isatap", L"teredo",
    };
    std::wstring l = lower(desc);
    for (const wchar_t* b : blocked) if (l.find(b) != std::wstring::npos) return true;
    return false;
}

struct NetInfo {
    std::wstring desc;
    std::wstring mac;
    std::wstring ip;
    bool wifi = false;
};

std::vector<NetInfo> net_adapters() {
    std::vector<NetInfo> out;
    ULONG sz = 0;
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, nullptr, &sz);
    if (sz == 0) return out;
    std::vector<uint8_t> buf(sz + 16, 0);
    auto addrs = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data());
    if (GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, addrs, &sz) != NO_ERROR) return out;
    for (auto a = addrs; a; a = a->Next) {
        if (a->IfType != IF_TYPE_ETHERNET_CSMACD && a->IfType != IF_TYPE_IEEE80211) continue;
        std::wstring desc = a->Description ? a->Description : L"";
        if (is_virtual_desc(desc)) continue;
        NetInfo ni;
        ni.desc = desc;
        ni.wifi = (a->IfType == IF_TYPE_IEEE80211);
        if (a->PhysicalAddressLength >= 6) {
            wchar_t mac[32];
            std::swprintf(mac, 32, L"%02X:%02X:%02X:%02X:%02X:%02X",
                a->PhysicalAddress[0], a->PhysicalAddress[1], a->PhysicalAddress[2],
                a->PhysicalAddress[3], a->PhysicalAddress[4], a->PhysicalAddress[5]);
            ni.mac = mac;
        }
        for (auto u = a->FirstUnicastAddress; u; u = u->Next) {
            if (!u->Address.lpSockaddr) continue;
            if (u->Address.lpSockaddr->sa_family == AF_INET) {
                auto in = reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr);
                const uint8_t* b = reinterpret_cast<const uint8_t*>(&in->sin_addr);
                wchar_t ip[32];
                std::swprintf(ip, 32, L"%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
                ni.ip = ip;
                break;
            }
        }
        out.push_back(ni);
    }
    return out;
}

std::map<std::wstring, std::wstring> nic_network_address() {
    std::map<std::wstring, std::wstring> out;
    const wchar_t* kpath = L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4D36E972-E325-11CE-BFC1-08002BE10318}";
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kpath, 0, KEY_READ, &root) != ERROR_SUCCESS) return out;
    for (DWORD i = 0;; ++i) {
        wchar_t name[256];
        DWORD nlen = 256;
        LONG rc = RegEnumKeyExW(root, i, name, &nlen, nullptr, nullptr, nullptr, nullptr);
        if (rc == ERROR_NO_MORE_ITEMS) break;
        if (rc != ERROR_SUCCESS) continue;
        std::wstring n = name;
        if (n.size() != 4) continue;
        bool digits = true;
        for (wchar_t c : n) if (!std::iswdigit(c)) { digits = false; break; }
        if (!digits) continue;
        std::wstring sub = std::wstring(kpath) + L"\\" + n;
        std::wstring desc = reg_sz(HKEY_LOCAL_MACHINE, sub, L"DriverDesc");
        if (desc.empty()) continue;
        std::wstring na = reg_sz(HKEY_LOCAL_MACHINE, sub, L"NetworkAddress");
        out[lower(desc)] = na;
    }
    RegCloseKey(root);
    return out;
}

std::wstring edid_serial_from(const std::vector<uint8_t>& d) {
    if (d.size() < 128) return {};
    for (size_t i = 0; i < 4; ++i) {
        size_t o = 54 + i * 18;
        if (o + 18 > 128) break;
        if (d[o] == 0 && d[o + 1] == 0 && d[o + 3] == 0xFF) {
            std::string s;
            for (size_t j = 0; j < 13; ++j) {
                uint8_t c = d[o + 5 + j];
                if (c == 0x0A || c == 0x00) { if (c == 0x0A) s.push_back('\n'); continue; }
                if (c >= 0x20 && c < 0x7F) s.push_back(static_cast<char>(c));
            }
            while (!s.empty() && (s.back() == '\n' || s.back() == ' ')) s.pop_back();
            while (!s.empty() && s.front() == ' ') s.erase(s.begin());
            if (!s.empty()) return sp_smbios::widen_ascii(s.c_str());
        }
    }
    wchar_t b[16];
    std::swprintf(b, 16, L"%02X%02X%02X%02X", d[12], d[13], d[14], d[15]);
    return b;
}

std::wstring edid_serial() {
    const wchar_t* root = L"SYSTEM\\CurrentControlSet\\Enum\\DISPLAY";
    HKEY hroot = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, root, 0, KEY_READ, &hroot) != ERROR_SUCCESS) return {};
    std::wstring found;
    for (DWORD i = 0; i < 16 && found.empty(); ++i) {
        wchar_t mon[256];
        DWORD ml = 256;
        if (RegEnumKeyExW(hroot, i, mon, &ml, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        HKEY hmon = nullptr;
        if (RegOpenKeyExW(hroot, mon, 0, KEY_READ, &hmon) != ERROR_SUCCESS) continue;
        for (DWORD j = 0; j < 16 && found.empty(); ++j) {
            wchar_t inst[256];
            DWORD il = 256;
            if (RegEnumKeyExW(hmon, j, inst, &il, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
            std::wstring sub = std::wstring(root) + L"\\" + mon + L"\\" + inst + L"\\Device Parameters";
            HKEY hp = nullptr;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, sub.c_str(), 0, KEY_READ, &hp) != ERROR_SUCCESS) continue;
            for (DWORD k = 0; k < 32 && found.empty(); ++k) {
                wchar_t vn[256];
                DWORD vl = 256;
                if (RegEnumValueW(hp, k, vn, &vl, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
                if (lower(vn).find(L"edid") == std::wstring::npos) continue;
                DWORD type = 0, sz = 0;
                if (RegQueryValueExW(hp, vn, nullptr, &type, nullptr, &sz) != ERROR_SUCCESS) continue;
                if (type != REG_BINARY || sz < 128) continue;
                std::vector<uint8_t> data(sz);
                DWORD got = sz;
                if (RegQueryValueExW(hp, vn, nullptr, &type, data.data(), &got) != ERROR_SUCCESS) continue;
                data.resize(got);
                found = edid_serial_from(data);
            }
            RegCloseKey(hp);
        }
        RegCloseKey(hmon);
    }
    RegCloseKey(hroot);
    return found;
}

std::wstring wan_ip() {
    static std::wstring cached;
    static bool tried = false;
    if (tried) return cached;
    tried = true;
    HINTERNET ses = WinHttpOpen(L"RobRunSpoofer/3.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) ses = WinHttpOpen(L"RobRunSpoofer/3.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) { cached = L"n/d"; return cached; }
    WinHttpSetTimeouts(ses, 600, 600, 1200, 1200);
    HINTERNET con = WinHttpConnect(ses, L"api.ipify.org", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!con) { WinHttpCloseHandle(ses); cached = L"n/d"; return cached; }
    HINTERNET req = WinHttpOpenRequest(con, L"GET", L"/", nullptr, WINHTTP_NO_REFERER,
                                       WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    std::string body;
    if (req && WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) &&
        WinHttpReceiveResponse(req, nullptr)) {
        for (;;) {
            DWORD got = 0;
            uint8_t chunk[64];
            if (!WinHttpReadData(req, chunk, sizeof(chunk), &got) || got == 0) break;
            body.append(reinterpret_cast<const char*>(chunk), got);
            if (body.size() > 64) break;
        }
    }
    if (req) WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    bool ok = !body.empty() && body.size() <= 46;
    for (char c : body) if (!((c >= '0' && c <= '9') || c == '.')) ok = false;
    cached = ok ? sp_smbios::widen_ascii(body.c_str()) : L"n/d";
    return cached;
}

std::wstring esc(std::wstring s) {
    for (auto& c : s) {
        if (c == L'|') c = L'/';
        else if (c == L'\r' || c == L'\n') c = L' ';
    }
    return s;
}

} 

std::vector<Item> capture() {
    std::vector<Item> v;
    auto add = [&](const wchar_t* key, const wchar_t* group, const std::wstring& label,
                   std::wstring value, bool monitored = false) {
        if (value.empty()) value = L"\u2014";
        Item it;
        it.key = key; it.group = group; it.label = label; it.value = value; it.monitored = monitored;
        v.push_back(it);
    };

    
    
    
    
    std::wstring comp = reg_sz(HKEY_LOCAL_MACHINE,
        L"SYSTEM\\CurrentControlSet\\Control\\ComputerName\\ActiveComputerName", L"ComputerName");
    if (comp.empty()) {
        wchar_t cn[256];
        DWORD cns = 256;
        comp = GetComputerNameExW(ComputerNamePhysicalNetBIOS, cn, &cns) ? cn : L"";
    }
    add(L"compname", L"SISTEMA", L"ComputerName", comp);
    add(L"active", L"SISTEMA", L"ActiveComputerName",
        reg_sz(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\ComputerName\\ActiveComputerName", L"ComputerName"));
    add(L"pending", L"SISTEMA", L"PendingComputerName",
        reg_sz(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\ComputerName\\ComputerName", L"ComputerName"));
    add(L"productid", L"SISTEMA", L"ProductId",
        reg_sz(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"ProductId"));
    add(L"machineguid", L"SISTEMA", L"MachineGuid",
        reg_sz(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid"));
    add(L"hwprofileguid", L"SISTEMA", L"HwProfileGuid",
        reg_sz(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\IDConfigDB\\Hardware Profiles\\0001", L"HwProfileGuid"));
    add(L"regboard", L"SISTEMA", L"Reg BaseBoardSerial",
        reg_sz(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"BaseBoardSerialNumber"));
    add(L"regsystem", L"SISTEMA", L"Reg SystemSerial",
        reg_sz(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemSerialNumber"));
    add(L"regchassis", L"SISTEMA", L"Reg ChassisSerial",
        reg_sz(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"ChassisSerialNumber"));

    
    sp_smbios::Info sm = sp_smbios::read();
    add(L"smb_uuid", L"SMBIOS / WMI", L"SMBIOS UUID", sm.uuid);
    add(L"smb_sysserial", L"SMBIOS / WMI", L"SMBIOS System Serial", sm.sysSerial);
    add(L"smb_boardserial", L"SMBIOS / WMI", L"SMBIOS Board Serial", sm.boardSerial);
    {
        std::wstring s = sm.sysMfr;
        if (!sm.sysProduct.empty()) s += (s.empty() ? L"" : L" ") + sm.sysProduct;
        add(L"smb_system", L"SMBIOS / WMI", L"SMBIOS System", s);
    }
    {
        std::wstring b = sm.boardMfr;
        if (!sm.boardProduct.empty()) b += (b.empty() ? L"" : L" ") + sm.boardProduct;
        add(L"smb_board", L"SMBIOS / WMI", L"SMBIOS Board", b);
    }
    {
        std::wstring bv = sm.biosVersion;
        if (!sm.biosDate.empty()) bv += (bv.empty() ? L"" : L" \u00b7 ") + sm.biosDate;
        add(L"smb_bios", L"SMBIOS / WMI", L"SMBIOS BIOS Version", bv);
    }
    add(L"smb_ram", L"SMBIOS / WMI", L"RAM Serial", sm.ramSerial);

    
    auto ids = disk_ids();
    for (size_t i = 0; i < ids.size() && i < 4; ++i) {
        std::wstring key = L"disk" + std::to_wstring(i) + L".deviceid";
        std::wstring label = L"Disk" + std::to_wstring(i) + L" DeviceId";
        add(key.c_str(), L"DISCOS E VOLUMES", label, compact_guid(ids[i]));
    }
    for (int i = 0; i < 4; ++i) {
        std::wstring s = disk_serial(i);
        if (s.empty() && i >= 2) continue;
        std::wstring key = L"disk" + std::to_wstring(i) + L".serial";
        std::wstring label = L"Disk" + std::to_wstring(i) + L" Serial";
        add(key.c_str(), L"DISCOS E VOLUMES", label, s);
    }
    add(L"vol_c", L"DISCOS E VOLUMES", L"Volume Serial (C:)", volume_serial(L'C'));

    
    auto nets = net_adapters();
    auto ndis = nic_network_address();
    for (size_t i = 0; i < nets.size() && i < 4; ++i) {
        std::wstring key = L"mac" + std::to_wstring(i);
        std::wstring label = L"MAC [" + std::to_wstring(i) + L"] " + (nets[i].wifi ? L"Wi-Fi" : L"Ethernet");
        add(key.c_str(), L"REDE", label, nets[i].mac);
    }
    for (size_t i = 0; i < nets.size() && i < 4; ++i) {
        auto it = ndis.find(lower(nets[i].desc));
        std::wstring na = (it == ndis.end()) ? L"" : it->second;
        if (na.empty()) na = L"\u2014";
        std::wstring key = L"ndis" + std::to_wstring(i);
        std::wstring label = L"NDIS Perm [" + std::to_wstring(i) + L"] " + (nets[i].wifi ? L"Wi-Fi" : L"Ethernet");
        add(key.c_str(), L"REDE", label, na);
    }
    for (size_t i = 0; i < nets.size() && i < 4; ++i) {
        if (nets[i].ip.empty()) continue;
        std::wstring key = L"ip_local" + std::to_wstring(i);
        std::wstring label = L"IP Local [" + std::to_wstring(i) + L"] " + (nets[i].wifi ? L"Wi-Fi" : L"Ethernet");
        add(key.c_str(), L"REDE", label, nets[i].ip, true);
        break;
    }
    add(L"ip_wan", L"REDE", L"IP P\u00fablico (WAN)", wan_ip(), true);

    
    add(L"edid_serial", L"EDID / GPU", L"EDID Serial", edid_serial());

    return v;
}

std::vector<std::wstring> make_pair_lines(const std::vector<Item>& before,
                                          const std::vector<Item>& after) {
    std::map<std::wstring, std::wstring> bmap;
    for (const auto& it : before) bmap[it.key] = it.value;
    std::vector<std::wstring> out;
    for (const auto& it : after) {
        auto f = bmap.find(it.key);
        std::wstring bv = (f == bmap.end()) ? std::wstring(L"\u2014") : f->second;
        const std::wstring& av = it.value;
        std::wstring status;
        if (it.monitored) status = L"MONITORADO";
        else if (av.empty() || av == L"\u2014") status = L"N/D";
        else if (bv == av) status = L"VERIFICADO";
        else status = L"ALTERADO";
        out.push_back(L"PAIR|" + esc(it.group) + L"|" + esc(it.label) + L"|" + esc(bv) +
                      L"|" + esc(av) + L"|" + status);
    }
    return out;
}

} 
