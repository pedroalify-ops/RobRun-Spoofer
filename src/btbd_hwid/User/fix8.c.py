import re
path = r"C:\Users\Calebe\Documents\Default Project\hwid_builds\src\btbd_hwid\User\enhance.c"
s = open(path, encoding="utf-8", errors="replace").read()

reps = [
 ("while (RegEnumKeyExW(key, idx, name, &len)) {",
  "DWORD total = 0;\n    while (RegEnumKeyExW(key, idx, name, &len, &total, NULL, NULL, NULL)) {"),
 ("while (RegEnumKeyExW(root, idx, name, &len)) {",
  "DWORD total = 0;\n    while (RegEnumKeyExW(root, idx, name, &len, &total, NULL, NULL, NULL)) {"),
 ("if (!RegEnumKeyExW(key, idx, sub, &len)) break;",
  "DWORD total = 0;\n            if (!RegEnumKeyExW(key, idx, sub, &len, &total, NULL, NULL, NULL)) break;"),
 ("while (RegEnumKeyExW(sub, sidx, sname, &slen)) {",
  "DWORD total = 0;\n                while (RegEnumKeyExW(sub, sidx, sname, &slen, &total, NULL, NULL, NULL)) {"),
 ("while (RegEnumValueEx(dp, vidx, vname, &vlen)) {",
  "DWORD total = 0;\n                            while (RegEnumValueEx(dp, vidx, vname, &vlen, &total, NULL, NULL, NULL)) {"),
]
for a, b in reps:
    if a not in s:
        print("MISSING:", repr(a))
    s = s.replace(a, b)

                                             
s = s.replace("HKLM", "HKEY_LOCAL_MACHINE")
s = s.replace("HKU", "HKEY_USERS")

open(path, "w", encoding="utf-8", errors="replace").write(s)
print("done")
