// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 ChuangHoward902 (https://github.com/ChuangHoward902/gta6-enhanced-gore)
// Kerosene - Enhanced Gore on any layer (wounds.cpp): bodies give way without the layer's help.
//
// Two things are needed for a hollow in somebody's body: the programs that shape people have to know where it is, and move the
// points of skin and clothes in it. A layer can do both (vodka_wounds, wounds.cpp); this does them from inside the game:
//
//   The programs. 21 of the game's compute programs shape people, for the picture and for its ray tracing. The game hands all of
//   them to the device while it starts, as containers with the console's own code in them, and every layer translates what it is
//   handed. So before that the game's import of D3D12XboxCreateDevice is taken over, and with the device it gets (or has, when
//   the plugins are loaded a moment later than that), the three methods that make compute programs (slots 11, 62 and 86): when
//   one of the 21 comes by, known by its size and digest, the layer is handed a copy with our instructions behind the game's and
//   jumps to them (gore_programs.h: only words of ours, and the few that must be there first). Once all have come by, everything
//   is put back as it was. The method, and what a container looks like inside, are from VI-Ultrawide by outcome
//   (github.com/outcome/VI-Ultrawide), which rewrites the lighting's programs like that; the code here is Kerosene's own.
//
//   Where the hollows are. Every shader that draws somebody is handed a record of 416 bytes about them. Of it, 19 dwords are read
//   by none of the 2,846 programs that can (each was looked through). One of those that are always 0 says that there are wounds,
//   and how far the clothes hang off the skin over them (wound::looseness), six more hold one wound each (wound::packed). They're
//   written after the game brought the record up to date, once a frame, for whoever has wounds; the game copies the whole record
//   to the card anyway.
//
// How it's kept safe: game build 1.0.2.1 only; a program that isn't exactly the expected one is left alone, and so is every other;
// nothing changes for somebody without wounds, to the bit; what is read or written of the game's is under SEH.
#include "engine.h"
#include "gore_programs.h"
#include "kerosene.h"
#include "ttpf.h"

#include <atomic>
#include <cstring>

namespace goreskin {
namespace {
uint32_t u32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
uint64_t u64(const uint8_t* p) { uint64_t v; memcpy(&v, p, 8); return v; }
void put32(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }
void put64(uint8_t* p, uint64_t v) { memcpy(p, &v, 8); }

const gore::Program* programOf(const uint8_t* c, size_t n) {
    if (!c || n < 64) return nullptr;
    for (const gore::Program& p : gore::kPrograms)
        if (p.size == n && !memcmp(c, "DXBC", 4) && !memcmp(c + 4, p.digest, 16)) return &p;
    return nullptr;
}
// What a zlib stream is when nothing is packed: whoever unpacks it can't tell.
void zstore(const std::vector<uint8_t>& raw, std::vector<uint8_t>* out) {
    out->insert(out->end(), {0x78, 0x01});
    uint32_t a = 1, b = 0;
    for (size_t at = 0; at < raw.size();) {
        const size_t n = std::min<size_t>(65535, raw.size() - at);
        const uint8_t head[5] = {uint8_t(at + n == raw.size()), uint8_t(n), uint8_t(n >> 8), uint8_t(~n), uint8_t(~n >> 8)};
        out->insert(out->end(), head, head + 5);
        out->insert(out->end(), raw.begin() + long(at), raw.begin() + long(at + n));
        at += n;
    }
    for (uint8_t x : raw) a = (a + x) % 65521, b = (b + a) % 65521;
    const uint32_t sum = b << 16 | a;
    out->insert(out->end(), {uint8_t(sum >> 24), uint8_t(sum >> 16), uint8_t(sum >> 8), uint8_t(sum)});
}
}  // namespace

// The container with the program's instructions in it (a DXBC container's DXIL part has an index, XDAT, whose entry of kind 0x0D is
// a zlib stream with the console's program and what is known about it). Empty: it isn't what they were made for.
std::vector<uint8_t> remade(const uint8_t* c, size_t size) {
    const gore::Program* p = programOf(c, size);
    if (!p || u32(c + 24) != size) return {};
    const uint32_t parts = u32(c + 28);
    if (parts == 0 || parts > 64 || 32 + 4 * size_t(parts) > size) return {};
    std::vector<uint8_t> out(c, c + 32 + 4 * size_t(parts));
    bool done = false;
    for (uint32_t i = 0; i < parts; ++i) {
        const size_t at = u32(c + 32 + 4 * i);
        if (at + 8 > size || u32(c + at + 4) > size - at - 8) return {};
        std::vector<uint8_t> d(c + at + 8, c + at + 8 + u32(c + at + 4));
        if (!memcmp(c + at, "DXIL", 4)) {
            if (d.size() < 0x24 || memcmp(&d[0x18], "XDAT", 4)) return {};
            size_t entry = 0;
            for (uint32_t e = 0; e < std::min(u32(&d[0x1C]), 64u) && !entry; ++e)
                if (0x24 + 12 * size_t(e) + 12 <= d.size() && u32(&d[0x24 + 12 * size_t(e)]) == 0x0D) entry = 0x24 + 12 * size_t(e);
            if (!entry) return {};
            const size_t from = u32(&d[entry + 4]), len = u32(&d[entry + 8]);
            if (from + len > d.size() || len < 24 || memcmp(&d[from], "XBCH", 4) || u32(&d[from + 4]) != 3) return {};
            const uint64_t packed = u64(&d[from + 8]), unpacked = u64(&d[from + 16]);
            if (packed > len - 24 || unpacked < 0x100 || unpacked > (16u << 20)) return {};
            std::vector<uint8_t> raw(size_t(unpacked), uint8_t(0));  // "FSSM", version, size of what follows; there the compute record's place at 0x60
            if (!ttpf::unzlib(&d[from + 24], size_t(packed), raw.data(), raw.size()) || memcmp(raw.data(), "FSSM", 4) || u64(&raw[8]) != raw.size() - 16) return {};
            const uint64_t rec = u64(&raw[16 + 0x60]);
            if (rec > raw.size() - 16 - 0x54) return {};
            uint8_t* r = &raw[16 + size_t(rec)];  // where the program is, its size, and at +0x50 its registers
            const uint64_t code = u64(r), bytes = u64(r + 8);
            if (bytes != p->code || code > raw.size() - 16 - bytes) return {};
            std::vector<uint8_t> prog(&raw[16 + size_t(code)], &raw[16 + size_t(code)] + bytes);
            for (int k = 0; k < p->nPlaces; ++k) {
                const gore::Place& q = p->places[k];
                for (int w = 0; w < q.n; ++w) {
                    if (q.at + 4 * size_t(w) + 4 > prog.size() || u32(&prog[q.at + 4 * size_t(w)]) != q.was[w]) return {};
                    put32(&prog[q.at + 4 * size_t(w)], q.now[w]);
                }
            }
            for (int k = 0; k < p->nMore; ++k) {
                uint8_t w[4];
                put32(w, p->more[k]);
                prog.insert(prog.end(), w, w + 4);
            }
            put32(r + 0x50, (u32(r + 0x50) & ~0x3FFu) | std::max(u32(r + 0x50) & 0x3FF, uint32_t(p->vgprs)));
            const size_t where = (raw.size() - 16 + 255) & ~size_t(255);
            put64(r, where), put64(r + 8, prog.size());
            raw.resize(16 + where);
            raw.insert(raw.end(), prog.begin(), prog.end());
            put64(&raw[8], raw.size() - 16);
            std::vector<uint8_t> z;
            zstore(raw, &z);
            d.resize((d.size() + 3) & ~size_t(3));
            const size_t blob = d.size();
            d.insert(d.end(), {'X', 'B', 'C', 'H', 3, 0, 0, 0});
            d.resize(d.size() + 16);
            put64(&d[blob + 8], z.size()), put64(&d[blob + 16], raw.size());
            d.insert(d.end(), z.begin(), z.end());
            put32(&d[entry + 4], uint32_t(blob)), put32(&d[entry + 8], uint32_t(24 + z.size()));
            d.resize((d.size() + 3) & ~size_t(3));
            done = true;
        }
        put32(&out[32 + 4 * size_t(i)], uint32_t(out.size()));
        out.insert(out.end(), c + at, c + at + 4);
        out.resize(out.size() + 4);
        put32(&out[out.size() - 4], uint32_t(d.size()));
        out.insert(out.end(), d.begin(), d.end());
    }
    if (!done) return {};
    put32(&out[24], uint32_t(out.size()));
    uint64_t sum = 0xCBF29CE484222325ull;  // its digest: another program, for a layer that keeps translations by that; and another one again when the instructions change
    for (size_t i = 20; i < out.size(); ++i) sum = (sum ^ out[i]) * 0x100000001B3ull;
    put64(&out[4], u64(c + 4) ^ sum);
    return out;
}

#if defined(_WIN32) && defined(_MSC_VER)
namespace {
#ifndef KEROSENE_NO_GORE  // EnhancedGore.asi looks for this name in Kerosene.asi
constexpr const char* kEnv = "KEROSENE_GORE_PROGRAMS";  // which have been handed over, for the next Kerosene in this game (an Insert reload)
#else
constexpr const char* kEnv = "KEROSENE_NO_GORE";
#endif
std::atomic<uint32_t> g_done{0};
uint32_t handedOver() {
    char v[16] = {};
    return g_done.load() | (GetEnvironmentVariableA(kEnv, v, sizeof v) ? uint32_t(strtoul(v, nullptr, 16)) : 0u);
}
constexpr uint32_t kAll = (1u << gore::kProgramCount) - 1;

// ---- the device's methods -----------------------------------------------------------------------
using CreateDevice = long (*)(void*, void*, void*, void***);
using Compute = long (*)(void*, const uint64_t*, const void*, void**);
using ComputeX = long (*)(void*, const uint64_t*, unsigned, void*, const void*, void**);
constexpr int kSlots[3] = {11, 62, 86};  // CreateComputePipelineState, CreateComputePipelineStateX, CreatePipelineState
// What the game's pointers are set to: a jump to our function that is never freed, and that leads to what was there once this
// Kerosene is gone. Another mod may do the same on top of ours and keep this address.
struct Door {
    uint8_t jump[8];  // jmp [rip+2]
    void* to;
    void* was;
};
Door* g_doors = nullptr;    // the device's three methods, and at 3 the import
void** g_import = nullptr;  // the game's import of D3D12XboxCreateDevice
void** g_table = nullptr;   // the device's methods
std::atomic<int> g_inside{0};
std::atomic<bool> g_taken{false};
ULONGLONG g_came = 0;       // when we were loaded
constexpr int kImport = 3;

void* door(int i, void* ours, void* was) {
    if (!g_doors) g_doors = static_cast<Door*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!g_doors) return nullptr;
    Door& d = g_doors[i];
    const uint8_t jump[8] = {0xFF, 0x25, 0x02, 0x00, 0x00, 0x00, 0xCC, 0xCC};
    memcpy(d.jump, jump, sizeof jump);
    d.to = ours, d.was = was;
    FlushInstructionCache(GetCurrentProcess(), &d, sizeof d);
    return &d;
}

bool write(void** at, void* v) {
    DWORD old = 0;
    if (!VirtualProtect(at, sizeof(void*), PAGE_READWRITE, &old)) return false;
    InterlockedExchangePointer(at, v);
    VirtualProtect(at, sizeof(void*), old, &old);
    return true;
}
void giveBack();
const gore::Program* guardedProgram(const void* c, uint64_t size) {
    __try {
        return programOf(static_cast<const uint8_t*>(c), size_t(size));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
// Darner draws from programs that it translated before the game started. One that a mod brings is drawn with from the next start on: it writes down what the
// device was asked for in vain, and then translates that. So there ours are only shown to the device first, and nobody is drawn with them until all are translated.
bool g_asks = false;             // it's such a version
thread_local bool t_asks = false;  // ours are being made on this thread
uint32_t g_translated = 0;       // of ours; that thread's
bool g_shown = false;            // from the next start on, then
std::vector<std::vector<uint8_t>> g_others;  // what it has translated, as the device was asked for it
std::vector<uint8_t> fileOf(const std::wstring& path) {
    std::vector<uint8_t> all;
    const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return all;
    LARGE_INTEGER size{};
    DWORD got = 0;
    if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < (256 << 20)) {
        all.resize(size_t(size.QuadPart));
        if (!ReadFile(f, all.data(), DWORD(all.size()), &got, nullptr) || got != all.size()) all.clear();
    }
    CloseHandle(f);
    return all;
}
// render.more.bin: "VICPSHD1", then each one behind its length. render.more.pack: "HUSTLER2", how many, 0, and 56 bytes for each form of each, its number first.
void readOthers() {
    wchar_t at[1024];
    const HMODULE its = GetModuleHandleW(L"darner_native.dll");
    const DWORD n = its ? GetModuleFileNameW(its, at, 1024) : 0;
    if (!n || n >= 1024) return;
    std::wstring folder(at, n);
    folder.resize(folder.find_last_of(L"\\/") + 1);
    const std::vector<uint8_t> asked = fileOf(folder + L"render.more.bin"), pack = fileOf(folder + L"render.more.pack");
    if (asked.size() < 12 || memcmp(asked.data(), "VICPSHD1", 8) || pack.size() < 16 || memcmp(pack.data(), "HUSTLER2", 8)) return;
    std::vector<uint64_t> made;
    for (size_t i = 0; i < u32(&pack[8]) && 16 + (i + 1) * 56 <= pack.size(); ++i) made.push_back(u64(&pack[16 + i * 56]));
    std::sort(made.begin(), made.end());
    made.erase(std::unique(made.begin(), made.end()), made.end());
    for (size_t p = 8; p + 4 <= asked.size();) {
        const size_t len = u32(&asked[p]);
        if (len > asked.size() - p - 4) break;
        g_others.emplace_back(asked.begin() + long(p + 4), asked.begin() + long(p + 4 + len));
        p += 4 + len;
    }
    if (made.size() < g_others.size()) g_others.clear();  // it couldn't translate one, and doesn't say here which
}
// Tequila's native version draws from programs that its tequila.exe translated before this one started, and since 1.0.0 it takes a mod's as well:
// mods\compat\<name>\shaders\<the game's own, by Tequila's number>.dxbc beside tequila.exe, translated at the next start. So ours are written there, made
// here from the player's own game; nobody else's copy of the game's programs is needed. What it has translated for this run stands in kTaken.
bool g_writes = false;  // it's such a version, and ours are being made for it
std::vector<uint8_t> g_written[gore::kProgramCount];
constexpr const char* kTaken = "TEQUILA_MOD_OVERLAYS";  // "<name>=<number>;...", there but empty when there are none
constexpr const char* kFolder = "enhanced-gore-bodies";
constexpr uint64_t kNumbers[gore::kProgramCount] = {  // in the order of gore::kPrograms
    0x3a79195f06d3ed85, 0x12eae112b559091c, 0x2bba29bbd7c019bc, 0xa1d865bdfb3559eb, 0x9e574a1f1ca33f54, 0x24f989b98dcb03f0, 0xa97f7e8b86eb064f,
    0xfb332f777bae57fb, 0x512416d975ace48b, 0xebe4e53f031f5249, 0xaf2fa61072fabb44, 0x36e010b53acffd77, 0xa31407f77c16d796, 0x60b09004fef7f2f1,
    0x9ffcaff533995118, 0x827b309e779552d7, 0x82a2ad6d07417d36, 0x90a0692af4320129, 0xb8e420aac4197681, 0x904e7a51e3fab26c, 0xdd24ff46af3ae6ee};
std::wstring tequilasFolder() {
    wchar_t at[1024];
    const HMODULE its = GetModuleHandleW(L"tequila_native.dll");
    const DWORD n = its ? GetModuleFileNameW(its, at, 1024) : 0;
    if (!n || n >= 1024) return {};
    std::wstring folder(at, n);
    for (int up = 0; up < 2; ++up) {  // ...\native\tequila_native.dll
        const size_t cut = folder.find_last_of(L"\\/");
        if (cut == std::wstring::npos) return {};
        folder.resize(cut);
    }
    return folder + L"\\mods";
}
// The first line of profile.ini, which Tequila passes over: which instructions the programs there have, so those of an older version of this are made anew.
std::string markOf() {
    uint64_t sum = 0xCBF29CE484222325ull;
    const auto add = [&](uint64_t v) { sum = (sum ^ v) * 0x100000001B3ull; };
    for (const gore::Program& p : gore::kPrograms) {
        add(uint64_t(p.vgprs));
        for (int i = 0; i < p.nPlaces; ++i) add(p.places[i].at), add(p.places[i].now[0]), add(p.places[i].n > 1 ? p.places[i].now[1] : 0);
        for (int i = 0; i < p.nMore; ++i) add(p.more[i]);
    }
    char s[64];
    snprintf(s, sizeof s, "# Enhanced Gore %016llx\n", static_cast<unsigned long long>(sum));
    return s;
}
bool writeFile(const std::wstring& path, const void* data, size_t size) {
    const HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    const bool ok = WriteFile(f, data, DWORD(size), &put, nullptr) && put == size;
    return CloseHandle(f) && ok;
}
bool writeAll() {
    std::wstring at = tequilasFolder();
    if (at.empty()) return false;
    const std::string name = kFolder;
    for (const std::wstring& part : {std::wstring(), std::wstring(L"\\compat"), L"\\" + std::wstring(name.begin(), name.end()), std::wstring(L"\\shaders")}) {
        at += part;
        if (!CreateDirectoryW(at.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    }
    const std::wstring ini = at.substr(0, at.size() - 8) + L"\\profile.ini";
    DeleteFileW(ini.c_str());  // last of all it's there again: then all are
    for (int k = 0; k < gore::kProgramCount; ++k) {
        wchar_t file[32];
        swprintf(file, 32, L"\\%016llx.dxbc", static_cast<unsigned long long>(kNumbers[k]));
        if (g_written[k].empty() || !writeFile(at + file, g_written[k].data(), g_written[k].size())) return false;
    }
    const std::string mark = markOf();
    return writeFile(ini, mark.data(), mark.size());
}
bool writtenBefore() {
    const std::string name = kFolder, mark = markOf();
    const std::vector<uint8_t> ini = fileOf(tequilasFolder() + L"\\compat\\" + std::wstring(name.begin(), name.end()) + L"\\profile.ini");
    return ini.size() >= mark.size() && !memcmp(ini.data(), mark.data(), mark.size());
}
// The copy to hand over for the container at `c`, never freed (a layer may translate it later); null: hand over the game's.
const uint8_t* swapped(const void* c, uint64_t size, uint64_t* newSize) {
    const gore::Program* p = g_asks && !t_asks ? nullptr : guardedProgram(c, size);
    if (!p) return nullptr;
    const std::vector<uint8_t> v = remade(static_cast<const uint8_t*>(c), size_t(size));
    if (g_writes) {  // Tequila gets its own, this one isn't translated yet
        if (!v.empty()) g_written[p - gore::kPrograms] = v, g_done.fetch_or(1u << uint32_t(p - gore::kPrograms));
        return nullptr;
    }
    auto* keep = v.empty() ? nullptr : static_cast<uint8_t*>(VirtualAlloc(nullptr, v.size(), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!keep) return util::log("goreskin: %s isn't what was expected: left alone", p->name), nullptr;
    memcpy(keep, v.data(), v.size());
    *newSize = v.size();
    if (g_asks && std::find(g_others.begin(), g_others.end(), v) != g_others.end()) g_translated |= 1u << uint32_t(p - gore::kPrograms);
    g_done.fetch_or(1u << uint32_t(p - gore::kPrograms));
    if (g_asks) return keep;  // (whether they are drawn with is known when all have come by)
    for (uint32_t now = ~0u; now != g_done.load();) {  // they come by on several threads at once: the last one written has to be all of them
        now = g_done.load();
        char s[16];
        snprintf(s, sizeof s, "%x", now);
        SetEnvironmentVariableA(kEnv, s);
    }
    return keep;
}
struct Inside {
    Inside() { g_inside.fetch_add(1); }
    ~Inside() {
        static std::atomic<bool> told{false};
        if (g_done.load() == kAll) {  // all have come by
            giveBack();
            if (!g_asks && !told.exchange(true)) util::log("goreskin: the %d programs that shape people know wounds now, %d ms after we came", gore::kProgramCount, int(GetTickCount64() - g_came));
        }
        g_inside.fetch_sub(1);
    }
};
// D3D12_COMPUTE_PIPELINE_STATE_DESC as eight-byte words: root signature, the container, its size, and four more.
long compute(void* self, const uint64_t* desc, const void* iid, void** out) {
    Inside in;
    uint64_t d[7];
    if (desc)
        if (memcpy(d, desc, sizeof d); const uint8_t* c = swapped(reinterpret_cast<const void*>(d[1]), d[2], &d[2])) d[1] = reinterpret_cast<uint64_t>(c), desc = d;
    return reinterpret_cast<Compute>(g_doors[0].was)(self, desc, iid, out);
}
long computeX(void* self, const uint64_t* desc, unsigned n, void* more, const void* iid, void** out) {
    Inside in;
    uint64_t d[7];
    if (desc)
        if (memcpy(d, desc, sizeof d); const uint8_t* c = swapped(reinterpret_cast<const void*>(d[1]), d[2], &d[2])) d[1] = reinterpret_cast<uint64_t>(c), desc = d;
    return reinterpret_cast<ComputeX>(g_doors[1].was)(self, desc, n, more, iid, out);
}
// A stream: its size and where it is; there one thing after another, a type and its data. A compute program is type 6.
long stream(void* self, const uint64_t* desc, const void* iid, void** out) {
    Inside in;
    std::vector<uint64_t> all;
    uint64_t d[2];
    if (desc && desc[1] && desc[0] >= 24 && desc[0] < 4096) {
        all.assign(reinterpret_cast<const uint64_t*>(desc[1]), reinterpret_cast<const uint64_t*>(desc[1]) + desc[0] / 8);
        for (size_t i = 0; i < all.size();) {
            const uint32_t type = uint32_t(all[i]);
            if (type == 6 && i + 2 < all.size()) {
                if (const uint8_t* c = swapped(reinterpret_cast<const void*>(all[i + 1]), all[i + 2], &all[i + 2])) {
                    all[i + 1] = reinterpret_cast<uint64_t>(c);
                    d[0] = desc[0], d[1] = reinterpret_cast<uint64_t>(all.data()), desc = d;
                }
                break;
            }
            const size_t step = type == 0 ? 2 : type == 9 || type == 13 || type == 14 || type == 16 || type == 18 || type == 20 ? 1 : type == 12 || type == 19 ? 3 : 0;
            if (!step) break;
            i += step;
        }
    }
    return reinterpret_cast<Compute>(g_doors[2].was)(self, desc, iid, out);
}
void* const kOurs[3] = {reinterpret_cast<void*>(&compute), reinterpret_cast<void*>(&computeX), reinterpret_cast<void*>(&stream)};
void giveBack() {
    if (void** t = g_table)
        for (int i = 0; i < 3; ++i)
            if (t[kSlots[i]] == &g_doors[i]) write(&t[kSlots[i]], g_doors[i].was);
}
void take(void** t, const char* when) {
    if (g_taken.exchange(true)) return;
    for (int i = 0; i < 3; ++i) door(i, kOurs[i], t[kSlots[i]]);
    g_table = t;
    bool ok = true;
    for (int i = 0; i < 3; ++i) ok = write(&t[kSlots[i]], &g_doors[i]) && ok;
    util::log("goreskin: the game %s its device: %s", when, ok ? "waiting for the programs that shape people" : "its methods can't be changed");
}
long createDevice(void* adapter, void* params, void* iid, void*** out) {
    g_inside.fetch_add(1);
    const long hr = reinterpret_cast<CreateDevice>(g_doors[kImport].was)(adapter, params, iid, out);
    if (hr >= 0 && out && *out) take(static_cast<void**>(**out), "made");  // object -> its methods
    g_inside.fetch_sub(1);
    return hr;
}
// The methods of the device the game has already, null while it has none. Where it keeps it: its only call of
// D3D12XboxCreateDevice says so (lea r9, [the device]).
constexpr uint32_t kDevice = 0x075DF048, kDeviceCall = 0x02478573;
void** methodsNow(const uint8_t* base) {
    __try {
        const uint8_t* at = base + kDeviceCall;
        if (at[0] != 0x4C || at[1] != 0x8D || at[2] != 0x0D || kDeviceCall + 7 + u32(at + 3) != kDevice) return nullptr;
        void** const device = *reinterpret_cast<void** const*>(base + kDevice);
        return device ? static_cast<void**>(*device) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
// The game's import of D3D12XboxCreateDevice, by its name, in the imports listed at `list`.
void** importOf(uint8_t* base, uint32_t list) {
    __try {
        for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + list); d->Name; ++d) {
            if (!d->OriginalFirstThunk) continue;  // (from whatever file: in a native version it's the layer's own)
            auto* name = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->OriginalFirstThunk);
            auto* at = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->FirstThunk);
            for (; name->u1.AddressOfData; ++name, ++at) {
                if (IMAGE_SNAP_BY_ORDINAL64(name->u1.Ordinal)) continue;
                if (!strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + name->u1.AddressOfData)->Name, "D3D12XboxCreateDevice")) return reinterpret_cast<void**>(&at->u1.Function);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return nullptr;
}
// Where its header says they're listed; a layer may have put a list of its own there (vodka-rdna does), but the game's is still
// where 1.0.2.1 has it.
uint32_t listed(const uint8_t* base) {
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        if (dos->e_magic == IMAGE_DOS_SIGNATURE && nt->Signature == IMAGE_NT_SIGNATURE) return nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return 0;
}
constexpr uint32_t kImports = 0x06791AB4;

// ---- too late for that --------------------------------------------------------------------------
// A plugin host may take longer than the game does (ViceHook 0.28 and later: 3 s): then the programs have been made without us. The game is asked to
// make them once more. It keeps a record of each: which program it is (+0x18), what the device made of it (+0x120), and all that's needed to read it from
// its files again. The function that makes one gets a copy of such a record; on the way to the device the program comes by as it would have at the start.
// What was made takes the old one's place in the record itself, a few seconds later (a layer may translate it meanwhile) and all of them at once. The old
// ones stay as they are: somebody may be drawing with them.
constexpr uint32_t kMake = 0x0247FD30, kMethods = 0x061ECE00;  // bool (record); what every record begins with
constexpr uint8_t kMakeBytes[] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0xB8, 0x80, 0x20, 0x03, 0x00, 0xE8};
bool canMake(const uint8_t* base) {  // a native version may have the layer's own there (E9 rel32 over the first instructions): the game calls it the same way
    const int own = base[kMake] == 0xE9 ? 5 : 0;
    return !memcmp(base + kMake + own, kMakeBytes + own, sizeof kMakeBytes - size_t(own));
}
constexpr size_t kRecordSize = 0x170, kWhich = 0x18, kSig = 0x118, kMade = 0x120;
constexpr struct { uint32_t at; const char* name; } kGroups[] = {{0x078A9A00, "ped_skinning_cs"}, {0x0840DAA8, "bvh_skinning"}};  // where it keeps its two groups of them
constexpr size_t kGroupCount = 0xCFA, kGroupName = 0xD08, kGroupRecords = 0xD48;
constexpr uint64_t kIds[gore::kProgramCount] = {  // in the order of gore::kPrograms
    0xEA687421A40B4649, 0xF1103B505BED0D61, 0x3221AB932302EDF5, 0xC4479EEE24364C55, 0xE591FC6A25C2635E, 0xDCBA952A3A2A30EF, 0xACDF31E045176D2D,
    0x7BF3B5E8E372ABCE, 0x1E72EE006EC4F5DD, 0xC851FB2CD6A3858D, 0xD8D3DBE251AA7D9A, 0xA2F485D0562A6F0E, 0xF3A4F76D1EBF41E7, 0xE851E0A84D86A22B,
    0xC01EC48E00B3B2D9, 0xBB8D3BA4708CF10C, 0x4E80190113E8851B, 0x101D53C0EEB96F74, 0xC4D191EF1D03C439, 0x5EEA0CB985F81FAC, 0xB064EC8EF4182F67};
struct Again {
    uint8_t* record = nullptr;
    void* made = nullptr;
};
Again g_again[gore::kProgramCount];
int g_againState = 0;  // 0 not looked, 1 at it, 2 done or not possible
double g_againAt = 0;
bool findRecords(const uint8_t* base) {
    __try {
        if (!canMake(base)) return false;
        for (const auto& g : kGroups) {
            const uint8_t* set = *reinterpret_cast<const uint8_t* const*>(base + g.at);
            if (!set || strcmp(*reinterpret_cast<const char* const*>(set + kGroupName), g.name)) return false;
            const int n = *reinterpret_cast<const uint16_t*>(set + kGroupCount);
            for (int i = 0; i < n && n < 256; ++i) {
                uint8_t* const r = reinterpret_cast<uint8_t* const*>(set + kGroupRecords)[i];
                if (!r || *reinterpret_cast<const uint8_t* const*>(r) != base + kMethods) return false;
                for (int k = 0; k < gore::kProgramCount; ++k)
                    if (u64(r + kWhich) == kIds[k]) g_again[k].record = r;
            }
        }
        for (const Again& a : g_again)
            if (!a.record || !u64(a.record + kSig) || !u64(a.record + kMade)) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void* guardedMake(const uint8_t* base, const uint8_t* record) {
    alignas(16) uint8_t copy[kRecordSize];
    __try {
        memcpy(copy, record, sizeof copy);
        put64(copy + kMade, 0);
        reinterpret_cast<bool (*)(void*)>(const_cast<uint8_t*>(base) + kMake)(copy);
        return reinterpret_cast<void*>(u64(copy + kMade));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
bool guardedPut(uint8_t* record, void* made) {
    __try {
        InterlockedExchangePointer(reinterpret_cast<void**>(record + kMade), made);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
int putAgain() {
    int n = 0;
    for (const Again& a : g_again)
        if (a.made && guardedPut(a.record, a.made)) ++n;
    g_againState = 2;
    return n;
}

// ---- the records -------------------------------------------------------------------------------
constexpr size_t kFields = 0x20;                    // the 416 bytes in the game's object
constexpr size_t kHeader = 0x10C, kFirst = 0x34;   // of them: whether there are wounds and how loose the clothes are, and six wounds
constexpr uint32_t kUpload = 0x050B6BD0;            // marks one to be copied to the card
constexpr uint8_t kUploadBytes[] = {0x0F, 0xB6, 0x41, 0x18, 0xA8, 0x02, 0x74, 0x01, 0xC3, 0x48, 0x8B, 0x51, 0x08, 0x48, 0x85, 0xD2};
struct Skin {
    std::atomic<uint64_t> ped{0};
    std::atomic<uint32_t> w[wound::kPacked] = {}, head{0};
};
Skin g_skins[96];
std::atomic<int> g_top{0};
std::atomic<int> g_fault{0};
void (*g_upload)(uintptr_t) = nullptr;

void onRecord(uintptr_t record, uintptr_t ped) {
    bodyshape::limbPose(ped);
    __try {
        auto* head = reinterpret_cast<uint32_t*>(record + kFields + kHeader);
        for (int i = 0, top = g_top.load(std::memory_order_acquire); i < top; ++i) {
            const Skin& s = g_skins[i];
            if (s.ped.load(std::memory_order_acquire) != ped) continue;
            auto* w = reinterpret_cast<uint32_t*>(record + kFields + kFirst);
            for (int k = 0; k < wound::kPacked; ++k) w[k] = s.w[k].load(std::memory_order_relaxed);
            *head = s.head.load(std::memory_order_relaxed);
            g_upload(record);
            return;
        }
        if (*head) *head = 0, g_upload(record);  // whole again, or somebody else's record now
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_fault.store(1);
    }
}
bool bound() {
    static int state = 0;  // 0 not tried, 1 usable, -1 not
    if (g_fault.load()) return false;
    if (state) return state > 0;
    if (!bodyshape::supported(nullptr)) return state = -1, false;
    const auto base = reinterpret_cast<uintptr_t>(getGameBase());
    bool same = false;
    __try {
        same = !memcmp(reinterpret_cast<const void*>(base + kUpload), kUploadBytes, sizeof kUploadBytes);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (!same) return state = -1, util::log("goreskin: the game's records aren't where 1.0.2.1 has them"), false;
    g_upload = reinterpret_cast<void (*)(uintptr_t)>(base + kUpload);
    if (!bodyshape::recordHook(&onRecord)) return false;  // tried again, or it said why
    state = 1;
    return true;
}
}  // namespace

enum { kNever, kAlways, kOnceTranslated, kOnceWritten };
static bool nativeVersion() {
    static const bool is = [] {
        bool native = false;
        return bodyshape::thisGame(reinterpret_cast<uint64_t>(getGameBase()), &native) && native;
    }();
    return is;
}
static int wanted() {
    char v[16] = {};
    if (GetEnvironmentVariableA("KEROSENE_GORE_SKIN", v, sizeof v) && v[0] == '0') return kNever;
    // A native version may have nothing but programs that were translated beforehand, and none for ours: nobody would be drawn. LarpMoreBetter says whether it
    // translates others as well. Where nothing is known the game's stay, and only limbs come off.
    static const int can = [] {
        if (!nativeVersion()) return int(kAlways);
        if (GetModuleHandleW(L"darner_native.dll")) return util::log("goreskin: Darner: it draws with others' programs from the next start on"), int(kOnceTranslated);
        if (GetModuleHandleW(L"tequila_native.dll")) {
            SetLastError(0);
            char none[2];
            if (GetEnvironmentVariableA(kTaken, none, sizeof none) || GetLastError() != ERROR_ENVVAR_NOT_FOUND) return util::log("goreskin: Tequila: it draws with others' programs from the next start on"), int(kOnceWritten);
            return util::log("goreskin: a Tequila that has only its own programs (1.0.0 and later take others): limbs and flesh only"), int(kNever);
        }
        char only[16] = {};
        const bool does = GetEnvironmentVariableA("LARP_SHADER_PACK_ONLY", only, sizeof only) && only[0] == '0';
        util::log("goreskin: a native version of the game%s", does ? "" : " that has only its own programs: limbs and flesh only");
        return int(does ? kAlways : kNever);
    }();
    return can;
}
void watch() {
    if (handedOver() || wanted() != kAlways) return;  // a reload: the programs were made long ago
    auto* base = reinterpret_cast<uint8_t*>(getGameBase());
    // A native version's imports are left alone: LarpMoreBetter 0.9.1 looks at them while it starts, and doesn't start the game when one isn't its own. Under VISE
    // we can be here before that (issue 7). What the game makes before its device is there to be watched, it makes once more later (again()).
    if (nativeVersion()) {
        g_came = GetTickCount64();
        if (void** t = methodsNow(base)) take(t, "had");
        else util::log("goreskin: the game has no device yet: its programs are made once more when it runs");
        return;
    }
    void** at = nullptr;
    if (base)
        for (uint32_t list : {listed(base), kImports})
            if (list && !at) at = importOf(base, list);
    if (!at || !*at) return util::log("goreskin: the game's device can't be watched (%s)", !base ? "no game yet" : at ? "the import isn't filled in yet" : "no such import");
    g_came = GetTickCount64();
    void* const d = door(kImport, reinterpret_cast<void*>(&createDevice), *at);
    if (d && write(at, d)) g_import = at;
    if (void** t = d ? methodsNow(base) : nullptr) take(t, "had");
}
bool ready() {
    static uint32_t told = ~0u;
    if (g_againState != 2) return false;  // (again() looks first whether they are, and is at it otherwise)
    const bool records = bound();         // with or without them: what is done to a severed limb's copy hangs on it too (none stayed on Tequila)
    const uint32_t have = handedOver();
    if (have != told) told = have, util::log("goreskin: %d of %d programs know wounds", int(__popcnt(have)), gore::kProgramCount);
    for (int i = 0; i < gore::kProgramCount; ++i)  // those for the picture have to be there; without one for the ray tracing (bvh) only its shadow stays whole
        if (!(have >> i & 1) && strncmp(gore::kPrograms[i].name, "bvh_", 4)) return false;
    return records;
}
// Every frame, on the game's script thread, as long as the programs aren't in place: one of them a frame.
void again(double now) {
    if (g_againState == 2) return;
    const auto* base = reinterpret_cast<const uint8_t*>(getGameBase());
    if (!g_againState) {
        g_againState = 2;
        if (handedOver() == kAll || !wanted() || !bodyshape::supported(nullptr)) return;
        if (wanted() == kOnceTranslated && !g_asks) g_asks = true, readOthers();
        if (wanted() == kOnceWritten) {
            std::string taken(32768, 0);
            taken.resize(GetEnvironmentVariableA(kTaken, &taken[0], DWORD(taken.size())));
            const bool has = (";" + taken).find(";" + std::string(kFolder) + "=") != std::string::npos, same = writtenBefore();
            if (has && same) {
                char v[16];
                snprintf(v, sizeof v, "%x", kAll);
                SetEnvironmentVariableA(kEnv, v);
                return util::log("goreskin: Tequila has translated our programs");
            }
            if (same) return util::log("goreskin: our programs are there, but Tequila didn't translate them (its log says why): limbs and flesh only");
            g_asks = g_writes = true;
        }
        static double s_first = 0;
        if (!findRecords(base)) {
            if (!s_first) s_first = now;
            if (nativeVersion() && now - s_first < 30) return void(g_againState = 0);  // (it may be at them still)
            return util::log("goreskin: the game made its programs before this came, and its records of them aren't where 1.0.2.1 has them");
        }
        if (void** t = methodsNow(base)) take(t, "had");
        if (!g_table) return util::log("goreskin: the game made its programs before this came, and its device isn't to be found");
        g_againState = 1;
        if (g_asks) giveBack();
        util::log("goreskin: the game made its programs before this came: it makes %d of them once more", gore::kProgramCount - int(__popcnt(handedOver())));
    }
    static double spent = 0, most = 0;
    for (int k = 0; k < gore::kProgramCount && !g_againAt; ++k) {
        Again& a = g_again[k];
        if (a.made || !a.record || handedOver() >> k & 1) continue;
        const double from = util::now();
        for (int i = 0; i < 3; ++i) write(&g_table[kSlots[i]], &g_doors[i]);
        t_asks = true;
        a.made = guardedMake(base, a.record);
        t_asks = false;
        const double took = (util::now() - from) * 1000;
        spent += took, most = std::max(most, took);
        if (a.made && g_done.load() >> k & 1) return;  // the next one in the next frame
        util::log("goreskin: %s can't be made once more (%s)", gore::kPrograms[k].name, a.made ? "it came by unchanged" : "the game's function gave nothing");
        a.made = nullptr;
        giveBack();
        g_againAt = now;  // those there are go in their places all the same: they count as handed over
    }
    if (!g_againAt) g_againAt = now + 2.5;
    if (now < g_againAt) return;
    if (g_writes) {
        giveBack();
        const bool all = g_done.exchange(0) == kAll && writeAll();
        for (int k = 0; k < gore::kProgramCount; ++k) g_written[k] = {}, g_again[k].made = nullptr;
        g_writes = false, g_shown = all, g_againState = 2;
        return util::log(all ? "goreskin: our programs are written for Tequila: bodies open from the game's next start on" : "goreskin: our programs can't be written for Tequila: limbs and flesh only");
    }
    if (g_asks) {
        giveBack();
        const bool all = g_translated == kAll && g_done.load() == kAll;
        g_others = {};
        if (!all) {
            util::log("goreskin: Darner has translated %d of our %d programs: limbs and flesh only until the game's next start", int(__popcnt(g_translated)), gore::kProgramCount);
            for (Again& a : g_again) a.made = nullptr;
            g_shown = g_done.exchange(0) == kAll, g_againState = 2;
            return;
        }
        char s[16];
        snprintf(s, sizeof s, "%x", kAll);
        SetEnvironmentVariableA(kEnv, s);
    }
    const int n = putAgain();
    util::log("goreskin: %d programs made once more, %.0f ms in all, %.0f at most in a frame", n, spent, most);
}
bool late() { return g_shown || g_againState != 1 && g_import && handedOver() != kAll; }
void set(uint64_t ped, const uint32_t* wounds, int n, uint32_t head) {
    int at = -1, top = g_top.load();
    for (int i = 0; i < top && at < 0; ++i)
        if (g_skins[i].ped.load() == ped) at = i;
    if (n <= 0) {
        if (at >= 0) g_skins[at].ped.store(0, std::memory_order_release);
        return;
    }
    for (int i = 0; i < int(std::size(g_skins)) && at < 0; ++i)
        if (!g_skins[i].ped.load()) at = i;
    if (at < 0) return;
    for (int k = 0; k < wound::kPacked; ++k) g_skins[at].w[k].store(k < n ? wounds[k] : 0u, std::memory_order_relaxed);
    g_skins[at].head.store(head, std::memory_order_relaxed);
    g_skins[at].ped.store(ped, std::memory_order_release);
    if (at >= top) g_top.store(at + 1, std::memory_order_release);
}
void shutdown() {
    if (g_againState == 1 && !g_asks) putAgain();  // the next one takes them for being in place
    if (!g_doors) return;
    if (g_import && *g_import == &g_doors[kImport]) write(g_import, g_doors[kImport].was);
    giveBack();
    for (int i = 0; i <= kImport; ++i)
        if (g_doors[i].was) InterlockedExchangePointer(&g_doors[i].to, g_doors[i].was);
    for (int i = 0; i < 2000 && g_inside.load() > 0; ++i) Sleep(1);
}
#else
void watch() {}
void again(double) {}
bool ready() { return false; }
bool late() { return false; }
void set(uint64_t, const uint32_t*, int, uint32_t) {}
void shutdown() {}
#endif
}  // namespace goreskin
