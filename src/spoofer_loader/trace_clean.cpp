#include "trace_clean.hpp"

#include <windows.h>
#include <winreg.h>
#include <tlhelp32.h>
#include <string>
#include <vector>
#include <algorithm>

namespace sp_clean {
namespace {

std::wstring g_report;
unsigned g_removed = 0;
unsigned g_failed = 0;
LogFn g_on_line = nullptr;

void emit(const std::wstring& line) {
    g_report += line;
    g_report += L"\n";
    if (g_on_line) g_on_line(line.c_str());
}

std::wstring lower(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}

bool contains_ci(const std::wstring& hay, const wchar_t* needle) {
    return lower(hay).find(lower(needle)) != std::wstring::npos;
}

std::wstring env_dir(const wchar_t* name) {
    wchar_t buf[MAX_PATH * 2]{};
    DWORD n = GetEnvironmentVariableW(name, buf, MAX_PATH * 2);
    if (!n || n >= MAX_PATH * 2) return {};
    return std::wstring(buf, n);
}

std::wstring long_path(const std::wstring& p) {
    if (p.size() >= 4 && p[0] == L'\\' && p[1] == L'\\' && p[2] == L'?' ) return p;
    if (p.size() >= 2 && p[1] == L':') return L"\\\\?\\" + p;
    return p;
}

void clear_attrs(const std::wstring& p) {
    SetFileAttributesW(long_path(p).c_str(), FILE_ATTRIBUTE_NORMAL);
}

bool path_exists(const std::wstring& p) {
    DWORD a = GetFileAttributesW(long_path(p).c_str());
    return a != INVALID_FILE_ATTRIBUTES;
}

bool is_dir(const std::wstring& p) {
    DWORD a = GetFileAttributesW(long_path(p).c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

bool delete_one(const std::wstring& p) {
    clear_attrs(p);
    if (DeleteFileW(long_path(p).c_str())) return true;
    DWORD e = GetLastError();
    return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND;
}


bool remove_tree(const std::wstring& root) {
    if (!path_exists(root)) return true;
    if (!is_dir(root)) return delete_one(root);

    std::wstring pat = long_path(root) + L"\\*";
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            std::wstring child = root + L"\\" + fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                remove_tree(child);
            } else {
                if (!delete_one(child)) {
                    clear_attrs(child);
                    delete_one(child);
                }
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    clear_attrs(root);
    if (!RemoveDirectoryW(long_path(root).c_str())) {
        
        return !path_exists(root);
    }
    return true;
}

void count_tree(const std::wstring& root, unsigned& files) {
    if (!path_exists(root)) return;
    if (!is_dir(root)) { ++files; return; }
    std::wstring pat = long_path(root) + L"\\*";
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring child = root + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) count_tree(child, files);
        else ++files;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

void del_tree_report(const std::wstring& path, const std::wstring& label) {
    if (!path_exists(path)) return;
    unsigned files = 0;
    count_tree(path, files);
    bool ok = remove_tree(path);
    if (ok) {
        g_removed += files ? files : 1;
        emit(L"clean " + label + L": " + std::to_wstring(files) + L" arquivo(s) removido(s)");
    } else {
        ++g_failed;
        emit(L"clean fail " + label + L": em uso / acesso negado");
    }
}

void del_file_report(const std::wstring& path, const std::wstring& label) {
    if (!path_exists(path)) return;
    if (delete_one(path)) {
        ++g_removed;
        emit(L"clean " + label + L": removido");
    } else {
        ++g_failed;
        emit(L"clean fail " + label + L": em uso / acesso negado");
    }
}


unsigned sweep_dir(const std::wstring& dir, const std::vector<std::wstring>& prefixes, unsigned& failed) {
    unsigned removed = 0;
    if (!is_dir(dir)) return 0;
    std::wstring pat = long_path(dir) + L"\\*";
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring name = fd.cFileName;
        bool match = false;
        for (const auto& p : prefixes) {
            if (name.size() >= p.size() && _wcsnicmp(name.c_str(), p.c_str(), p.size()) == 0) { match = true; break; }
        }
        if (!match) continue;
        std::wstring child = dir + L"\\" + name;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            unsigned files = 0;
            count_tree(child, files);
            if (remove_tree(child)) removed += files ? files : 1;
            else ++failed;
        } else {
            clear_attrs(child);
            if (DeleteFileW(long_path(child).c_str())) ++removed;
            else ++failed;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return removed;
}



void find_dirs(const std::wstring& dir, const std::vector<std::wstring>& needles,
               std::vector<std::wstring>& out, int depth) {
    if (depth > 6 || !is_dir(dir)) return;
    std::wstring pat = long_path(dir) + L"\\*";
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        std::wstring name = fd.cFileName;
        std::wstring child = dir + L"\\" + name;
        std::wstring lname = lower(name);
        bool hit = false;
        for (const auto& n : needles) if (lname == lower(n)) { hit = true; break; }
        if (hit) { out.push_back(child); continue; }
        find_dirs(child, needles, out, depth + 1);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

void del_reg_tree(HKEY root, const std::wstring& subkey, const std::wstring& label) {
    HKEY k = nullptr;
    if (RegOpenKeyExW(root, subkey.c_str(), 0, KEY_READ, &k) != ERROR_SUCCESS) return;
    RegCloseKey(k);
    LONG rc = RegDeleteTreeW(root, subkey.c_str());
    if (rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND) {
        ++g_removed;
        emit(L"clean " + label + L": chave removida");
    } else {
        ++g_failed;
        emit(L"clean fail " + label + L": erro " + std::to_wstring(rc));
    }
}

std::wstring rot13(const std::wstring& s) {
    std::wstring o = s;
    for (auto& c : o) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(L'A' + (c - L'A' + 13) % 26);
        else if (c >= L'a' && c <= L'z') c = static_cast<wchar_t>(L'a' + (c - L'a' + 13) % 26);
    }
    return o;
}


unsigned delete_matching_values_rot13(HKEY key, const std::vector<std::wstring>& needles) {
    std::vector<std::wstring> names;
    DWORD idx = 0;
    for (;;) {
        wchar_t name[1024];
        DWORD len = 1024;
        LONG rc = RegEnumValueW(key, idx++, name, &len, nullptr, nullptr, nullptr, nullptr);
        if (rc == ERROR_NO_MORE_ITEMS) break;
        if (rc != ERROR_SUCCESS) continue;
        std::wstring low = lower(rot13(name));
        for (const auto& nd : needles) {
            if (low.find(nd) != std::wstring::npos) { names.push_back(name); break; }
        }
    }
    unsigned n = 0;
    for (const auto& nm : names) if (RegDeleteValueW(key, nm.c_str()) == ERROR_SUCCESS) ++n;
    return n;
}



unsigned delete_matching_values(HKEY key, const std::vector<std::wstring>& needles) {
    std::vector<std::wstring> names;
    DWORD idx = 0;
    for (;;) {
        wchar_t name[1024];
        DWORD len = 1024;
        LONG rc = RegEnumValueW(key, idx++, name, &len, nullptr, nullptr, nullptr, nullptr);
        if (rc == ERROR_NO_MORE_ITEMS) break;
        if (rc != ERROR_SUCCESS) continue;
        std::wstring low = lower(name);
        for (const auto& nd : needles) {
            if (low.find(nd) != std::wstring::npos) { names.push_back(name); break; }
        }
    }
    unsigned n = 0;
    for (const auto& nm : names) if (RegDeleteValueW(key, nm.c_str()) == ERROR_SUCCESS) ++n;
    return n;
}

std::wstring read_reg_sz(HKEY root, const wchar_t* subkey, const wchar_t* name) {
    HKEY k = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return {};
    wchar_t buf[MAX_PATH * 2]{};
    DWORD type = 0, sz = sizeof(buf);
    LONG rc = RegQueryValueExW(k, name, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &sz);
    RegCloseKey(k);
    if (rc != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return {};
    return std::wstring(buf);
}

std::vector<std::wstring> steam_libraries() {
    std::vector<std::wstring> libs;
    std::wstring root = read_reg_sz(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath");
    if (root.empty()) root = read_reg_sz(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath");
    if (root.empty()) root = read_reg_sz(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath");
    if (root.empty() && path_exists(L"C:\\Program Files (x86)\\Steam\\steam.exe")) root = L"C:\\Program Files (x86)\\Steam";
    if (root.empty()) return libs;
    for (auto& c : root) if (c == L'/') c = L'\\';
    libs.push_back(root);
    
    std::wstring vdf = root + L"\\steamapps\\libraryfolders.vdf";
    HANDLE h = CreateFileW(vdf.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return libs;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0 || sz.QuadPart > (4ll << 20)) { CloseHandle(h); return libs; }
    std::string raw(static_cast<size_t>(sz.QuadPart), '\0');
    DWORD got = 0;
    BOOL ok = ReadFile(h, &raw[0], static_cast<DWORD>(raw.size()), &got, nullptr);
    CloseHandle(h);
    if (!ok) return libs;
    raw.resize(got);
    std::string low = raw;
    for (auto& c : low) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    size_t pos = 0;
    while ((pos = low.find("\"path\"", pos)) != std::string::npos) {
        size_t q1 = raw.find('"', pos + 6);
        if (q1 == std::string::npos) break;
        size_t q2 = raw.find('"', q1 + 1);
        if (q2 == std::string::npos) break;
        std::string seg = raw.substr(q1 + 1, q2 - q1 - 1);
        pos = q2 + 1;
        
        std::wstring w;
        for (size_t i = 0; i < seg.size(); ++i) {
            if (seg[i] == '\\' && i + 1 < seg.size() && seg[i + 1] == '\\') { w.push_back(L'\\'); ++i; }
            else w.push_back(static_cast<wchar_t>(static_cast<unsigned char>(seg[i])));
        }
        for (auto& c : w) if (c == L'/') c = L'\\';
        if (!w.empty() && w.back() == L'\\') w.pop_back();
        if (w.empty()) continue;
        bool dup = false;
        for (const auto& l : libs) if (_wcsicmp(l.c_str(), w.c_str()) == 0) { dup = true; break; }
        if (!dup && path_exists(w + L"\\steamapps")) libs.push_back(w);
    }
    return libs;
}





void clean_steam_accounts(const std::vector<std::wstring>& libs) {
    if (libs.empty()) return;
    const std::wstring root = libs[0];
    unsigned files = 0, failed = 0;

    std::wstring userdata = root + L"\\userdata";
    if (is_dir(userdata)) {
        WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW((long_path(userdata) + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
                if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
                std::wstring p = userdata + L"\\" + fd.cFileName;
                unsigned n = 0; count_tree(p, n);
                if (remove_tree(p)) files += n ? n : 1; else ++failed;
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }

    const wchar_t* cfg_files[] = {
        L"\\config\\loginusers.vdf", L"\\config\\config.vdf", L"\\registry.vdf"
    };
    for (const wchar_t* f : cfg_files) {
        std::wstring p = root + f;
        if (!path_exists(p)) continue;
        clear_attrs(p);
        if (DeleteFileW(long_path(p).c_str())) ++files; else ++failed;
    }
    const wchar_t* cfg_dirs[] = {
        L"\\config\\avatarcache", L"\\logs", L"\\appcache"
    };
    for (const wchar_t* d : cfg_dirs) {
        std::wstring p = root + d;
        if (!path_exists(p)) continue;
        unsigned n = 0; count_tree(p, n);
        if (remove_tree(p)) files += n ? n : 1; else ++failed;
    }

    
    
    std::wstring local = env_dir(L"LOCALAPPDATA");
    if (!local.empty()) {
        std::wstring hc = local + L"\\Steam\\htmlcache";
        if (path_exists(hc)) {
            unsigned n = 0; count_tree(hc, n);
            if (remove_tree(hc)) files += n ? n : 1; else ++failed;
        }
        std::wstring lv = local + L"\\Steam\\local.vdf";
        if (path_exists(lv)) {
            clear_attrs(lv);
            if (DeleteFileW(long_path(lv).c_str())) ++files; else ++failed;
        }
    }

    
    del_reg_tree(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\ActiveProcess", L"reg Steam\\ActiveProcess");
    del_reg_tree(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\Apps", L"reg Steam\\Apps");
    del_reg_tree(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\Users", L"reg Steam\\Users");
    {
        HKEY k = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", 0, KEY_READ | KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
            static const wchar_t* vals[] = {
                L"AutoLoginUser", L"RememberPassword", L"LastGameNameUsed",
                L"SkipGameLaunch", L"PseudoLiveHooks"
            };
            unsigned n = 0;
            for (const wchar_t* v : vals) if (RegDeleteValueW(k, v) == ERROR_SUCCESS) ++n;
            if (n) {
                g_removed += n;
                emit(L"clean reg Steam: " + std::to_wstring(n) + L" valor(es) de login removido(s)");
            }
            RegCloseKey(k);
        }
    }

    g_removed += files;
    g_failed += failed;
    if (files || failed) {
        emit(L"clean steam conta: " + std::to_wstring(files) + L" arquivo(s) removido(s)" +
             (failed ? L" - " + std::to_wstring(failed) + L" travado(s)" : L""));
    } else {
        emit(L"clean steam conta: nada encontrado");
    }
}

void clean_steam(bool remove_game) {
    auto libs = steam_libraries();
    if (libs.empty()) {
        emit(L"clean steam: instalacao nao encontrada (pulado)");
        return;
    }
    clean_steam_accounts(libs);
    unsigned files = 0, failed = 0;
    for (const auto& lib : libs) {
        const std::wstring apps = lib + L"\\steamapps";
        const wchar_t* cache_dirs[] = {
            L"\\shadercache\\4262460",
            L"\\downloading\\4262460",
            L"\\temp\\4262460",
        };
        for (const wchar_t* c : cache_dirs) {
            std::wstring p = apps + c;
            if (path_exists(p)) {
                unsigned n = 0; count_tree(p, n);
                if (remove_tree(p)) files += n ? n : 1; else ++failed;
            }
        }
        const wchar_t* game_dirs[] = { L"\\common\\Rob Run", L"\\common\\ROB RUN", L"\\common\\RobRun" };
        for (const wchar_t* g : game_dirs) {
            std::wstring p = apps + g;
            if (!path_exists(p)) continue;
            if (remove_game) {
                unsigned n = 0; count_tree(p, n);
                if (remove_tree(p)) files += n ? n : 1; else ++failed;
            } else {
                
                std::vector<std::wstring> pref = { L"Player.log", L"Player-prev.log", L"settings_", L"RobRunCrash", L"crash", L"*.log" };
                files += sweep_dir(p, pref, failed);
                files += sweep_dir(p + L"\\logs", pref, failed);
            }
        }
        
        if (remove_game) {
            std::wstring acf = apps + L"\\appmanifest_4262460.acf";
            if (path_exists(acf)) {
                clear_attrs(acf);
                if (DeleteFileW(acf.c_str())) ++files; else ++failed;
            }
            std::wstring depot = apps + L"\\depotcache";
            if (is_dir(depot)) {
                WIN32_FIND_DATAW fd{};
                HANDLE h = FindFirstFileW((depot + L"\\4262460_*.manifest").c_str(), &fd);
                if (h != INVALID_HANDLE_VALUE) {
                    do {
                        std::wstring f = depot + L"\\" + fd.cFileName;
                        clear_attrs(f);
                        if (DeleteFileW(f.c_str())) ++files; else ++failed;
                    } while (FindNextFileW(h, &fd));
                    FindClose(h);
                }
            }
            
            del_reg_tree(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam\\Apps\\4262460", L"reg Steam\\Apps\\4262460 (HKLM)");
            del_reg_tree(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam\\Apps\\4262460", L"reg Steam\\Apps\\4262460 (WOW64)");
            del_reg_tree(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 4262460", L"reg Uninstall Steam App 4262460");
            del_reg_tree(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 4262460", L"reg Uninstall Steam App 4262460 (WOW64)");
            
        }
    }
    
    std::wstring userdata = libs[0] + L"\\userdata";
    if (is_dir(userdata)) {
        std::wstring pat = userdata + L"\\*";
        WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW(pat.c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
                if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
                std::wstring p = userdata + L"\\" + fd.cFileName + L"\\4262460";
                if (path_exists(p)) {
                    unsigned n = 0; count_tree(p, n);
                    if (remove_tree(p)) files += n ? n : 1; else ++failed;
                }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
    g_removed += files;
    g_failed += failed;
    std::wstring what = remove_game ? L"caches + jogo (reinstalar via Steam)" : L"caches/userdata do app 4262460";
    if (files || failed) {
        emit(L"clean steam: " + std::to_wstring(files) + L" arquivo(s) Â· " + what +
             (failed ? L" Â· " + std::to_wstring(failed) + L" travado(s)" : L""));
    } else {
        emit(L"clean steam: nada para limpar");
    }
}

void clean_game_data() {
    const std::wstring profile = env_dir(L"USERPROFILE");
    const std::wstring local = env_dir(L"LOCALAPPDATA");
    const std::wstring roaming = env_dir(L"APPDATA");
    const std::wstring temp = env_dir(L"TEMP");
    const std::wstring windir = env_dir(L"WINDIR");
    const std::wstring programdata = env_dir(L"ProgramData");
    const std::wstring localappdata_low = profile + L"\\AppData\\LocalLow";

    
    if (!localappdata_low.empty()) {
        const wchar_t* low_names[] = { L"Kefir", L"ROB RUN", L"RobRun", L"Rob Run" };
        for (const wchar_t* n : low_names) {
            std::wstring p = localappdata_low + L"\\" + n;
            if (path_exists(p)) del_tree_report(p, std::wstring(L"LocalLow\\") + n);
        }
    }
    if (!local.empty()) {
        del_tree_report(local + L"\\Kefir", L"Local\\Kefir");
        del_tree_report(local + L"\\ROB RUN", L"Local\\ROB RUN");
        del_tree_report(local + L"\\RobRun", L"Local\\RobRun");
        del_tree_report(local + L"\\EasyAntiCheat", L"Local\\EasyAntiCheat");
        del_tree_report(local + L"\\Sentry", L"Local\\Sentry");
        del_tree_report(local + L"\\EpicOnlineServices", L"Local\\EpicOnlineServices");
        del_tree_report(local + L"\\Epic Games\\Epic Online Services", L"Local\\Epic Games\\Epic Online Services");
    }
    if (!roaming.empty()) {
        del_tree_report(roaming + L"\\Kefir", L"Roaming\\Kefir");
        del_tree_report(roaming + L"\\ROB RUN", L"Roaming\\ROB RUN");
        del_tree_report(roaming + L"\\RobRun", L"Roaming\\RobRun");
        del_tree_report(roaming + L"\\EasyAntiCheat", L"Roaming\\EasyAntiCheat");
        del_tree_report(roaming + L"\\Sentry", L"Roaming\\Sentry");
    }
    if (!profile.empty()) {
        del_tree_report(profile + L"\\Documents\\ROB RUN", L"Documents\\ROB RUN");
        del_tree_report(profile + L"\\Documents\\Rob Run", L"Documents\\Rob Run");
    }
    
    if (!local.empty()) {
        std::wstring cd = local + L"\\CrashDumps";
        if (is_dir(cd)) {
            unsigned failed = 0;
            unsigned n = sweep_dir(cd, { L"RobRun", L"Rob Run", L"ROB RUN", L"EasyAntiCheat", L"Kefir" }, failed);
            if (n) { g_removed += n; emit(L"clean crashdumps: " + std::to_wstring(n) + L" dump(s) removido(s)"); }
            g_failed += failed;
        }
    }
    
    for (const auto& base : { programdata + L"\\Microsoft\\Windows\\WER\\ReportArchive",
                              programdata + L"\\Microsoft\\Windows\\WER\\ReportQueue",
                              local + L"\\Microsoft\\Windows\\WER\\ReportArchive",
                              local + L"\\Microsoft\\Windows\\WER\\ReportQueue" }) {
        if (!is_dir(base)) continue;
        std::vector<std::wstring> hits;
        find_dirs(base, { L"RobRun.exe", L"RobRunCrashHandler.exe", L"EasyAntiCheat.exe", L"EasyAntiCheat_EOS.exe" }, hits, 0);
        
        std::wstring pat = base + L"\\*";
        WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW(pat.c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
                std::wstring n = fd.cFileName;
                if (contains_ci(n, L"RobRun") || contains_ci(n, L"Rob Run") || contains_ci(n, L"EasyAntiCheat") || contains_ci(n, L"Kefir")) {
                    hits.push_back(base + L"\\" + n);
                }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        std::sort(hits.begin(), hits.end(), [](const std::wstring& a, const std::wstring& b) { return a.size() > b.size(); });
        hits.erase(std::unique(hits.begin(), hits.end()), hits.end());
        unsigned n = 0;
        for (const auto& p : hits) {
            if (!path_exists(p)) continue;
            unsigned f = 0; count_tree(p, f);
            if (remove_tree(p)) n += f ? f : 1; else ++g_failed;
        }
        if (n) { g_removed += n; emit(L"clean WER: " + std::to_wstring(n) + L" relatorio(s) removido(s)"); }
    }
    
    if (!temp.empty()) {
        unsigned failed = 0;
        unsigned n = sweep_dir(temp, { L"Kefir", L"RobRun", L"Rob Run", L"ROB RUN", L"EasyAntiCheat", L"EpicOnlineServices", L"EOS", L"Sentry" }, failed);
        if (n) { g_removed += n; emit(L"clean temp: " + std::to_wstring(n) + L" item(ns) removido(s)"); }
        g_failed += failed;
    }
    if (!windir.empty()) {
        unsigned failed = 0;
        unsigned n = sweep_dir(windir + L"\\Temp", { L"Kefir", L"RobRun", L"Rob Run", L"ROB RUN", L"EasyAntiCheat", L"EpicOnlineServices", L"EOS", L"Sentry" }, failed);
        if (n) { g_removed += n; emit(L"clean Windows\\Temp: " + std::to_wstring(n) + L" item(ns) removido(s)"); }
        g_failed += failed;
        
        failed = 0;
        n = sweep_dir(windir + L"\\Prefetch",
            { L"ROBRUN", L"ROB RUN", L"KEFIR", L"EASYANTI", L"EAC", L"START_PROTECTED",
              L"EPICONLINESERVICES", L"EPICGAMESLAUNCHER", L"STEAM" }, failed);
        if (n) { g_removed += n; emit(L"clean prefetch: " + std::to_wstring(n) + L" entrada(s) removida(s)"); }
        g_failed += failed;
    }
    
    if (!programdata.empty()) {
        for (const auto& root : { programdata + L"\\EasyAntiCheat", programdata + L"\\Epic\\EasyAntiCheat" }) {
            if (!is_dir(root)) continue;
            unsigned failed = 0;
            unsigned n = sweep_dir(root, { L"EasyAntiCheat", L"EAC", L"log", L"crash", L"dump" }, failed);
            
            std::wstring logs = root + L"\\logs";
            if (is_dir(logs)) {
                unsigned f2 = 0;
                n += sweep_dir(logs, { L"" }, f2);
                if (remove_tree(logs)) ++n; else g_failed += f2;
            }
            if (n) { g_removed += n; emit(L"clean EAC ProgramData: " + std::to_wstring(n) + L" arquivo(s) removido(s)"); }
            g_failed += failed;
        }
    }
    
    del_reg_tree(HKEY_CURRENT_USER, L"Software\\Kefir", L"reg HKEY_CURRENT_USER\\Software\\Kefir");
    del_reg_tree(HKEY_CURRENT_USER, L"Software\\EasyAntiCheat", L"reg HKEY_CURRENT_USER\\Software\\EasyAntiCheat");
    del_reg_tree(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\Apps\\4262460", L"reg Steam\\Apps\\4262460");
    del_reg_tree(HKEY_LOCAL_MACHINE, L"SOFTWARE\\EasyAntiCheat_EOS", L"reg HKEY_LOCAL_MACHINE\\SOFTWARE\\EasyAntiCheat_EOS");
    del_reg_tree(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\EasyAntiCheat_EOS", L"reg HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\EasyAntiCheat_EOS");
    del_reg_tree(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Kefir", L"reg HKEY_LOCAL_MACHINE\\SOFTWARE\\Kefir");
    del_reg_tree(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Kefir", L"reg HKEY_LOCAL_MACHINE\\WOW6432Node\\Kefir");
    del_reg_tree(HKEY_LOCAL_MACHINE, L"SOFTWARE\\EasyAntiCheat", L"reg HKEY_LOCAL_MACHINE\\SOFTWARE\\EasyAntiCheat");
    del_reg_tree(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\EasyAntiCheat", L"reg HKEY_LOCAL_MACHINE\\WOW6432Node\\EasyAntiCheat");
}

void deep_clean(bool remove_game) {
    const std::wstring local = env_dir(L"LOCALAPPDATA");
    const std::wstring roaming = env_dir(L"APPDATA");
    const std::wstring programdata = env_dir(L"ProgramData");
    const std::vector<std::wstring> needles = {
        L"rob run", L"robrun", L"kefir", L"easyanticheat", L"start_protected_game", L"epiconlineservices"
    };
    
    if (!roaming.empty()) {
        unsigned failed = 0;
        unsigned n = sweep_dir(roaming + L"\\Microsoft\\Windows\\Recent",
            { L"Rob Run", L"RobRun", L"ROB RUN", L"Kefir", L"EasyAntiCheat" }, failed);
        if (n) { g_removed += n; emit(L"clean recent: " + std::to_wstring(n) + L" atalho(s) removido(s)"); }
        g_failed += failed;
    }
    
    {
        HKEY k = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER,
                L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\Shell\\MuiCache",
                0, KEY_READ | KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
            unsigned n = delete_matching_values(k, needles);
            if (n) { g_removed += n; emit(L"clean MuiCache: " + std::to_wstring(n) + L" entrada(s) removida(s)"); }
            RegCloseKey(k);
        }
    }
    
    {
        HKEY k = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER,
                L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Compatibility Assistant\\Store",
                0, KEY_READ | KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
            unsigned n = delete_matching_values(k, needles);
            if (n) { g_removed += n; emit(L"clean AppCompat: " + std::to_wstring(n) + L" entrada(s) removida(s)"); }
            RegCloseKey(k);
        }
    }
    
    {
        const wchar_t* bam = L"SYSTEM\\CurrentControlSet\\Services\\bam\\State\\UserSettings";
        HKEY root = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, bam, 0, KEY_READ, &root) == ERROR_SUCCESS) {
            unsigned total = 0;
            for (DWORD i = 0;; ++i) {
                wchar_t sid[256];
                DWORD sl = 256;
                LONG rc = RegEnumKeyExW(root, i, sid, &sl, nullptr, nullptr, nullptr, nullptr);
                if (rc == ERROR_NO_MORE_ITEMS) break;
                if (rc != ERROR_SUCCESS) continue;
                HKEY k = nullptr;
                if (RegOpenKeyExW(root, sid, 0, KEY_READ | KEY_SET_VALUE, &k) != ERROR_SUCCESS) continue;
                total += delete_matching_values(k, needles);
                RegCloseKey(k);
            }
            RegCloseKey(root);
            if (total) { g_removed += total; emit(L"clean BAM: " + std::to_wstring(total) + L" registro(s) de execucao removido(s)"); }
        }
    }
    
    {
        HKEY k = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER,
                L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FeatureUsage\\AppSwitched",
                0, KEY_READ | KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
            unsigned n = delete_matching_values(k, needles);
            if (n) { g_removed += n; emit(L"clean FeatureUsage: " + std::to_wstring(n) + L" entrada(s) removida(s)"); }
            RegCloseKey(k);
        }
    }
    
    {
        const wchar_t* ua = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\UserAssist";
        HKEY root = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, ua, 0, KEY_READ, &root) == ERROR_SUCCESS) {
            unsigned total = 0;
            for (DWORD i = 0;; ++i) {
                wchar_t guid[256];
                DWORD gl = 256;
                LONG rc = RegEnumKeyExW(root, i, guid, &gl, nullptr, nullptr, nullptr, nullptr);
                if (rc == ERROR_NO_MORE_ITEMS) break;
                if (rc != ERROR_SUCCESS) continue;
                std::wstring base = std::wstring(ua) + L"\\" + guid;
                for (const wchar_t* sub : { L"", L"\\Count" }) {
                    HKEY k = nullptr;
                    if (RegOpenKeyExW(HKEY_CURRENT_USER, (base + sub).c_str(), 0, KEY_READ | KEY_SET_VALUE, &k) != ERROR_SUCCESS) continue;
                    total += delete_matching_values_rot13(k, needles);
                    RegCloseKey(k);
                }
            }
            RegCloseKey(root);
            if (total) { g_removed += total; emit(L"clean UserAssist: " + std::to_wstring(total) + L" entrada(s) removida(s)"); }
        }
    }
    
    if (!roaming.empty()) {
        unsigned failed = 0, n = 0;
        for (const wchar_t* sub : { L"\\Microsoft\\Windows\\Recent\\AutomaticDestinations",
                                    L"\\Microsoft\\Windows\\Recent\\CustomDestinations" }) {
            std::wstring d = roaming + sub;
            n += sweep_dir(d, { L"" }, failed);
        }
        if (n) { g_removed += n; emit(L"clean jump lists: " + std::to_wstring(n) + L" arquivo(s) removido(s)"); }
        g_failed += failed;
    }
    
    del_reg_tree(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\RecentDocs", L"reg RecentDocs");
    del_reg_tree(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\Shell\\BagMRU", L"reg Shell\\BagMRU");
    del_reg_tree(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\Shell\\Bags", L"reg Shell\\Bags");
    del_reg_tree(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\ShellNoRoam\\BagMRU", L"reg ShellNoRoam\\BagMRU");
    del_reg_tree(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\ShellNoRoam\\Bags", L"reg ShellNoRoam\\Bags");
    del_reg_tree(HKEY_CURRENT_USER, L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\Shell\\BagMRU", L"reg UsrClass Shell\\BagMRU");
    del_reg_tree(HKEY_CURRENT_USER, L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\Shell\\Bags", L"reg UsrClass Shell\\Bags");
    
    if (!programdata.empty()) {
        del_tree_report(programdata + L"\\Kefir", L"ProgramData\\Kefir");
        del_tree_report(programdata + L"\\Epic\\OnlineServices", L"ProgramData\\Epic\\OnlineServices");
    }
    
    
    if (remove_game) {
        del_tree_report(L"C:\\Program Files (x86)\\EasyAntiCheat_EOS", L"Program Files (x86)\\EasyAntiCheat_EOS");
        del_tree_report(L"C:\\Program Files (x86)\\EasyAntiCheat", L"Program Files (x86)\\EasyAntiCheat");
    }
}



void sweep_stray_dir(const std::wstring& dir, int depth, unsigned& hits) {
    if (depth > 4) return;
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((long_path(dir) + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        std::wstring name = fd.cFileName;
        std::wstring ln = lower(name);
        std::wstring full = dir + L"\\" + name;
        if (ln == L"kefir" || ln == L"rob run" || ln == L"robrun") {
            unsigned n = 0;
            count_tree(full, n);
            if (remove_tree(full)) {
                g_removed += n ? n : 1;
                emit(L"clean stray: " + full + L": " + std::to_wstring(n) + L" arquivo(s) removido(s)");
            } else {
                ++g_failed;
                emit(L"clean fail stray: " + full + L" (em uso)");
            }
            ++hits;
            continue;
        }
        if (ln.compare(0, 8, L"packages") == 0 || ln == L"microsoft" || ln == L"windows") continue;
        sweep_stray_dir(full, depth + 1, hits);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

void sweep_strays() {
    unsigned hits = 0;
    for (const wchar_t* var : { L"LOCALAPPDATA", L"APPDATA", L"USERPROFILE" }) {
        std::wstring root = env_dir(var);
        if (root.empty()) continue;
        if (wcscmp(var, L"USERPROFILE") == 0) {
            root += L"\\AppData\\LocalLow";
            if (!is_dir(root)) continue;
        }
        sweep_stray_dir(root, 0, hits);
    }
    if (hits == 0) emit(L"clean stray: nada encontrado");
}




void close_processes() {
    static const wchar_t* targets[] = {
        L"steam.exe", L"steamwebhelper.exe", L"RobRun.exe", L"RobRunCrashHandler.exe",
        L"EasyAntiCheat.exe", L"EasyAntiCheat_EOS.exe", L"start_protected_game.exe",
        L"EpicOnlineServices.exe", L"Kefir.exe"
    };
    const DWORD self = GetCurrentProcessId();
    std::vector<std::wstring> killed, failed;
    auto add_unique = [](std::vector<std::wstring>& v, const std::wstring& s) {
        if (std::find(v.begin(), v.end(), s) == v.end()) v.push_back(s);
    };
    for (int pass = 0; pass < 4; ++pass) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) break;
        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof(pe);
        bool any = false;
        if (Process32FirstW(snap, &pe)) {
            do {
                if (pe.th32ProcessID == self || pe.th32ProcessID <= 4) continue;
                std::wstring exe = lower(pe.szExeFile);
                bool target = false;
                for (const wchar_t* n : targets) {
                    if (exe == lower(n)) { target = true; break; }
                }
                if (!target) continue;
                any = true;
                HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
                if (!h) {
                    add_unique(failed, exe);
                    continue;
                }
                bool ok = TerminateProcess(h, 0) != 0;
                if (ok) WaitForSingleObject(h, 1500);
                CloseHandle(h);
                if (ok) add_unique(killed, exe);
                else add_unique(failed, exe);
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
        if (!any) break;
        Sleep(450);
    }
    for (const auto& n : killed) emit(L"clean processo: " + n + L" encerrado");
    for (const auto& n : failed) {
        if (std::find(killed.begin(), killed.end(), n) == killed.end())
            emit(L"clean fail processo " + n + L": nao foi possivel encerrar");
    }
    if (killed.empty() && failed.empty()) emit(L"clean processos: nada aberto");
}



void remove_service(const wchar_t* name) {
    SC_HANDLE mgr = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!mgr) return;
    SC_HANDLE svc = OpenServiceW(mgr, name, SERVICE_STOP | SERVICE_QUERY_STATUS | DELETE);
    if (!svc) { CloseServiceHandle(mgr); return; }
    SERVICE_STATUS st{};
    if (ControlService(svc, SERVICE_CONTROL_STOP, &st)) {
        for (int i = 0; i < 20; ++i) {
            if (!QueryServiceStatus(svc, &st)) break;
            if (st.dwCurrentState == SERVICE_STOPPED) break;
            Sleep(150);
        }
    }
    bool ok = DeleteService(svc) != 0;
    CloseServiceHandle(svc);
    CloseServiceHandle(mgr);
    if (ok) emit(L"clean service: " + std::wstring(name) + L" removido");
    else emit(L"clean fail service " + std::wstring(name) + L": nao foi possivel remover");
}

} 

bool run(bool remove_game, std::wstring& report, LogFn on_line) {
    g_report.clear();
    g_removed = 0;
    g_failed = 0;
    g_on_line = on_line;
    emit(L"[clean] start");
    close_processes();
    clean_game_data();
    deep_clean(remove_game);
    sweep_strays();
    clean_steam(remove_game);
    if (remove_game) {
        remove_service(L"EasyAntiCheat");
        remove_service(L"EasyAntiCheat_EOS");
        remove_service(L"Kefir");
    }
    emit(L"[clean] cleaned=" + std::to_wstring(g_removed) + L" failed=" + std::to_wstring(g_failed));
    report = g_report;
    g_on_line = nullptr;
    return g_failed == 0 || g_removed > 0;
}

} 
