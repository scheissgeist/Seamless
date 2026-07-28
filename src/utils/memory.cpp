#include "../../include/utils.h"

// Memory::Read/Write/Protect are template functions in the header. This file holds the
// non-template utility implementations.

namespace DS2Coop::Utils {

std::string GetModuleDirectory() {
    // Resolve from the address of this function so it finds THIS dll, not the host exe.
    HMODULE self = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCSTR>(&GetModuleDirectory), &self)) {
        return "";
    }

    char buf[MAX_PATH] = {0};
    DWORD n = GetModuleFileNameA(self, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return "";

    std::string path(buf);
    size_t slash = path.find_last_of("\\/");
    if (slash == std::string::npos) return "";
    path.resize(slash + 1);
    return path;
}

} // namespace DS2Coop::Utils
