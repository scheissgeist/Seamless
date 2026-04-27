# Ghidra Jython script: find the guest-death respawn path in DS2 SotFS.
#
# Run from Ghidra: Window -> Python (Jython), then:
#   execfile(r"E:\Seamless\tools\ghidra_respawn_finder.py")
# Output: E:\Seamless\tools\ghidra_respawn_results.txt
#
# CONTEXT
# -------
# When a guest (phantom) dies in the host's world, DS2 normally sends them
# home. Our seamless mod blocks the disconnect, so the guest gets stuck in
# death camera with no respawn. We need to:
#   1. Find the respawn / bonfire-warp function so we can call it directly
#      from C++ when we detect guest death.
#   2. Find the death state machine completion flag the guest's death path
#      waits for, so we can set it manually to unstick the camera.
#   3. Find what reads LastBonfire (PlayerData+0x16C) so we understand
#      what the respawn target chain looks like.
#
# SEARCH STRATEGIES
# -----------------
# A. RTTI strings: "RequestNotifyDeath", "EventPlayerDeath",
#    "EventBonfireRest", "BonfireWarp", "RequestBonfireRest",
#    "WarpToLastBonfire", "PlayerRespawn", "PhantomDeath"
#
# B. The bonfire rest trigger at exe+0x17DC40 (known from session log) —
#    find its callers, then walk to the respawn side of that function.
#
# C. Find functions that WRITE to a relative offset that could be LastBonfire
#    (0x16C from a PlayerData-like base). If LastBonfire changes during
#    bonfire rest, the write site is the respawn target setter.
#
# D. Find what calls g_originalSerialize for NotifyDeath on the guest side —
#    specifically the function that decides to send the phantom home after
#    death. That function likely also sets up the death state / camera.
#
# E. Cross-reference exe+0x17DC40 (bonfire rest trigger) with the bonfire
#    warp: if resting and respawn both call into the same warp routine,
#    find that shared routine.

import jarray

OUT_PATH = r"E:\Seamless\tools\ghidra_respawn_results.txt"

program = currentProgram
if program is None:
    raise RuntimeError(
        "currentProgram is None. Open DarkSoulsII.exe in the Ghidra "
        "CodeBrowser, then run Window -> Python from inside the "
        "CodeBrowser window."
    )
listing = program.getListing()
memory = program.getMemory()
refMgr = program.getReferenceManager()
funcMgr = program.getFunctionManager()
baseAddr = program.getImageBase()

results = []

def log(msg):
    results.append(str(msg))
    print(msg)

def exeOffset(addr):
    return addr.subtract(baseAddr)

def addrFromOffset(offset):
    return baseAddr.add(offset)

def getXrefs(address):
    return list(refMgr.getReferencesTo(address))

def getFunctionContaining(address):
    return funcMgr.getFunctionContaining(address)

def getFunctionAt(address):
    return funcMgr.getFunctionAt(address)

def getCallers(func):
    callers = []
    if func is None:
        return callers
    entry = func.getEntryPoint()
    for ref in refMgr.getReferencesTo(entry):
        if ref.getReferenceType().isCall():
            caller_func = funcMgr.getFunctionContaining(ref.getFromAddress())
            callers.append((ref.getFromAddress(), caller_func))
    return callers

def disassembleFunction(func, max_instructions=300):
    out = []
    if func is None:
        return out
    body = func.getBody()
    it = listing.getInstructions(body, True)
    count = 0
    while it.hasNext() and count < max_instructions:
        inst = it.next()
        out.append((inst.getAddress(), inst.getMnemonicString(), inst.toString()))
        count += 1
    return out

def findCallSitesInFunction(func):
    out = []
    if func is None:
        return out
    body = func.getBody()
    it = listing.getInstructions(body, True)
    while it.hasNext():
        inst = it.next()
        if inst.getMnemonicString().startswith("CALL"):
            target = None
            try:
                refs = inst.getReferencesFrom()
                for r in refs:
                    if r.getReferenceType().isCall():
                        target = r.getToAddress()
                        break
            except:
                pass
            out.append((inst.getAddress(), target, inst.toString()))
    return out

def searchString(s):
    found = []
    pat = jarray.array([ord(c) for c in s], 'b')
    masks = jarray.array([-1] * len(s), 'b')
    for block in memory.getBlocks():
        if not block.isInitialized():
            continue
        start = block.getStart()
        end = block.getEnd()
        a = memory.findBytes(start, end, pat, masks, True, monitor)
        while a is not None:
            found.append(a)
            try:
                next_a = a.add(1)
                if next_a.compareTo(end) >= 0:
                    break
                a = memory.findBytes(next_a, end, pat, masks, True, monitor)
            except:
                break
    return found

def getBytes(address, length):
    buf = jarray.zeros(length, 'b')
    memory.getBytes(address, buf)
    return [(b & 0xff) for b in buf]

def disassembleWindow(center_offset, window=0x80, label=""):
    center = addrFromOffset(center_offset)
    start = center.subtract(window // 2)
    end = center.add(window // 2)
    fn = getFunctionContaining(center)
    if fn is None:
        log("  %s: no function at +0x%X" % (label, center_offset))
        return
    body = fn.getBody()
    it = listing.getInstructions(body, True)
    while it.hasNext():
        i = it.next()
        a = i.getAddress()
        if a.compareTo(start) < 0:
            continue
        if a.compareTo(end) > 0:
            break
        marker = "  <--" if a == center else ""
        log("    %s (+0x%X) %s%s" % (a, exeOffset(a), i.toString(), marker))

# ============================================================================
log("=" * 70)
log("DS2 SotFS - Guest Death Respawn Path Finder")
log("Base: %s" % baseAddr)
log("=" * 70)

# ----------------------------------------------------------------------------
# 1. RTTI / string search for death and respawn related class names
# ----------------------------------------------------------------------------
log("\n### 1. String search: death / respawn / warp / bonfire strings ###")

search_terms = [
    "RequestNotifyDeath",
    "NotifyDeath",
    "EventPlayerDeath",
    "EventBonfireRest",
    "BonfireWarp",
    "RequestBonfireRest",
    "WarpToLastBonfire",
    "PlayerRespawn",
    "PhantomDeath",
    "NotifyRespawn",
    "RequestRespawn",
    "EventRespawn",
    "DeathState",
    "RespawnBonfire",
    "LastBonfire",
    "EventPhantomDeath",
    "RequestNotifyRespawn",
    "EventBonfire",
    "Bonfire",
    "Warp",
]

for term in search_terms:
    hits = searchString(term)
    if hits:
        log("\n  '%s': %d hits" % (term, len(hits)))
        for h in hits[:4]:
            log("    %s (+0x%X)" % (h, exeOffset(h)))
            for xref in getXrefs(h)[:4]:
                fa = xref.getFromAddress()
                fn = getFunctionContaining(fa)
                fname = fn.getName() if fn else "(no func)"
                fep = ("+0x%X" % exeOffset(fn.getEntryPoint())) if fn else "?"
                log("      xref from %s (+0x%X) in %s @ %s [%s]" % (
                    fa, exeOffset(fa), fname, fep, xref.getReferenceType()))

# ----------------------------------------------------------------------------
# 2. Bonfire rest trigger at exe+0x17DC40 (from session log)
#    Walk the function, find callers, find what it calls.
# ----------------------------------------------------------------------------
log("\n### 2. Bonfire rest trigger function at exe+0x17DC40 ###")

bonfire_trigger_addr = addrFromOffset(0x17DC40)
bonfire_fn = getFunctionAt(bonfire_trigger_addr)
if bonfire_fn is None:
    bonfire_fn = getFunctionContaining(bonfire_trigger_addr)

if bonfire_fn:
    ep = bonfire_fn.getEntryPoint()
    log("  Function: %s @ %s (+0x%X), body=%d bytes" % (
        bonfire_fn.getName(), ep, exeOffset(ep),
        bonfire_fn.getBody().getNumAddresses()))

    log("  Callers:")
    callers = getCallers(bonfire_fn)
    log("    Total: %d" % len(callers))
    for (call_addr, caller_func) in callers[:20]:
        cname = caller_func.getName() if caller_func else "(unknown)"
        cep = caller_func.getEntryPoint() if caller_func else None
        cep_str = "+0x%X" % exeOffset(cep) if cep else "?"
        log("    CALL at %s (+0x%X) from %s @ %s" % (
            call_addr, exeOffset(call_addr), cname, cep_str))

    log("  Callees (functions this function calls):")
    calls = findCallSitesInFunction(bonfire_fn)
    for (ca, target, text) in calls[:20]:
        tstr = "?"
        if target:
            tfn = getFunctionContaining(target)
            tname = tfn.getName() if tfn else "(no func)"
            tstr = "%s (+0x%X) %s" % (target, exeOffset(target), tname)
        log("    CALL at %s (+0x%X) -> %s" % (ca, exeOffset(ca), tstr))

    log("  Disassembly (first 60 instructions):")
    insts = disassembleFunction(bonfire_fn, 60)
    for (a, mnem, text) in insts:
        log("    %s (+0x%X) %s" % (a, exeOffset(a), text))
else:
    log("  No function found at exe+0x17DC40")

# ----------------------------------------------------------------------------
# 3. Find the NotifyDeath message handler
#    The RTTI class name ".?AVRequestNotifyDeath@Frpg2RequestMessage@@" appears
#    in the serialize hook log. Find RTTI for this class, then find the
#    function that creates/handles it.
# ----------------------------------------------------------------------------
log("\n### 3. RequestNotifyDeath RTTI and handler ###")

# Search for the RTTI type descriptor name
rtti_search = ".?AVRequestNotifyDeath"
hits = searchString(rtti_search)
log("  RTTI name search '%s': %d hits" % (rtti_search, len(hits)))
for h in hits[:4]:
    log("    String at %s (+0x%X)" % (h, exeOffset(h)))
    # Walk xrefs: TypeDescriptor -> RTTICompleteObjectLocator -> vtable
    for xref in getXrefs(h)[:4]:
        fa = xref.getFromAddress()
        fn = getFunctionContaining(fa)
        fname = fn.getName() if fn else "(no func)"
        log("      xref from %s (+0x%X) in %s" % (fa, exeOffset(fa), fname))

# Also search for the message handler by opcode — NotifyDeath = 0x03F1
# The handler is typically called with the opcode as a switch case discriminator
log("\n  Searching for handler dispatch (opcode 0x03F1 = NotifyDeath)...")
# Search for byte sequence: 0xF1 0x03 0x00 0x00 (little-endian dword 0x3F1)
pat_bytes = [0xF1, 0x03, 0x00, 0x00]
pat = jarray.array(pat_bytes, 'b')
masks = jarray.array([-1] * 4, 'b')
for block in memory.getBlocks():
    if not block.isInitialized():
        continue
    start = block.getStart()
    end = block.getEnd()
    a = memory.findBytes(start, end, pat, masks, True, monitor)
    while a is not None:
        fn = getFunctionContaining(a)
        fname = fn.getName() if fn else "(no func)"
        fep = ("+0x%X" % exeOffset(fn.getEntryPoint())) if fn else "?"
        log("    0x03F1 at %s (+0x%X) in %s @ %s" % (a, exeOffset(a), fname, fep))
        try:
            next_a = a.add(1)
            if next_a.compareTo(end) >= 0:
                break
            a = memory.findBytes(next_a, end, pat, masks, True, monitor)
        except:
            break

# ----------------------------------------------------------------------------
# 4. Find what reads/writes PlayerData+0x16C (LastBonfire)
#    The bonfire warp code should write to this field before warping.
#    We can't search for absolute addresses in x64, but we can look for
#    the offset 0x16C (= 364 decimal) as an immediate in MOV instructions
#    near known PlayerData access patterns.
#
#    Strategy: search for the byte pattern for "MOV [REG+0x16C]" =
#    89 xx 6c 01 00 00  (where xx is the ModRM byte for [REG+disp32])
# ----------------------------------------------------------------------------
log("\n### 4. Writes to PlayerData+0x16C (LastBonfire) ###")

# MOV dword ptr [REG + 0x16C], r/m32: pattern 89 ?? 6C 01 00 00
# or MOV [REG + 0x16C], imm32 : C7 ?? 6C 01 00 00
write_patterns = [
    ("MOV [reg+0x16C]", [0x89, -1, 0x6C, 0x01, 0x00, 0x00]),
    ("MOV [reg+0x16C] imm", [0xC7, -1, 0x6C, 0x01, 0x00, 0x00]),
]
for (pname, pbytes) in write_patterns:
    pat = jarray.array([b if b >= 0 else 0 for b in pbytes], 'b')
    masks = jarray.array([0xFF if b >= 0 else 0x00 for b in pbytes], 'b')
    count = 0
    for block in memory.getBlocks():
        if not block.isInitialized():
            continue
        start = block.getStart()
        end = block.getEnd()
        a = memory.findBytes(start, end, pat, masks, True, monitor)
        while a is not None:
            fn = getFunctionContaining(a)
            fname = fn.getName() if fn else "(no func)"
            fep = ("+0x%X" % exeOffset(fn.getEntryPoint())) if fn else "?"
            log("    %s at %s (+0x%X) in %s @ %s" % (pname, a, exeOffset(a), fname, fep))
            count += 1
            if count >= 20:
                log("    (stopping at 20 hits for %s)" % pname)
                break
            try:
                next_a = a.add(1)
                if next_a.compareTo(end) >= 0:
                    break
                a = memory.findBytes(next_a, end, pat, masks, True, monitor)
            except:
                break
        if count >= 20:
            break

# ----------------------------------------------------------------------------
# 5. Find the bonfire warp / teleport function
#    In DS2, warping to a bonfire changes the player's position and triggers
#    a loading screen. Common RTTI names: "EventBonfireWarp", "BonfireWarpEvent"
#    Strategy: search for "EventBonfire" and nearby string "Warp" in data
# ----------------------------------------------------------------------------
log("\n### 5. Bonfire warp / teleport event strings ###")

warp_terms = [
    "EventBonfireWarp",
    "BonfireWarpEvent",
    "RequestBonfireWarp",
    "BonfireKindleEvent",
    "EventWarp",
    "EventTeleport",
    "RequestWarpToBonfire",
    "WarpFromBonfire",
    "WarpTo",
    "TravelEvent",
    "FastTravel",
    "EventFastTravel",
]
for term in warp_terms:
    hits = searchString(term)
    if hits:
        log("\n  '%s': %d hits" % (term, len(hits)))
        for h in hits[:3]:
            log("    %s (+0x%X)" % (h, exeOffset(h)))
            for xref in getXrefs(h)[:3]:
                fa = xref.getFromAddress()
                fn = getFunctionContaining(fa)
                fname = fn.getName() if fn else "(no func)"
                fep = ("+0x%X" % exeOffset(fn.getEntryPoint())) if fn else "?"
                log("      xref from %s (+0x%X) in %s @ %s" % (
                    fa, exeOffset(fa), fname, fep))

# ----------------------------------------------------------------------------
# 6. Find the host death respawn path
#    When the HOST dies (not a phantom), they respawn at the last bonfire.
#    Find the function that handles this: it reads LastBonfire and warps.
#    Search for "EventRespawn" or "RequestRespawn" RTTI.
#    Also: search for the death state machine function that DS3OS calls
#    "PlayerDeathEvent" or similar.
# ----------------------------------------------------------------------------
log("\n### 6. Host/player death respawn state machine ###")

respawn_terms = [
    "EventRespawn",
    "RequestRespawn",
    "PlayerDeathEvent",
    "EventPlayerRespawn",
    "DeathEvent",
    "RespawnEvent",
    "EventDeath",
    "Death",
    "Respawn",
]
for term in respawn_terms:
    hits = searchString(term)
    if hits:
        log("\n  '%s': %d hits" % (term, len(hits)))
        for h in hits[:4]:
            log("    %s (+0x%X)" % (h, exeOffset(h)))
            for xref in getXrefs(h)[:3]:
                fa = xref.getFromAddress()
                fn = getFunctionContaining(fa)
                fname = fn.getName() if fn else "(no func)"
                fep = ("+0x%X" % exeOffset(fn.getEntryPoint())) if fn else "?"
                log("      xref from %s (+0x%X) in %s @ %s" % (
                    fa, exeOffset(fa), fname, fep))

# ----------------------------------------------------------------------------
# 7. Dump the function at exe+0x17DC40 (bonfire rest trigger) more thoroughly.
#    The session log says: "breakpoint at DarkSoulsII.exe+0x17DC40 (bonfire
#    rest trigger)". This is a known starting point. Walk the callee tree
#    to find if there's a warp sub-function.
# ----------------------------------------------------------------------------
log("\n### 7. Full callgraph from exe+0x17DC40 (bonfire rest trigger) ###")

def reportCallTree(func, depth=0, visited=None, max_depth=3):
    if visited is None:
        visited = set()
    if func is None or depth > max_depth:
        return
    ep = func.getEntryPoint()
    if ep in visited:
        return
    visited.add(ep)
    prefix = "  " * depth
    log("%s[+0x%X] %s (body=%d bytes)" % (
        prefix, exeOffset(ep), func.getName(),
        func.getBody().getNumAddresses()))
    calls = findCallSitesInFunction(func)
    for (ca, target, text) in calls:
        if target:
            tfn = getFunctionContaining(target)
            if tfn:
                ep2 = tfn.getEntryPoint()
                if ep2 not in visited:
                    reportCallTree(tfn, depth + 1, visited, max_depth)

bonfire_trigger_addr = addrFromOffset(0x17DC40)
bonfire_fn = getFunctionAt(bonfire_trigger_addr)
if bonfire_fn is None:
    bonfire_fn = getFunctionContaining(bonfire_trigger_addr)
if bonfire_fn:
    reportCallTree(bonfire_fn, 0, None, 2)
else:
    log("  No function at +0x17DC40")

# ----------------------------------------------------------------------------
# 8. Search for phantom death specific handler
#    When we are a phantom and die, the game calls something different
#    than when the host dies. Look for "PhantomReturn", "PhantomDeath",
#    "EventPhantomDeath", "RequestNotifyGuestDeath"
# ----------------------------------------------------------------------------
log("\n### 8. Phantom-specific death path ###")

phantom_death_terms = [
    "PhantomDeath",
    "GuestDeath",
    "EventPhantomDeath",
    "RequestNotifyGuestDeath",
    "NotifyGuestDeath",
    "PhantomReturn",
    "SendPhantomHome",
    "ReturnPhantom",
    "NotifyLeaveGuest",
    "RequestNotifyLeaveGuest",
]
for term in phantom_death_terms:
    hits = searchString(term)
    if hits:
        log("\n  '%s': %d hits" % (term, len(hits)))
        for h in hits[:4]:
            log("    %s (+0x%X)" % (h, exeOffset(h)))
            for xref in getXrefs(h)[:3]:
                fa = xref.getFromAddress()
                fn = getFunctionContaining(fa)
                fname = fn.getName() if fn else "(no func)"
                fep = ("+0x%X" % exeOffset(fn.getEntryPoint())) if fn else "?"
                log("      xref from %s (+0x%X) in %s @ %s" % (
                    fa, exeOffset(fa), fname, fep))

# ----------------------------------------------------------------------------
# 9. Disassemble the bonfire rest trigger function fully
# ----------------------------------------------------------------------------
log("\n### 9. Full disassembly of exe+0x17DC40 (bonfire rest trigger) ###")

bonfire_trigger_addr = addrFromOffset(0x17DC40)
bonfire_fn = getFunctionAt(bonfire_trigger_addr)
if bonfire_fn is None:
    bonfire_fn = getFunctionContaining(bonfire_trigger_addr)
if bonfire_fn:
    insts = disassembleFunction(bonfire_fn, 200)
    log("  %s: %d instructions" % (bonfire_fn.getName(), len(insts)))
    for (a, mnem, text) in insts:
        log("    %s (+0x%X) %s" % (a, exeOffset(a), text))
else:
    log("  No function at +0x17DC40")

# ============================================================================
log("\n" + "=" * 70)
log("Done. Review results for respawn/warp function candidates.")
log("=" * 70)

with open(OUT_PATH, 'w') as f:
    f.write('\n'.join(results))

print("\nSaved to %s (%d lines)" % (OUT_PATH, len(results)))
