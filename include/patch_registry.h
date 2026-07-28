#pragma once

// Single audit point for every byte we write into DarkSoulsII.exe.
//
// Before this existed, each patch function open-coded its own verify/protect/write
// sequence and none of them saved the original bytes. Two problems followed:
//
//   1. Nothing identified the binary. DetectGameVersion() assumed "Steam latest"
//      unconditionally, so a game update would land our fixed RVAs on whatever
//      instructions happened to be there. The dismissal patch made that worse by
//      verifying only the first byte (the E8 opcode) before NOPing five, so any
//      unrelated CALL at that address passed the check and got clobbered.
//   2. Nothing could be undone, and nothing enumerated what had been done.
//
// PatchRegistry fixes both: a patch is applied only if the module fingerprint is
// recognised AND the full expected instruction is present, and every applied patch
// keeps its original bytes so RestoreAll() can put the process back.

#include <Windows.h>
#include <cstdint>
#include <string>
#include <vector>

namespace DS2Coop::Utils {

// Set by SeamlessCoopMod::Shutdown when it was entered from DllMain. Subsystem
// shutdowns consult it to skip work that is unsafe under the loader lock — notably
// rewriting exe code pages that a still-running game thread may be executing.
extern bool g_shutdownUnderLoaderLock;

// Identity of the loaded DarkSoulsII.exe, taken from its PE headers. TimeDateStamp
// plus SizeOfImage distinguishes game builds without hashing 28 MB at startup.
struct ExeFingerprint {
    uint32_t timeDateStamp = 0;
    uint32_t sizeOfImage = 0;

    bool operator==(const ExeFingerprint& o) const {
        return timeDateStamp == o.timeDateStamp && sizeOfImage == o.sizeOfImage;
    }
};

// A byte patch at a fixed RVA. `expected` is the complete instruction as it ships,
// not a prefix — a partial match is how you silently corrupt an updated binary.
struct PatchSpec {
    const char* name = nullptr;
    uintptr_t rva = 0;
    const uint8_t* expected = nullptr;
    const uint8_t* replacement = nullptr;
    size_t length = 0;
};

enum class PatchResult {
    Applied,        // verified and written
    AlreadyApplied, // site already holds `replacement`
    Mismatch,       // site holds neither expected nor replacement — left untouched
    Unreadable,     // could not read the site
    WriteFailed,    // VirtualProtect or the write itself failed
    UnknownVersion, // module fingerprint not in the known-good table
};

const char* ToString(PatchResult r);

class PatchRegistry {
public:
    static PatchRegistry& GetInstance();

    // Reads the running module's PE headers and compares against the known-good
    // table. Safe to call more than once. Apply() refuses to write until this has
    // run, so a caller cannot skip the version gate by accident.
    bool IdentifyModule();

    ExeFingerprint GetFingerprint() const { return m_fingerprint; }
    bool IsIdentified() const { return m_identified; }
    bool IsKnownVersion() const { return m_knownVersion; }

    // Verify the full expected instruction, then write the replacement. Records the
    // original bytes for RestoreAll(). Never writes a site it could not fully verify.
    PatchResult Apply(const PatchSpec& spec);

    // Put every applied patch back. Returns how many were restored.
    size_t RestoreAll();

    size_t AppliedCount() const { return m_applied.size(); }

    // One line per applied patch, for the log.
    void LogApplied() const;

private:
    PatchRegistry() = default;
    PatchRegistry(const PatchRegistry&) = delete;
    PatchRegistry& operator=(const PatchRegistry&) = delete;

    struct AppliedPatch {
        std::string name;
        uintptr_t address = 0;
        std::vector<uint8_t> original;
    };

    uintptr_t m_moduleBase = 0;
    ExeFingerprint m_fingerprint{};
    bool m_identified = false;
    bool m_knownVersion = false;
    std::vector<AppliedPatch> m_applied;
};

} // namespace DS2Coop::Utils
