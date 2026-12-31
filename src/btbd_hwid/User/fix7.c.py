import re
path = r"C:\Users\Calebe\Documents\Default Project\hwid_builds\src\btbd_hwid\User\enhance.c"
s = open(path, encoding="utf-8", errors="replace").read()

                                                  
s = s.replace("HKLM", "HKEY_LOCAL_MACHINE")
s = s.replace("HKU", "HKEY_USERS")

                                         
old_key = "while (RegEnumKeyExW(key, idx, name, &len)) {"
new_key = "DWORD total = 0;\n    while (RegEnumKeyExW(key, idx, name, &len, &total, NULL, NULL, NULL)) {"
count_key = s.count(old_key)
s = s.replace(old_key, new_key)

old_key2 = "while (RegEnumKeyExW(root, idx, name, &len)) {"
new_key2 = "DWORD total = 0;\n    while (RegEnumKeyExW(root, idx, name, &len, &total, NULL, NULL, NULL)) {"
s = s.replace(old_key2, new_key2)

old_key3 = "while (RegEnumKeyExW(sub, sidx, sname, &slen)) {"
new_key3 = "DWORD total = 0;\n                while (RegEnumKeyExW(sub, sidx, sname, &slen, &total, NULL, NULL, NULL)) {"
s = s.replace(old_key3, new_key3)

old_val = "BOOL ok = RegEnumValueExW(key, idx, name, &len);"
new_val = "DWORD total = 0;\n        BOOL ok = RegEnumValueExW(key, idx, name, &len, &total, NULL, NULL, NULL);"
assert old_val in s
s = s.replace(old_val, new_val)

open(path, "w", encoding="utf-8", errors="replace").write(s)
print("HKLM left:", s.count("HKLM"), "| HKU left:", s.count("HKU"))
