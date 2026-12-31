#pragma once
#include <string>

namespace sp_clean {

using LogFn = void (*)(const wchar_t* line);







bool run(bool remove_game, std::wstring& report, LogFn on_line = nullptr);

} 
