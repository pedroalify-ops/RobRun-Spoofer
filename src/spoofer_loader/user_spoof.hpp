#pragma once
#include <string>

namespace sp_user {

using LogFn = void (*)(const wchar_t* line);









bool apply(bool rotate_volume_serial, std::wstring& report, LogFn on_line = nullptr,
           bool kernel_mapped = false);

} 
