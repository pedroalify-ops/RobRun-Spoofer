#pragma once


#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace sp_smbios {

struct Info {
    bool ok = false;
    std::wstring uuid;
    std::wstring biosVendor, biosVersion, biosDate;
    std::wstring sysMfr, sysProduct, sysVersion, sysSerial, sysSku, sysFamily;
    std::wstring boardMfr, boardProduct, boardVersion, boardSerial;
    std::wstring chassisSerial;
    std::wstring ramMfr, ramSerial, ramPart;
};

inline std::wstring widen_ascii(const char* s) {
    std::wstring w;
    if (!s) return w;
    for (; *s; ++s) w.push_back(static_cast<wchar_t>(static_cast<unsigned char>(*s)));
    return w;
}

inline std::wstring fmt_uuid(const uint8_t* u) {
    wchar_t b[64];
    std::swprintf(b, 64, L"%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
        static_cast<unsigned>(u[3] | (u[2] << 8) | (u[1] << 16) | (static_cast<unsigned>(u[0]) << 24)),
        static_cast<unsigned>(u[5] | (u[4] << 8)),
        static_cast<unsigned>(u[7] | (u[6] << 8)),
        u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15]);
    return b;
}

inline Info read() {
    Info info;
    DWORD sz = GetSystemFirmwareTable('RSMB', 0, nullptr, 0);
    if (sz < 16) return info;
    std::vector<uint8_t> buf(sz, 0);
    DWORD got = GetSystemFirmwareTable('RSMB', 0, buf.data(), sz);
    if (got < 16) return info;
    DWORD len = 0;
    std::memcpy(&len, buf.data() + 4, 4);
    if (len < 16 || 8 + len > got) return info;
    const uint8_t* tbl = buf.data() + 8;
    const size_t tlen = len;
    size_t off = 0;
    bool ramAny = false, ramPopulated = false;
    while (off + 4 <= tlen) {
        const uint8_t* h = tbl + off;
        const uint8_t type = h[0];
        const uint8_t hlen = h[1];
        if (type == 127) break;
        if (hlen < 4 || off + hlen > tlen) break;
        const size_t so = off + hlen;
        size_t p = so;
        while (p + 1 < tlen && !(tbl[p] == 0 && tbl[p + 1] == 0)) ++p;
        if (p + 1 >= tlen) break;
        const size_t next = p + 2;

        auto get_str = [&](uint8_t idx) -> std::wstring {
            if (!idx) return {};
            size_t q = so;
            for (uint8_t i = 1; i < idx; ++i) {
                if (q >= tlen || tbl[q] == 0) return {};
                while (q < tlen && tbl[q]) ++q;
                if (q >= tlen) return {};
                ++q;
            }
            if (q >= tlen || tbl[q] == 0) return {};
            size_t e = q;
            while (e < tlen && tbl[e]) ++e;
            std::string s(reinterpret_cast<const char*>(tbl + q), e - q);
            return widen_ascii(s.c_str());
        };

        if (type == 0 && hlen >= 0x09) {
            info.biosVendor = get_str(h[0x04]);
            info.biosVersion = get_str(h[0x05]);
            info.biosDate = get_str(h[0x08]);
        } else if (type == 1 && hlen >= 0x19) {
            info.sysMfr = get_str(h[0x04]);
            info.sysProduct = get_str(h[0x05]);
            info.sysVersion = get_str(h[0x06]);
            info.sysSerial = get_str(h[0x07]);
            info.uuid = fmt_uuid(h + 0x08);
            if (hlen > 0x19) info.sysSku = get_str(h[0x19]);
            if (hlen > 0x1A) info.sysFamily = get_str(h[0x1A]);
        } else if (type == 2 && hlen >= 0x08) {
            info.boardMfr = get_str(h[0x04]);
            info.boardProduct = get_str(h[0x05]);
            info.boardVersion = get_str(h[0x06]);
            info.boardSerial = get_str(h[0x07]);
        } else if (type == 3 && hlen >= 0x08) {
            
            info.chassisSerial = get_str(h[0x06]);
        } else if (type == 17 && hlen >= 0x1B) {
            
            
            const uint16_t memSize = static_cast<uint16_t>(h[0x0C] | (h[0x0D] << 8));
            const std::wstring ser = get_str(h[0x18]);
            if (!ser.empty() && ((memSize != 0 && !ramPopulated) || (!ramAny && info.ramSerial.empty()))) {
                info.ramMfr = get_str(h[0x17]);
                info.ramSerial = ser;
                info.ramPart = get_str(h[0x1A]);
                ramAny = true;
                if (memSize != 0) ramPopulated = true;
            }
        }
        off = next;
    }
    info.ok = true;
    return info;
}

} 
