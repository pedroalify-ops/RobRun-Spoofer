#pragma once

#include <windows.h>





 
BOOL PatchEdidBuffer(BYTE *buf, DWORD size);
BOOL PatchEdidRegistryValue(HKEY key, LPCWSTR value);
VOID EnhancePatchEdidRegistry(VOID);

 
VOID EnhanceSpoofMacOui(VOID);


 
VOID EnhanceCleanForensics(VOID);

 
VOID EnhanceWipeNetwork(VOID);

 
VOID EnhanceWipeEacAndGameTraces(VOID);

 
VOID RemoveWifiDirect(VOID);



 
DWORD EnhanceLoadSeed(BOOL rotate);

 
VOID EnhanceRunAll(VOID);
