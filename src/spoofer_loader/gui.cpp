

#include <windows.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <cstdlib>

namespace sp {
using LineFn = void (*)(const wchar_t*);
bool gui_is_elevated();
std::wstring gui_report_path();
int gui_launch_elevated(const std::wstring& extra_args);
int run_pipeline(bool do_map, bool do_user, bool volume, bool do_clean, bool remove_game,
                 bool selftest, LineFn on_line);
} 

int cli_wmain(int argc, wchar_t** argv);

namespace {


const COLORREF C_BG      = RGB(10, 12, 16);
const COLORREF C_SIDE    = RGB(13, 16, 21);
const COLORREF C_CARD    = RGB(18, 22, 29);
const COLORREF C_CARD_HI = RGB(23, 28, 37);
const COLORREF C_BORDER  = RGB(31, 39, 50);
const COLORREF C_LINE    = RGB(26, 33, 43);
const COLORREF C_TEXT    = RGB(232, 238, 246);
const COLORREF C_MUTED   = RGB(138, 150, 168);
const COLORREF C_DIM     = RGB(88, 99, 114);
const COLORREF C_ACCENT  = RGB(43, 212, 164);
const COLORREF C_BLUE    = RGB(76, 154, 255);
const COLORREF C_AMBER   = RGB(245, 166, 35);
const COLORREF C_RED     = RGB(242, 95, 95);

const int CW = 1080, CH = 740;
const int SIDEW = 210;
const int CX = 234, CR = CW - 28;
const int CONTENT_W = CR - CX;

enum Kind { RK_SECTION = 0, RK_DATA, RK_INFO };
struct Row { int kind; std::wstring item, before, after, status; int st; };


enum RunState { ST_IDLE = 0, ST_RUNNING, ST_DONE };
enum Hover { HV_NONE = 0, HV_RUN, HV_SELF, HV_OPEN, HV_TILE0 };

HWND g_hwnd = nullptr;
bool g_elev = false;
bool g_steam_found = false, g_game_found = false, g_eac_found = false;
RunState g_state = ST_IDLE;
int g_rc = 0;
std::vector<Row> g_rows;
int g_scroll = 0;
int g_content_h = 0;
int g_changes = 0;
int g_cleaned = 0;
int g_phase = 0;
int g_hover = HV_NONE;
ULONGLONG g_t0 = 0;
ULONGLONG g_elapsed = 0;
bool g_autorun = false;
bool g_demo = false;

bool g_optMap = true, g_optUser = true, g_optVol = false, g_optClean = true, g_optRm = false;

HFONT g_fBrand = nullptr, g_fPage = nullptr, g_fSub = nullptr, g_fH2 = nullptr,
      g_fCardVal = nullptr, g_fCardLbl = nullptr, g_fTile = nullptr, g_fTileSub = nullptr,
      g_fSmall = nullptr, g_fBtn = nullptr, g_fSec = nullptr, g_fChip = nullptr,
      g_fCol = nullptr, g_fMono = nullptr, g_fCell = nullptr;

RECT rcChip{}, rcRun{}, rcSelf{}, rcOpen{}, rcProg{}, rcTable{}, rcView{}, rcTile[5]{}, rcStat[4]{};
const wchar_t* tileTag[5] = { L"K", L"U", L"C", L"V", L"X" };
const wchar_t* tileTitle[5] = { L"Kernel spoof", L"User-mode HWID", L"Limpar traces", L"Volume serial", L"Remover jogo" };
const wchar_t* tileDesc[5] = {
    L"SMBIOS, disco, NIC e GPU",
    L"GUIDs, EDID, MAC e cache SMBIOS",
    L"Kefir, EAC, Steam, Prefetch e Temp",
    L"Serial do volume \u00b7 p\u00f3s-reboot",
    L"Desinstala o app 4262460 do Steam",
};

HFONT make_font(int px, int weight, const wchar_t* face) {
    return CreateFontW(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
}

void init_gdi() {
    g_fBrand   = make_font(17, 700, L"Segoe UI");
    g_fPage    = make_font(26, 700, L"Segoe UI");
    g_fSub     = make_font(12, 400, L"Segoe UI");
    g_fH2      = make_font(11, 700, L"Segoe UI");
    g_fCardVal = make_font(26, 700, L"Segoe UI");
    g_fCardLbl = make_font(11, 600, L"Segoe UI");
    g_fTile    = make_font(13, 600, L"Segoe UI");
    g_fTileSub = make_font(11, 400, L"Segoe UI");
    g_fSmall   = make_font(11, 400, L"Segoe UI");
    g_fBtn     = make_font(14, 700, L"Segoe UI");
    g_fSec     = make_font(11, 700, L"Segoe UI");
    g_fChip    = make_font(10, 700, L"Segoe UI");
    g_fCol     = make_font(10, 700, L"Segoe UI");
    g_fMono    = make_font(10, 400, L"Consolas");
    g_fCell    = make_font(12, 600, L"Segoe UI");
}

std::wstring read_reg_sz_str(HKEY root, const wchar_t* subkey, const wchar_t* name) {
    HKEY k = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return {};
    wchar_t buf[MAX_PATH * 2]{};
    DWORD type = 0, sz = sizeof(buf);
    LONG rc = RegQueryValueExW(k, name, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &sz);
    RegCloseKey(k);
    if (rc != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return {};
    return std::wstring(buf);
}

bool file_exists_w(const std::wstring& p) {
    return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

void detect_environment() {
    std::wstring steam = read_reg_sz_str(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath");
    if (steam.empty()) steam = read_reg_sz_str(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath");
    if (steam.empty() && file_exists_w(L"C:\\Program Files (x86)\\Steam\\steam.exe")) steam = L"C:\\Program Files (x86)\\Steam";
    if (!steam.empty()) g_steam_found = file_exists_w(steam + L"\\steam.exe");
    if (g_steam_found) {
        g_game_found = file_exists_w(steam + L"\\steamapps\\appmanifest_4262460.acf");
        if (!g_game_found) {
            for (wchar_t d = L'C'; d <= L'Z'; ++d) {
                std::wstring p; p.push_back(d); p += L":\\SteamLibrary";
                if (file_exists_w(p + L"\\steamapps\\appmanifest_4262460.acf")) { g_game_found = true; break; }
            }
        }
        g_eac_found = file_exists_w(steam + L"\\steamapps\\common\\Rob Run") ||
                      file_exists_w(L"C:\\Program Files (x86)\\EasyAntiCheat\\EasyAntiCheat.exe");
    }
}

void layout() {
    rcChip = { CW - 28 - 176, 24, CW - 28, 54 };
    for (int i = 0; i < 4; ++i) {
        int w = (CONTENT_W - 3 * 12) / 4;
        int x = CX + i * (w + 12);
        rcStat[i] = { x, 80, x + w, 160 };
    }
    int tw = (CONTENT_W - 2 * 12) / 3;
    for (int i = 0; i < 5; ++i) {
        int col = i % 3, row = i / 3;
        int x = CX + col * (tw + 12);
        int y = 204 + row * 74;
        rcTile[i] = { x, y, x + tw, y + 64 };
    }
    rcRun  = { CX, 356, CX + 248, 408 };
    rcSelf = { CX + 262, 356, CX + 402, 408 };
    rcOpen = { CX + 416, 356, CX + 606, 408 };
    rcProg = { CX, 420, CR, 425 };
    rcTable = { CX, 464, CR, 700 };
    rcView = { CX + 14, 498, CR - 16, 690 };
}



void fill_round(HDC dc, RECT r, int rad, COLORREF fill, COLORREF border, int bw = 1) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pn = CreatePen(PS_SOLID, bw, border);
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pn);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, rad, rad);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(br); DeleteObject(pn);
}

void fill_round_grad(HDC dc, RECT r, int rad, COLORREF c1, COLORREF c2) {
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return;
    HRGN rgn = CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + 1, rad, rad);
    HDC tmp = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, w, h);
    HGDIOBJ ob = SelectObject(tmp, bmp);
    TRIVERTEX v[2] = {
        { 0, 0, static_cast<COLOR16>(GetRValue(c1) << 8), static_cast<COLOR16>(GetGValue(c1) << 8), static_cast<COLOR16>(GetBValue(c1) << 8), 0xFF00 },
        { w, h, static_cast<COLOR16>(GetRValue(c2) << 8), static_cast<COLOR16>(GetGValue(c2) << 8), static_cast<COLOR16>(GetBValue(c2) << 8), 0xFF00 },
    };
    GRADIENT_RECT gr = { 0, 1 };
    GradientFill(tmp, v, 2, &gr, 1, GRADIENT_FILL_RECT_H);
    int saved = SaveDC(tmp);
    SelectClipRgn(tmp, rgn);
    BitBlt(tmp, 0, 0, w, h, tmp, 0, 0, SRCCOPY);
    RestoreDC(tmp, saved);
    BitBlt(dc, r.left, r.top, w, h, tmp, 0, 0, SRCCOPY);
    SelectObject(tmp, ob);
    DeleteObject(bmp);
    DeleteDC(tmp);
    DeleteObject(rgn);
}

void draw_text(HDC dc, const std::wstring& s, RECT r, HFONT f, COLORREF c, UINT flags) {
    HGDIOBJ of = SelectObject(dc, f);
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s.c_str(), static_cast<int>(s.size()), &r, flags | DT_NOPREFIX);
    SelectObject(dc, of);
}

UINT text_w(HDC dc, const std::wstring& s, HFONT f) {
    HGDIOBJ of = SelectObject(dc, f);
    SIZE sz{};
    GetTextExtentPoint32W(dc, s.c_str(), static_cast<int>(s.size()), &sz);
    SelectObject(dc, of);
    return static_cast<UINT>(sz.cx);
}

bool starts_with(const std::wstring& s, const wchar_t* p) {
    size_t n = std::wcslen(p);
    return s.size() >= n && s.compare(0, n, p) == 0;
}
bool ends_with(const std::wstring& s, const wchar_t* p) {
    size_t n = std::wcslen(p);
    return s.size() >= n && s.compare(s.size() - n, n, p) == 0;
}
std::wstring trim(std::wstring s) {
    while (!s.empty() && (s.back() == L'\r' || s.back() == L'\n' || s.back() == L' ' || s.back() == L'\t')) s.pop_back();
    size_t a = 0;
    while (a < s.size() && (s[a] == L' ' || s[a] == L'\t')) ++a;
    return s.substr(a);
}

int row_height(const Row& r) {
    return r.kind == RK_SECTION ? 30 : (r.kind == RK_INFO ? 24 : 38);
}

void add_row(int kind, const std::wstring& item, const std::wstring& before,
             const std::wstring& after, const std::wstring& status, int st) {
    g_rows.push_back({ kind, item, before, after, status, st });
    g_content_h += row_height(g_rows.back());
    int vh = rcView.bottom - rcView.top;
    g_scroll = g_content_h > vh ? g_content_h - vh : 0;
}

void add_section(const std::wstring& title) {
    std::wstring up = title;
    for (auto& c : up) c = static_cast<wchar_t>(towupper(c));
    add_row(RK_SECTION, up, L"", L"", L"", 3);
}

void add_data(const std::wstring& item, const std::wstring& before, const std::wstring& after,
              int st, const std::wstring& status = L"") {
    std::wstring s = status;
    if (s.empty()) s = st == 0 ? L"OK" : (st == 1 ? L"AVISO" : L"ERRO");
    add_row(RK_DATA, item, before, after, s, st);
}

void add_info(const std::wstring& text) {
    add_row(RK_INFO, L"", L"", text, L"", 3);
}

void split_colon(const std::wstring& r, std::wstring& a, std::wstring& b, const wchar_t* sep = L":") {
    size_t c = r.find(sep);
    if (c == std::wstring::npos) { a = r; b = L""; return; }
    a = trim(r.substr(0, c));
    b = trim(r.substr(c + std::wcslen(sep)));
}

std::wstring arrowify(std::wstring s) {
    size_t p = 0;
    while ((p = s.find(L" -> ", p)) != std::wstring::npos) { s.replace(p, 4, L" \u2192 "); p += 3; }
    return s;
}

void parse_line(const std::wstring& raw_in) {
    std::wstring line = trim(raw_in);
    if (line.empty()) return;
    if (line == L"[user] rotation start" || line == L"[clean] start") return;

    if (starts_with(line, L"== ") && ends_with(line, L" ==")) {
        add_section(line.substr(3, line.size() - 6));
        return;
    }
    if (starts_with(line, L"guid ")) {
        std::wstring name, val;
        split_colon(line.substr(5), name, val);
        if (!name.empty()) {
            std::wstring before = val, after = val;
            size_t p = val.find(L" -> ");
            if (p != std::wstring::npos) { before = val.substr(0, p); after = val.substr(p + 4); }
            add_data(name, before, after, 0);
            return;
        }
    }
    if (starts_with(line, L"multi ")) {
        std::wstring name, val;
        split_colon(line.substr(6), name, val);
        if (!name.empty()) {
            std::wstring n = val;
            size_t sp = n.find(L' ');
            if (sp != std::wstring::npos) n = n.substr(0, sp);
            add_data(name, L"valores originais", n + L" GUIDs novos", 0);
            return;
        }
    }
    if (starts_with(line, L"binary ")) {
        std::wstring name, val;
        split_colon(line.substr(7), name, val);
        if (!name.empty()) {
            std::wstring n = val;
            size_t p = n.find(L"rotated ");
            if (p != std::wstring::npos) n = n.substr(p + 8);
            size_t sp = n.find(L' ');
            if (sp != std::wstring::npos) n = n.substr(0, sp);
            add_data(name, L"bin\u00e1rio original", n + L" bytes randomizados", 0);
            return;
        }
    }
    if (starts_with(line, L"edid ")) {
        std::wstring name, val;
        split_colon(line.substr(5), name, val);
        if (!name.empty()) {
            size_t p = val.find(L"patched ");
            if (p != std::wstring::npos) {
                std::wstring bytes = trim(val.substr(p + 8));
                size_t sp = bytes.find(L' ');
                if (sp != std::wstring::npos) bytes = bytes.substr(0, sp);
                add_data(L"EDID \u00b7 " + name, L"serial do monitor", L"serial + checksum (" + bytes + L" B)", 0);
            } else {
                add_data(L"EDID \u00b7 " + name, L"", val, 0);
            }
            return;
        }
    }
    if (starts_with(line, L"nic ")) {
        std::wstring desc, mac;
        split_colon(line.substr(4), desc, mac, L": NetworkAddress=");
        if (!mac.empty()) {
            add_data(desc, L"MAC de f\u00e1brica", mac + L" (OUI do fabricante)", 0);
            return;
        }
    }
    if (line == L"smbios: SMBiosData removed") {
        add_data(L"SMBIOS \u00b7 SMBiosData", L"cache WMI presente", L"removido \u00b7 WMI reconsulta", 0);
        return;
    }
    if (line == L"service winmgmt stopped") {
        add_data(L"Servi\u00e7o WMI", L"em execu\u00e7\u00e3o", L"winmgmt parado", 0);
        return;
    }
    if (starts_with(line, L"volume ")) {
        std::wstring name, val;
        split_colon(line.substr(7), name, val);
        if (!name.empty()) {
            val = arrowify(val);
            std::wstring before = val, after = val;
            size_t p = val.find(L' ');
            if (p != std::wstring::npos && val.compare(0, 7, L"serial ") == 0) {
                size_t ar = val.find(L" \u2192 ");
                if (ar != std::wstring::npos) {
                    before = trim(val.substr(7, ar - 7));
                    after = val.substr(ar + 3);
                }
            }
            add_data(L"Volume " + name + L":", before, after, 0);
            return;
        }
    }
    if (starts_with(line, L"missing ")) {
        add_info(L"  " + line.substr(8) + L" \u00b7 n\u00e3o existe neste sistema (ignorado)");
        return;
    }
    if (starts_with(line, L"clean fail ")) {
        std::wstring name, val;
        split_colon(line.substr(11), name, val);
        add_data(L"Limpeza \u00b7 " + name, L"", val, 1, L"AVISO");
        return;
    }
    if (starts_with(line, L"clean ")) {
        std::wstring what, val;
        split_colon(line.substr(6), what, val);
        if (!what.empty()) {
            int st = val.find(L"nada") != std::wstring::npos ? 3 : 0;
            std::wstring label = what;
            std::wstring before = L"presente";
            if (what == L"steam") { label = L"Steam \u00b7 app 4262460"; before = L"caches / userdata"; }
            else if (what == L"temp") { label = L"Temp"; before = L"arquivos tempor\u00e1rios"; }
            else if (what == L"prefetch") { label = L"Prefetch"; before = L"entradas do jogo"; }
            else if (what == L"crashdumps") { label = L"CrashDumps"; before = L"dumps do jogo"; }
            else if (what == L"WER") { label = L"Relat\u00f3rios WER"; before = L"erros do jogo/EAC"; }
            else if (what == L"EAC ProgramData") { label = L"EAC \u00b7 logs"; before = L"logs em ProgramData"; }
            else if (starts_with(what, L"reg ")) { label = L"Registro \u00b7 " + what.substr(4); before = L"chave presente"; }
            add_data(label, before, val, st, st == 3 ? L"NENHUM" : L"OK");
            return;
        }
    }
    if (starts_with(line, L"[clean] cleaned=")) {
        unsigned cleaned = 0, failed = 0;
        std::swscanf(line.c_str(), L"[clean] cleaned=%u failed=%u", &cleaned, &failed);
        g_cleaned += static_cast<int>(cleaned);
        add_data(L"Resumo da limpeza", L"", std::to_wstring(cleaned) + L" arquivo(s) removido(s)" +
                 (failed ? L" \u00b7 " + std::to_wstring(failed) + L" em uso" : L""), failed ? 1 : 0,
                 failed ? L"AVISO" : L"OK");
        return;
    }
    if (starts_with(line, L"[user] changes=")) {
        g_changes = _wtoi(line.c_str() + 15);
        add_data(L"Resumo user-mode", L"", std::to_wstring(g_changes) + L" identidade(s) rotacionada(s)", 0);
        return;
    }
    if (line == L"kernel: OK") { add_data(L"Kernel.sys", L"", L"mapeado no kernel", 0); return; }
    if (line == L"kernel: FALHOU") { add_data(L"Kernel.sys", L"", L"falhou \u00b7 ver log acima", 2, L"ERRO"); return; }
    if (line == L"user: OK") { add_data(L"User-mode HWID", L"", L"rota\u00e7\u00e3o aplicada", 0); return; }
    if (line == L"user: FALHOU") { add_data(L"User-mode HWID", L"", L"nenhuma altera\u00e7\u00e3o aplicada", 2, L"ERRO"); return; }
    if (line == L"clean: OK") { add_data(L"Cleaner", L"", L"limpeza conclu\u00edda", 0); return; }
    if (line == L"clean: PARCIAL") { add_data(L"Cleaner", L"", L"alguns arquivos estavam em uso", 1, L"AVISO"); return; }
    if (line == L"RESULT=OK") { add_data(L"Selftest", L"", L"todos os checks passaram", 0); return; }
    if (line == L"RESULT=FAIL") { add_data(L"Selftest", L"", L"falhou \u00b7 ver linhas acima", 2, L"ERRO"); return; }
    add_info(L"  " + line);
}



void draw_toggle(HDC dc, int x, int y, bool on, bool disabled) {
    RECT track = { x, y, x + 34, y + 18 };
    fill_round(dc, track, 9, disabled ? C_CARD : (on ? C_ACCENT : RGB(38, 46, 58)),
               disabled ? C_BORDER : (on ? C_ACCENT : RGB(48, 58, 72)), 1);
    int kx = on ? x + 18 : x + 2;
    HBRUSH br = CreateSolidBrush(disabled ? C_DIM : (on ? RGB(8, 22, 18) : C_MUTED));
    HPEN pn = CreatePen(PS_SOLID, 1, disabled ? C_DIM : (on ? RGB(8, 22, 18) : C_MUTED));
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pn);
    Ellipse(dc, kx, y + 2, kx + 14, y + 16);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(br); DeleteObject(pn);
}

void draw_status_pill(HDC dc, RECT area, const std::wstring& label, int st) {
    COLORREF c = st == 0 ? C_ACCENT : (st == 1 ? C_AMBER : (st == 2 ? C_RED : C_DIM));
    COLORREF bg = st == 0 ? RGB(12, 40, 33) : (st == 1 ? RGB(46, 33, 12) : (st == 2 ? RGB(48, 18, 20) : RGB(26, 32, 42)));
    UINT w = text_w(dc, label, g_fChip) + 18;
    if (w > 74) w = 74;
    RECT r = { area.left, area.top + 10, area.left + static_cast<int>(w), area.top + 28 };
    fill_round(dc, r, 9, bg, bg, 1);
    draw_text(dc, label, r, g_fChip, c, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void draw_sidebar(HDC dc, int W, int H) {
    HBRUSH sb = CreateSolidBrush(C_SIDE);
    RECT sr = { 0, 0, SIDEW, H };
    FillRect(dc, &sr, sb);
    DeleteObject(sb);
    HPEN p = CreatePen(PS_SOLID, 1, C_LINE);
    HGDIOBJ op = SelectObject(dc, p);
    MoveToEx(dc, SIDEW, 0, nullptr); LineTo(dc, SIDEW, H);
    SelectObject(dc, op);
    DeleteObject(p);

    
    RECT logo = { 20, 22, 54, 56 };
    fill_round_grad(dc, logo, 10, RGB(52, 232, 182), RGB(28, 160, 200));
    draw_text(dc, L"RR", logo, g_fBrand, RGB(6, 18, 15), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    RECT tr = { 64, 20, SIDEW - 6, 42 };
    draw_text(dc, L"RobRun", tr, g_fBrand, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT sr2 = { 64, 40, SIDEW - 6, 58 };
    draw_text(dc, L"Spoofer 2.0", sr2, g_fSmall, C_MUTED, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    
    HPEN p2 = CreatePen(PS_SOLID, 1, C_LINE);
    HGDIOBJ o2 = SelectObject(dc, p2);
    MoveToEx(dc, 20, 76, nullptr); LineTo(dc, SIDEW - 20, 76);
    SelectObject(dc, o2);
    DeleteObject(p2);

    RECT h1 = { 20, 90, SIDEW - 12, 108 };
    draw_text(dc, L"STATUS DO SISTEMA", h1, g_fChip, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    struct SI { const wchar_t* label; std::wstring value; COLORREF col; };
    SI items[] = {
        { L"Privil\u00e9gio", g_elev ? L"Administrador" : L"Sem admin", g_elev ? C_ACCENT : C_AMBER },
        { L"Steam", g_steam_found ? L"Detectado" : L"N\u00e3o encontrado", g_steam_found ? C_ACCENT : C_DIM },
        { L"Rob Run", g_game_found ? L"Instalado" : L"N\u00e3o instalado", g_game_found ? C_ACCENT : C_DIM },
        { L"Easy Anti-Cheat", g_eac_found ? L"Presente" : L"Ausente", g_eac_found ? C_ACCENT : C_DIM },
        { L"Kernel spoof", g_optMap ? L"Ativado" : L"Desativado", g_optMap ? C_ACCENT : C_DIM },
        { L"Trace cleaner", g_optClean ? L"Ativado" : L"Desativado", g_optClean ? C_ACCENT : C_DIM },
    };
    int y = 116;
    for (const auto& it : items) {
        RECT lr = { 20, y, 120, y + 22 };
        draw_text(dc, it.label, lr, g_fSmall, C_MUTED, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        RECT vr = { 116, y, SIDEW - 14, y + 22 };
        draw_text(dc, it.value, vr, g_fSmall, it.col, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        y += 28;
    }

    
    RECT card = { 16, H - 126, SIDEW - 16, H - 20 };
    fill_round(dc, card, 10, C_CARD, C_BORDER, 1);
    RECT t1 = { card.left + 12, card.top + 10, card.right - 10, card.top + 30 };
    draw_text(dc, L"ORDEM CORRETA", t1, g_fChip, C_ACCENT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT t2 = { card.left + 12, card.top + 30, card.right - 10, card.bottom - 10 };
    draw_text(dc, L"1. Limpar e spoofar\n2. Reiniciar o PC\n3. Criar conta Steam nova\n4. Nunca logar a conta antiga", t2, g_fSmall, C_MUTED,
              DT_LEFT | DT_TOP | DT_WORDBREAK);
}

void draw_stats(HDC dc) {
    struct Stat { const wchar_t* label; std::wstring value; COLORREF accent; const wchar_t* sub; };
    std::wstring hwid = L"--", clean = L"--", kern = L"--", tstr = L"--";
    COLORREF kcol = C_DIM;
    const wchar_t* hsub = L"identificadores";
    const wchar_t* csub = L"traces removidos";
    const wchar_t* ksub = L"Kernel.sys";
    const wchar_t* tsub = L"dura\u00e7\u00e3o";
    if (g_state == ST_RUNNING) {
        hwid = L"..."; clean = L"..."; kern = L"RODANDO"; kcol = C_ACCENT; tstr = L"...";
    } else if (g_state == ST_DONE) {
        hwid = std::to_wstring(g_changes);
        clean = std::to_wstring(g_cleaned);
        bool ranK = false, kfail = false;
        for (const auto& r : g_rows) {
            if (r.kind == RK_DATA && r.item == L"Kernel.sys") { ranK = true; if (r.st == 2) kfail = true; }
        }
        if (ranK || g_rc == 0 || true) {
            if (g_optMap || ranK) { kern = kfail ? L"FALHOU" : L"OK"; kcol = kfail ? C_RED : C_ACCENT; }
        }
        wchar_t buf[32];
        std::swprintf(buf, 32, L"%.1fs", static_cast<double>(g_elapsed) / 1000.0);
        tstr = buf;
        (void)hsub; (void)csub; (void)ksub; (void)tsub;
    }
    Stat stats[4] = {
        { L"HWID ALTERADOS", hwid, C_ACCENT, L"identificadores" },
        { L"ARQUIVOS LIMPOS", clean, C_BLUE, L"traces removidos" },
        { L"KERNEL SPOOF", kern, kcol, L"Kernel.sys" },
        { L"TEMPO", tstr, C_AMBER, L"dura\u00e7\u00e3o" },
    };
    for (int i = 0; i < 4; ++i) {
        RECT r = rcStat[i];
        fill_round(dc, r, 12, C_CARD, C_BORDER, 1);
        
        RECT bar = { r.left, r.top + 14, r.left + 3, r.bottom - 14 };
        fill_round(dc, bar, 2, stats[i].accent, stats[i].accent, 1);
        RECT lr = { r.left + 16, r.top + 10, r.right - 12, r.top + 30 };
        draw_text(dc, stats[i].label, lr, g_fCardLbl, C_MUTED, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        RECT vr = { r.left + 16, r.top + 28, r.right - 12, r.top + 60 };
        COLORREF vc = stats[i].accent;
        if (g_state == ST_IDLE && stats[i].accent == C_AMBER) vc = C_DIM;
        draw_text(dc, stats[i].value, vr, g_fCardVal, vc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        RECT sbr = { r.left + 16, r.bottom - 22, r.right - 12, r.bottom - 6 };
        draw_text(dc, stats[i].sub, sbr, g_fSmall, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
}

void draw_tiles(HDC dc) {
    bool on[5] = { g_optMap, g_optUser, g_optClean, g_optVol, g_optRm };
    for (int i = 0; i < 5; ++i) {
        RECT r = rcTile[i];
        bool disabled = (i == 4 && !g_optClean) || g_state == ST_RUNNING;
        bool hov = g_hover == HV_TILE0 + i && !disabled;
        fill_round(dc, r, 11, hov ? C_CARD_HI : C_CARD, on[i] && !disabled ? RGB(32, 74, 64) : (hov ? C_MUTED : C_BORDER), 1);
        
        RECT tag = { r.left + 12, r.top + 14, r.left + 48, r.top + 50 };
        COLORREF tcol = disabled ? C_DIM : (on[i] ? C_ACCENT : C_MUTED);
        fill_round(dc, tag, 9, disabled ? RGB(24, 28, 36) : (on[i] ? RGB(12, 42, 34) : RGB(26, 32, 42)), tcol, 1);
        draw_text(dc, tileTag[i], tag, g_fTile, tcol, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        RECT tr = { r.left + 58, r.top + 12, r.right - 46, r.top + 32 };
        draw_text(dc, tileTitle[i], tr, g_fTile, disabled ? C_DIM : C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        RECT dr = { r.left + 58, r.top + 32, r.right - 14, r.top + 52 };
        draw_text(dc, tileDesc[i], dr, g_fTileSub, disabled ? C_DIM : C_MUTED, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        draw_toggle(dc, r.right - 46, r.top + 12, on[i], disabled);
        (void)on;
    }
}

void draw_table(HDC dc) {
    fill_round(dc, rcTable, 12, C_CARD, C_BORDER, 1);
    
    RECT hdr = { rcTable.left + 14, rcTable.top + 8, rcTable.right - 14, rcTable.top + 30 };
    RECT c1 = { hdr.left, hdr.top, hdr.left + 204, hdr.bottom };
    RECT c2 = { hdr.left + 214, hdr.top, hdr.left + 446, hdr.bottom };
    RECT c3 = { hdr.left + 454, hdr.top, hdr.left + 704, hdr.bottom };
    RECT c4 = { hdr.left + 714, hdr.top, hdr.right, hdr.bottom };
    draw_text(dc, L"ITEM", c1, g_fCol, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    draw_text(dc, L"ANTES", c2, g_fCol, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    draw_text(dc, L"DEPOIS", c3, g_fCol, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    draw_text(dc, L"STATUS", c4, g_fCol, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    HPEN pen = CreatePen(PS_SOLID, 1, C_LINE);
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, rcTable.left + 14, rcTable.top + 34, nullptr);
    LineTo(dc, rcTable.right - 14, rcTable.top + 34);
    SelectObject(dc, op);
    DeleteObject(pen);

    if (g_rows.empty()) {
        RECT er = rcView;
        er.top += 56;
        draw_text(dc, L"Nenhuma execu\u00e7\u00e3o ainda", er, g_fTile, C_MUTED, DT_CENTER | DT_TOP | DT_SINGLELINE);
        RECT er2 = { rcView.left, er.top + 24, rcView.right, er.top + 46 };
        draw_text(dc, L"Marque as opera\u00e7\u00f5es acima e clique em RODAR SPOOFER.", er2, g_fSmall, C_DIM, DT_CENTER | DT_TOP | DT_SINGLELINE);
        return;
    }

    int saved = SaveDC(dc);
    IntersectClipRect(dc, rcView.left, rcView.top, rcView.right, rcView.bottom);
    int y = rcView.top - g_scroll;
    for (const auto& row : g_rows) {
        int h = row_height(row);
        if (y + h >= rcView.top && y <= rcView.bottom) {
            if (row.kind == RK_SECTION) {
                RECT tr = { rcView.left, y + 6, rcView.right - 8, y + 26 };
                draw_text(dc, row.item, tr, g_fSec, C_ACCENT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                HPEN p = CreatePen(PS_SOLID, 1, C_LINE);
                HGDIOBJ o = SelectObject(dc, p);
                MoveToEx(dc, rcView.left, y + 28, nullptr);
                LineTo(dc, rcView.right - 6, y + 28);
                SelectObject(dc, o);
                DeleteObject(p);
            } else if (row.kind == RK_INFO) {
                RECT tr = { rcView.left + 4, y + 2, rcView.right - 8, y + 22 };
                draw_text(dc, row.after, tr, g_fSmall, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            } else {
                int x0 = rcView.left + 4;
                RECT ir = { x0, y + 2, x0 + 204, y + h - 4 };
                RECT br = { x0 + 214, y + 2, x0 + 446, y + h - 4 };
                RECT ar = { x0 + 454, y + 2, x0 + 704, y + h - 4 };
                RECT sr = { x0 + 714, y + 2, rcView.right - 4, y + h - 4 };
                draw_text(dc, row.item, ir, g_fCell, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                bool mono_b = row.before.size() >= 30;
                draw_text(dc, row.before, br, mono_b ? g_fMono : g_fSmall, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                bool mono_a = row.after.size() >= 30;
                COLORREF acol = row.st == 1 ? C_AMBER : (row.st == 2 ? C_RED : C_TEXT);
                if (row.after.find(L"n\u00e3o") != std::wstring::npos && row.st == 3) acol = C_DIM;
                draw_text(dc, row.after, ar, mono_a ? g_fMono : g_fSmall, acol, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                if (!row.status.empty()) draw_status_pill(dc, sr, row.status, row.st);
                HPEN p = CreatePen(PS_SOLID, 1, C_LINE);
                HGDIOBJ o = SelectObject(dc, p);
                MoveToEx(dc, rcView.left, y + h - 1, nullptr);
                LineTo(dc, rcView.right - 6, y + h - 1);
                SelectObject(dc, o);
                DeleteObject(p);
            }
        }
        y += h;
    }
    RestoreDC(dc, saved);

    int vh = rcView.bottom - rcView.top;
    if (g_content_h > vh) {
        int sbx = rcView.right + 4;
        RECT track = { sbx, rcView.top, sbx + 4, rcView.bottom };
        fill_round(dc, track, 2, RGB(24, 30, 38), RGB(24, 30, 38), 1);
        int thumbH = (vh * vh) / g_content_h;
        if (thumbH < 22) thumbH = 22;
        int maxScroll = g_content_h - vh;
        int ty = rcView.top + ((vh - thumbH) * (maxScroll > 0 ? g_scroll : 0)) / (maxScroll > 0 ? maxScroll : 1);
        RECT thumb = { sbx, ty, sbx + 4, ty + thumbH };
        fill_round(dc, thumb, 2, C_DIM, C_DIM, 1);
    }
}

void draw_all(HDC dc, int W, int H) {
    HBRUSH bg = CreateSolidBrush(C_BG);
    RECT full = { 0, 0, W, H };
    FillRect(dc, &full, bg);
    DeleteObject(bg);

    draw_sidebar(dc, W, H);

    
    RECT title = { CX, 16, CR - 200, 50 };
    draw_text(dc, L"Dashboard", title, g_fPage, C_TEXT, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT sub = { CX, 48, CR - 200, 68 };
    draw_text(dc, L"Rota\u00e7\u00e3o de identidade do sistema e limpeza de traces \u00b7 Rob Run / Easy Anti-Cheat", sub, g_fSub, C_MUTED,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    
    {
        RECT r = rcChip;
        COLORREF bgc = g_elev ? RGB(11, 35, 29) : RGB(40, 30, 12);
        COLORREF brd = g_elev ? RGB(21, 84, 67) : RGB(104, 73, 19);
        COLORREF tx = g_elev ? C_ACCENT : C_AMBER;
        fill_round(dc, r, 15, bgc, brd, 1);
        RECT dot = { r.left + 12, r.top + 10, r.left + 22, r.top + 20 };
        HBRUSH db = CreateSolidBrush(tx);
        HGDIOBJ ob = SelectObject(dc, db);
        HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, dot.left, dot.top, dot.right, dot.bottom);
        SelectObject(dc, ob); SelectObject(dc, op);
        DeleteObject(db);
        RECT tr2 = { r.left + 28, r.top, r.right - 10, r.bottom };
        draw_text(dc, g_elev ? L"ADMIN OK" : L"SEM ADMIN \u00b7 UAC AO RODAR", tr2, g_fChip, tx, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    draw_stats(dc);

    
    RECT ops = { CX, 174, CR, 192 };
    draw_text(dc, L"OPERA\u00c7\u00d5ES", ops, g_fH2, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    draw_tiles(dc);

    bool running = g_state == ST_RUNNING;

    
    {
        RECT r = rcRun;
        bool hov = g_hover == HV_RUN && !running;
        if (running) {
            fill_round(dc, r, 12, RGB(15, 62, 52), RGB(22, 90, 74), 1);
            draw_text(dc, L"EXECUTANDO...", r, g_fBtn, RGB(140, 226, 198), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else {
            fill_round_grad(dc, r, 12, hov ? RGB(72, 240, 192) : C_ACCENT, hov ? RGB(40, 190, 224) : RGB(30, 168, 205));
            
            POINT tri[3] = { { r.left + 26, r.top + 19 }, { r.left + 26, r.top + 33 }, { r.left + 38, r.top + 26 } };
            HBRUSH tb = CreateSolidBrush(RGB(6, 20, 16));
            HGDIOBJ ob = SelectObject(dc, tb);
            HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
            Polygon(dc, tri, 3);
            SelectObject(dc, ob); SelectObject(dc, op);
            DeleteObject(tb);
            RECT tx = { r.left + 48, r.top, r.right - 10, r.bottom };
            draw_text(dc, L"RODAR SPOOFER", tx, g_fBtn, RGB(6, 20, 16), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
    }
    auto ghost = [&](RECT r, const wchar_t* label, int hv) {
        bool hov = g_hover == hv && !running;
        fill_round(dc, r, 12, hov ? C_CARD_HI : C_CARD, hov ? C_MUTED : C_BORDER, 1);
        draw_text(dc, label, r, g_fTile, running ? C_DIM : (hov ? C_TEXT : C_MUTED), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    };
    ghost(rcSelf, L"SELFTEST", HV_SELF);
    ghost(rcOpen, L"ABRIR RELAT\u00d3RIO", HV_OPEN);

    
    {
        RECT st = { rcOpen.right + 16, 356, CR, 408 };
        std::wstring s;
        COLORREF c = C_MUTED;
        if (g_state == ST_IDLE) s = L"Pronto";
        else if (g_state == ST_RUNNING) { s = L"Executando..."; c = C_ACCENT; }
        else {
            wchar_t buf[96];
            std::swprintf(buf, 96, L"%ls \u00b7 %.1fs", g_rc == 0 ? L"Conclu\u00eddo" : L"Falhou",
                          static_cast<double>(g_elapsed) / 1000.0);
            s = buf;
            c = g_rc == 0 ? C_ACCENT : C_RED;
        }
        draw_text(dc, s, st, g_fTile, c, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }

    
    fill_round(dc, rcProg, 2, RGB(24, 30, 38), RGB(24, 30, 38), 1);
    if (running) {
        int bw = rcProg.right - rcProg.left;
        int seg = bw / 5;
        int x = rcProg.left + (bw - seg) * (g_phase % 100) / 100;
        RECT h = { x, rcProg.top, x + seg, rcProg.bottom };
        fill_round(dc, h, 2, C_ACCENT, C_ACCENT, 1);
    } else if (g_state == ST_DONE) {
        fill_round(dc, rcProg, 2, g_rc == 0 ? C_ACCENT : C_RED, g_rc == 0 ? C_ACCENT : C_RED, 1);
    }

    
    RECT det = { CX, 436, CR, 456 };
    draw_text(dc, L"DETALHES DA EXECU\u00c7\u00c3O", det, g_fH2, C_DIM, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    {
        std::wstring summ;
        COLORREF sc = C_MUTED;
        if (g_state == ST_IDLE) summ = L"aguardando execu\u00e7\u00e3o";
        else if (g_state == ST_RUNNING) { summ = L"aplicando altera\u00e7\u00f5es..."; sc = C_ACCENT; }
        else {
            wchar_t buf[128];
            if (g_optUser && (g_optClean || g_cleaned > 0))
                std::swprintf(buf, 128, L"%d HWID \u00b7 %d arquivo(s) limpo(s)", g_changes, g_cleaned);
            else if (g_optUser)
                std::swprintf(buf, 128, L"%d HWID rotacionado(s)", g_changes);
            else if (g_optClean)
                std::swprintf(buf, 128, L"%d arquivo(s) limpo(s)", g_cleaned);
            else
                std::swprintf(buf, 128, L"%ls", g_rc == 0 ? L"conclu\u00eddo" : L"falhou");
            summ = buf;
            sc = g_rc == 0 ? C_ACCENT : C_RED;
        }
        RECT sr = { CR - 340, 436, CR, 456 };
        draw_text(dc, summ, sr, g_fSmall, sc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    draw_table(dc);

    
    RECT fr = { CX, H - 32, CR, H - 12 };
    draw_text(dc, L"Relat\u00f3rio completo: " + sp::gui_report_path(), fr, g_fSmall, C_DIM,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
    RECT fr2 = { CR - 150, H - 32, CR, H - 12 };
    draw_text(dc, L"Rob Run \u00b7 v2.0", fr2, g_fSmall, C_DIM, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

void paint(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT cr;
    GetClientRect(hwnd, &cr);
    int w = cr.right - cr.left, h = cr.bottom - cr.top;
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, w, h);
    HGDIOBJ ob = SelectObject(mem, bmp);
    draw_all(mem, w, h);
    BitBlt(dc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, ob);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}



void CALLBACK line_cb(const wchar_t* line) {
    if (!g_hwnd || !line) return;
    SendMessageW(g_hwnd, WM_APP + 1, 0, reinterpret_cast<LPARAM>(line));
}

struct RunCtx { bool map, user, vol, clean, rm, selftest; };

DWORD WINAPI worker_proc(LPVOID param) {
    RunCtx* ctx = static_cast<RunCtx*>(param);
    int rc = sp::run_pipeline(ctx->map, ctx->user, ctx->vol, ctx->clean, ctx->rm, ctx->selftest, &line_cb);
    delete ctx;
    if (g_hwnd) PostMessageW(g_hwnd, WM_APP + 2, static_cast<WPARAM>(rc), 0);
    return 0;
}

void start_run(bool selftest) {
    if (g_state == ST_RUNNING) return;
    if (!selftest && !g_elev) {
        std::wstring extra;
        extra += g_optMap ? L"--opt-map " : L"--opt-nomap ";
        extra += g_optUser ? L"--opt-user " : L"--opt-nouser ";
        extra += g_optVol ? L"--opt-vol " : L"--opt-novol ";
        extra += g_optClean ? L"--opt-clean " : L"--opt-noclean ";
        extra += g_optRm ? L"--opt-rmgame " : L"--opt-normgame ";
        if (sp::gui_launch_elevated(extra) == 0) {
            PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
        } else {
            add_data(L"Eleva\u00e7\u00e3o", L"", L"UAC cancelado ou recusado", 2, L"ERRO");
            InvalidateRect(g_hwnd, nullptr, FALSE);
        }
        return;
    }
    g_rows.clear();
    g_scroll = 0;
    g_content_h = 0;
    g_changes = 0;
    g_cleaned = 0;
    g_phase = 0;
    g_rc = 0;
    g_state = ST_RUNNING;
    g_t0 = GetTickCount64();
    SetTimer(g_hwnd, 1, 33, nullptr);
    RunCtx* ctx = new RunCtx();
    if (selftest) {
        ctx->map = ctx->user = ctx->vol = ctx->clean = ctx->rm = false;
        ctx->selftest = true;
    } else {
        ctx->map = g_optMap;
        ctx->user = g_optUser;
        ctx->vol = g_optVol;
        ctx->clean = g_optClean || g_optRm;
        ctx->rm = g_optRm && g_optClean;
        ctx->selftest = false;
    }
    HANDLE th = CreateThread(nullptr, 0, worker_proc, ctx, 0, nullptr);
    if (!th) {
        delete ctx;
        g_state = ST_DONE;
        g_rc = 1;
        g_elapsed = 0;
        KillTimer(g_hwnd, 1);
        add_data(L"Thread", L"", L"n\u00e3o foi poss\u00edvel iniciar a execu\u00e7\u00e3o", 2, L"ERRO");
    } else {
        CloseHandle(th);
    }
    InvalidateRect(g_hwnd, nullptr, FALSE);
}



int hit_tile(POINT pt) {
    for (int i = 0; i < 5; ++i) {
        if (i == 4 && !g_optClean) continue;
        if (PtInRect(&rcTile[i], pt)) return i;
    }
    return -1;
}

void toggle_tile(int i) {
    if (i == 0) g_optMap = !g_optMap;
    else if (i == 1) g_optUser = !g_optUser;
    else if (i == 2) g_optClean = !g_optClean;
    else if (i == 3) g_optVol = !g_optVol;
    else if (i == 4 && g_optClean) g_optRm = !g_optRm;
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        g_hwnd = hwnd;
        init_gdi();
        layout();
        g_elev = sp::gui_is_elevated();
        detect_environment();
        if (g_autorun) PostMessageW(hwnd, WM_APP + 3, 0, 0);
        if (g_demo) PostMessageW(hwnd, WM_APP + 4, 0, 0);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paint(hwnd);
        return 0;
    case WM_TIMER:
        if (wp == 1 && g_state == ST_RUNNING) {
            g_phase = (g_phase + 2) % 120;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_MOUSEMOVE: {
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        int hv = HV_NONE;
        if (g_state != ST_RUNNING) {
            if (PtInRect(&rcRun, pt)) hv = HV_RUN;
            else if (PtInRect(&rcSelf, pt)) hv = HV_SELF;
            else if (PtInRect(&rcOpen, pt)) hv = HV_OPEN;
            else { int i = hit_tile(pt); if (i >= 0) hv = HV_TILE0 + i; }
        }
        if (hv != g_hover) { g_hover = hv; InvalidateRect(hwnd, nullptr, FALSE); }
        TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_hover != HV_NONE) { g_hover = HV_NONE; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && g_hover != HV_NONE) { SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE; }
        break;
    case WM_LBUTTONUP: {
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        if (g_state == ST_RUNNING) return 0;
        if (PtInRect(&rcRun, pt)) { start_run(false); return 0; }
        if (PtInRect(&rcSelf, pt)) { start_run(true); return 0; }
        if (PtInRect(&rcOpen, pt)) {
            std::wstring rep = sp::gui_report_path();
            if (GetFileAttributesW(rep.c_str()) != INVALID_FILE_ATTRIBUTES) {
                ShellExecuteW(nullptr, L"open", rep.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            } else {
                add_info(L"  Nenhum relat\u00f3rio ainda \u00b7 rode o spoofer primeiro");
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        int i = hit_tile(pt);
        if (i >= 0) toggle_tile(i);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        int vh = rcView.bottom - rcView.top;
        int maxScroll = g_content_h > vh ? g_content_h - vh : 0;
        g_scroll -= (delta / 120) * 76;
        if (g_scroll < 0) g_scroll = 0;
        if (g_scroll > maxScroll) g_scroll = maxScroll;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_APP + 1: {
        const wchar_t* line = reinterpret_cast<const wchar_t*>(lp);
        if (line) {
            std::wstring s = line;
            size_t pos = 0;
            while (pos <= s.size()) {
                size_t nl = s.find(L'\n', pos);
                if (nl == std::wstring::npos) { parse_line(s.substr(pos)); break; }
                parse_line(s.substr(pos, nl - pos));
                pos = nl + 1;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_APP + 2:
        g_rc = static_cast<int>(wp);
        g_elapsed = GetTickCount64() - g_t0;
        g_state = ST_DONE;
        KillTimer(hwnd, 1);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_APP + 3:
        start_run(false);
        return 0;
    case WM_APP + 4: {
        const wchar_t* sample[] = {
            L"== limpando traces (Kefir / EAC / Steam) ==",
            L"clean LocalLow\\Kefir: 12 arquivo(s) removido(s)",
            L"clean Local\\Kefir: 3 arquivo(s) removido(s)",
            L"clean reg HKCU\\Software\\Kefir: chave removida",
            L"clean steam: 4 arquivo(s) \u00b7 caches/userdata do app 4262460",
            L"clean prefetch: 3 entrada(s) removida(s)",
            L"[clean] cleaned=24 failed=0",
            L"== mapeando Kernel.sys ==",
            L"kernel: OK",
            L"== user-mode HWID ==",
            L"guid MachineGuid: 84733BF3-2C55-4A0E-9F81-6C3D1E7A0B42 -> C1A9E430-77B2-4E51-9D0C-58F2A4B61E77",
            L"guid HwProfileGuid: {65712ddf-04e0-4a8e-9f6a-9b8f1b4f5a6d} -> {2f2c8f61-3a8d-4c7e-9f1e-6b7d9c0a1e2f}",
            L"multi ComputerHardwareIds: 3 guids rotated",
            L"binary SusClientIdValidation: rotated 68 bytes",
            L"edid UID264: patched 256 bytes",
            L"edid UID268: patched 256 bytes",
            L"nic Realtek PCIe GbE Family Controller: NetworkAddress=00E04C8A1F3B",
            L"smbios: SMBiosData removed",
            L"service winmgmt stopped",
            L"missing PingID",
            L"[user] changes=10",
            L"user: OK",
        };
        for (const wchar_t* s : sample) parse_line(s);
        g_state = ST_DONE;
        g_rc = 0;
        g_elapsed = 1840;
        {
            int vh = rcView.bottom - rcView.top;
            int maxScroll = g_content_h > vh ? g_content_h - vh : 0;
            g_scroll = maxScroll > 330 ? 330 : maxScroll;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        g_hwnd = nullptr;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void set_dark_title(HWND hwnd) {
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    typedef HRESULT (WINAPI* PFN_DWM)(HWND, DWORD, LPCVOID, DWORD);
    PFN_DWM fn = reinterpret_cast<PFN_DWM>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
    if (fn) {
        BOOL dark = TRUE;
        fn(hwnd, 20, &dark, sizeof(dark));
        fn(hwnd, 19, &dark, sizeof(dark));
    }
}

} 

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    SetProcessDPIAware();

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool guiForced = false, anyCli = false;
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            std::wstring a = argv[i];
            if (a == L"--gui" || a == L"--autorun") guiForced = true;
            if (a == L"--autorun") g_autorun = true;
            if (a == L"--demo") { guiForced = true; g_demo = true; }
            if (a == L"--selftest" || a == L"--map" || a == L"--user" || a == L"--volume" ||
                a == L"--clean" || a == L"--remove-game" || a == L"--rr-worker" ||
                a == L"--pause" || a == L"--elevated") anyCli = true;
            if (a == L"--opt-map") g_optMap = true;
            else if (a == L"--opt-nomap") g_optMap = false;
            else if (a == L"--opt-user") g_optUser = true;
            else if (a == L"--opt-nouser") g_optUser = false;
            else if (a == L"--opt-vol") g_optVol = true;
            else if (a == L"--opt-novol") g_optVol = false;
            else if (a == L"--opt-clean") g_optClean = true;
            else if (a == L"--opt-noclean") g_optClean = false;
            else if (a == L"--opt-rmgame") g_optRm = true;
            else if (a == L"--opt-normgame") g_optRm = false;
        }
    }
    if (anyCli && !guiForced) {
        AttachConsole(ATTACH_PARENT_PROCESS);
        int rc = cli_wmain(argc, argv);
        if (argv) LocalFree(argv);
        return rc;
    }
    if (argv) LocalFree(argv);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"RRSpooferWnd";
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT wr = { 0, 0, CW, CH };
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - ww) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - wh) / 2;
    HWND hwnd = CreateWindowExW(0, L"RRSpooferWnd", L"RobRun Spoofer", style,
        sx > 0 ? sx : 0, sy > 0 ? sy : 0, ww, wh, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) return 1;
    set_dark_title(hwnd);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
