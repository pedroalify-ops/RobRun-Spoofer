

#include <windows.h>

namespace sp { void core_set_utf8_stdout(); }
int cli_wmain(int argc, wchar_t** argv);

int wmain(int argc, wchar_t** argv) {
    sp::core_set_utf8_stdout();
    return cli_wmain(argc, argv);
}
