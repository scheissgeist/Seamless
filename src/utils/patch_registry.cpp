#include "../../include/patch_registry.h"
#include "../../include/utils.h"

#include <cstring>

namespace DS2Coop::Utils {

bool g_shutdownUnderLoaderLock = false;

namespace {

// Known-good DarkSoulsII.exe builds. Read from the shipped binary on 2026-07-28:
//   C:\Program Files (x86)\Steam\...\Game\DarkSoulsII.exe
//   TimeDateStamp 0x6322EF1D, SizeOfImage 0x1D76000, sha256
//   0045931b8914504531b7864a9488d396dc50cbaf524964016e1d69c3d1173131
// Every RVA in this file was verified against that exact binary. If Steam ships an
// update, this table stops matching and all fixed-RVA patches are skipped rather
// than applied to whatever moved into those addresses.
constexpr ExeFingerprint kKnownVersions[] = {
    { 0x6322EF1D, 0x1D76000 },
};

// Raw reads/writes live in their own functions: a routine using __try/__except cannot
// also hold objects with destructors.
bool ReadBytes(uintptr_t address, uint8_t* out, size_t length) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(address), length);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteBytes(uintptr_t address, const uint8_t* in, size_t length) {
    __try {
        memcpy(reinterpret_cast<void*>(address), in, length);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadFingerprint(uintptr_t base, ExeFingerprint* out) {
    if (!base || !out) return false;

    IMAGE_DOS_HEADER dos{};
    if (!ReadBytes(base, reinterpret_cast<uint8_t*>(&dos), sizeof(dos))) return false;
    if (dos.e_magic != IMAGE_DOS_SIGNATURE) return false;

    IMAGE_NT_HEADERS64 nt{};
    if (!ReadBytes(base + dos.e_lfanew, reinterpret_cast<uint8_t*>(&nt), sizeof(nt))) return false;
    if (nt.Signature != IMAGE_NT_SIGNATURE) return false;

    out->timeDateStamp = nt.FileHeader.TimeDateStamp;
    out->sizeOfImage = nt.OptionalHeader.SizeOfImage;
    return true;
}

std::string HexBytes(const uint8_t* b, size_t n) {
    static const char* digits = "0123456789abcdef";
    std::string s;
    s.reserve(n * 3);
    for (size_t i = 0; i < n; ++i) {
        if (i) s.push_back(' ');
        s.push_back(digits[(b[i] >> 4) & 0xF]);
        s.push_back(digits[b[i] & 0xF]);
    }
    return s;
}

} // namespace

const char* ToString(PatchResult r) {
    switch (r) {
        case PatchResult::Applied:        return "applied";
        case PatchResult::AlreadyApplied: return "already applied";
        case PatchResult::Mismatch:       return "byte mismatch";
        case PatchResult::Unreadable:     return "unreadable";
        case PatchResult::WriteFailed:    return "write failed";
        case PatchResult::UnknownVersion: return "unknown exe version";
    }
    return "unknown";
}

PatchRegistry& PatchRegistry::GetInstance() {
    static PatchRegistry instance;
    return instance;
}

bool PatchRegistry::IdentifyModule() {
    m_moduleBase = reinterpret_cast<uintptr_t>(GetModuleHandle(nullptr));
    if (!m_moduleBase) {
        LOG_ERROR("PatchRegistry: cannot get module base");
        m_identified = false;
        return false;
    }

    if (!ReadFingerprint(m_moduleBase, &m_fingerprint)) {
        LOG_ERROR("PatchRegistry: cannot read PE headers at 0x%llX",
                  static_cast<unsigned long long>(m_moduleBase));
        m_identified = false;
        return false;
    }

    m_identified = true;
    m_knownVersion = false;
    for (const auto& known : kKnownVersions) {
        if (m_fingerprint == known) { m_knownVersion = true; break; }
    }

    LOG_INFO("PatchRegistry: DarkSoulsII.exe TimeDateStamp=0x%08X SizeOfImage=0x%X -> %s",
             m_fingerprint.timeDateStamp, m_fingerprint.sizeOfImage,
             m_knownVersion ? "KNOWN build" : "UNKNOWN build");

    if (!m_knownVersion) {
        LOG_WARNING("PatchRegistry: this is not a build we have verified addresses against. "
                    "All fixed-address patches will be SKIPPED. Co-op session persistence and "
                    "the 6-player cap will be inactive. Re-verify the RVAs against this binary "
                    "and add its fingerprint to kKnownVersions in patch_registry.cpp.");
    }
    return true;
}

PatchResult PatchRegistry::Apply(const PatchSpec& spec) {
    if (!spec.name || !spec.expected || !spec.replacement || spec.length == 0) {
        LOG_ERROR("PatchRegistry: malformed PatchSpec");
        return PatchResult::Mismatch;
    }

    if (!m_identified && !IdentifyModule()) return PatchResult::UnknownVersion;

    if (!m_knownVersion) {
        LOG_WARNING("PatchRegistry: skipping '%s' (exe build not recognised)", spec.name);
        return PatchResult::UnknownVersion;
    }

    const uintptr_t addr = m_moduleBase + spec.rva;

    std::vector<uint8_t> actual(spec.length);
    if (!ReadBytes(addr, actual.data(), spec.length)) {
        LOG_ERROR("PatchRegistry: '%s' unreadable at exe+0x%llX", spec.name,
                  static_cast<unsigned long long>(spec.rva));
        return PatchResult::Unreadable;
    }

    if (memcmp(actual.data(), spec.replacement, spec.length) == 0) {
        LOG_INFO("PatchRegistry: '%s' at exe+0x%llX already applied", spec.name,
                 static_cast<unsigned long long>(spec.rva));
        return PatchResult::AlreadyApplied;
    }

    // Full-instruction compare. A prefix match is not good enough: the whole point of
    // the table is to notice when a different instruction has moved into this address.
    if (memcmp(actual.data(), spec.expected, spec.length) != 0) {
        LOG_WARNING("PatchRegistry: '%s' at exe+0x%llX MISMATCH - got [%s], expected [%s]. "
                    "Not writing.",
                    spec.name, static_cast<unsigned long long>(spec.rva),
                    HexBytes(actual.data(), spec.length).c_str(),
                    HexBytes(spec.expected, spec.length).c_str());
        return PatchResult::Mismatch;
    }

    DWORD oldProtect = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(addr), spec.length,
                        PAGE_EXECUTE_READWRITE, &oldProtect)) {
        LOG_ERROR("PatchRegistry: '%s' VirtualProtect failed at exe+0x%llX (error %u)",
                  spec.name, static_cast<unsigned long long>(spec.rva), GetLastError());
        return PatchResult::WriteFailed;
    }

    const bool wrote = WriteBytes(addr, spec.replacement, spec.length);
    VirtualProtect(reinterpret_cast<void*>(addr), spec.length, oldProtect, &oldProtect);

    if (!wrote) {
        LOG_ERROR("PatchRegistry: '%s' write faulted at exe+0x%llX", spec.name,
                  static_cast<unsigned long long>(spec.rva));
        return PatchResult::WriteFailed;
    }

    AppliedPatch record;
    record.name = spec.name;
    record.address = addr;
    record.original.assign(actual.begin(), actual.end());
    m_applied.push_back(std::move(record));

    LOG_INFO("PatchRegistry: '%s' PATCHED at exe+0x%llX [%s] -> [%s]",
             spec.name, static_cast<unsigned long long>(spec.rva),
             HexBytes(spec.expected, spec.length).c_str(),
             HexBytes(spec.replacement, spec.length).c_str());
    return PatchResult::Applied;
}

size_t PatchRegistry::RestoreAll() {
    size_t restored = 0;
    // Reverse order so overlapping patches unwind the way they were laid down.
    for (auto it = m_applied.rbegin(); it != m_applied.rend(); ++it) {
        DWORD oldProtect = 0;
        if (!VirtualProtect(reinterpret_cast<void*>(it->address), it->original.size(),
                            PAGE_EXECUTE_READWRITE, &oldProtect)) {
            LOG_WARNING("PatchRegistry: cannot unprotect '%s' for restore", it->name.c_str());
            continue;
        }
        const bool ok = WriteBytes(it->address, it->original.data(), it->original.size());
        VirtualProtect(reinterpret_cast<void*>(it->address), it->original.size(),
                       oldProtect, &oldProtect);
        if (ok) {
            ++restored;
            LOG_INFO("PatchRegistry: restored '%s'", it->name.c_str());
        } else {
            LOG_WARNING("PatchRegistry: restore faulted for '%s'", it->name.c_str());
        }
    }
    m_applied.clear();
    return restored;
}

void PatchRegistry::LogApplied() const {
    if (m_applied.empty()) {
        LOG_INFO("PatchRegistry: no exe patches applied");
        return;
    }
    LOG_INFO("PatchRegistry: %zu exe patch(es) applied:", m_applied.size());
    for (const auto& p : m_applied) {
        LOG_INFO("  %s @ 0x%llX (%zu bytes)", p.name.c_str(),
                 static_cast<unsigned long long>(p.address), p.original.size());
    }
}

} // namespace DS2Coop::Utils
