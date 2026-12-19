// Builds the game on the player's own PC. The toolkit holds no part of the game: the player's own main.dol is
// translated to C here with DolRecomp, the runtime's hooks are added, and the toolkit's compiler builds it.
//
//   builder/dolrecomp.exe      the translator (DolRecomp, GPL-3.0), and zlib's DLL it uses
//   builder/src/               this project's runtime, as source, and replacements.txt (the hooked functions)
//   builder/dolrecomp/         DolRecomp's CPU header and helpers, compiled with the game
//   builder/lib/               the graphics library (aurora and what it uses), prebuilt, and link.rsp
//   builder/toolchain/         GCC and binutils (MSYS2's MinGW-w64 UCRT64 packages), and mingw32-make
//   builder/game.mk            the build
// Work goes to build/ beside the launcher, the game to VacationRecomp-Game.exe, a note of what was built to
// game-build.txt, and the compiler's output to build-log.txt.
#include "builder.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <regex>
#include <set>
#include <sstream>
#include <string_view>
#include <thread>
#include <tuple>
#include <vector>

namespace builder {
namespace {

std::wstring quote(const fs::path& p) { return L"\"" + p.wstring() + L"\""; }

std::string read_text(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    return s;
}

// Runs a program in cwd with the toolkit's compiler first on PATH, its output appended to dir's log. tick() is
// called about once a second while it runs. Returns the exit code, or -1 if it couldn't start.
int run(const fs::path& dir, const fs::path& cwd, const std::wstring& command, const std::function<void()>& tick) {
    std::wstring path = (dir / "builder" / "toolchain" / "bin").wstring() + L";" + (dir / "builder").wstring() + L";";
    wchar_t old_path[32768];
    DWORD got = GetEnvironmentVariableW(L"PATH", old_path, 32768);
    std::wstring new_path = path + (got && got < 32768 ? std::wstring(old_path) : L"");
    // The child gets this environment block: everything as it is, with PATH changed.
    std::wstring block;
    LPWCH env = GetEnvironmentStringsW();
    for (LPWCH p = env; *p; p += wcslen(p) + 1) {
        if (_wcsnicmp(p, L"PATH=", 5) == 0) continue;
        block += p;
        block.push_back(L'\0');
    }
    FreeEnvironmentStringsW(env);
    block += L"PATH=" + new_path;
    block.push_back(L'\0');
    block.push_back(L'\0');

    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    HANDLE log = CreateFileW((dir / "build-log.txt").wstring().c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             &inherit, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    STARTUPINFOW si{sizeof si};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = log;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi{};
    std::wstring cmd = command;
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT,
                             block.data(), cwd.wstring().c_str(), &si, &pi);
    if (!ok) {
        if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
        return -1;
    }
    while (WaitForSingleObject(pi.hProcess, 1000) == WAIT_TIMEOUT)
        if (tick) tick();
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
    return int(code);
}

void note(const fs::path& dir, const std::string& line) {
    std::ofstream f(dir / "build-log.txt", std::ios::app);
    f << "== " << line << "\n";
}

// The runtime replaces some of the game's functions with its own. A call inside one chunk jumps straight to its
// target, so each hook goes right after the function's entry label (what scripts/44_patch_replacements.py does
// for this project's own build). Every chunk is copied to build/chunks with the include made local.
std::string add_hooks(const fs::path& dir) {
    std::vector<std::string> addresses;
    std::istringstream list(read_text(dir / "builder" / "src" / "replacements.txt"));
    std::string line;
    while (std::getline(list, line)) {
        line = line.substr(0, line.find('#'));
        std::istringstream words(line);
        std::string address;
        if (words >> address) {
            for (char& c : address) c = char(toupper((unsigned char)c));
            addresses.push_back(address);
        }
    }
    fs::path from = dir / "build" / "recomp" / "generated" / "chunks", to = dir / "build" / "chunks";
    std::error_code ec;
    fs::create_directories(to, ec);
    struct Chunk {
        uint32_t start;
        fs::path path;
    };
    std::vector<Chunk> chunks;
    static const std::regex start_of(R"(_([0-9A-F]{8})\.c$)");
    for (auto& e : fs::directory_iterator(from, ec)) {
        std::smatch m;
        std::string name = e.path().filename().string();
        if (std::regex_search(name, m, start_of)) chunks.push_back({uint32_t(std::stoul(m[1].str(), nullptr, 16)), e.path()});
    }
    if (chunks.empty()) return "The translation has no code in it. See build-log.txt.";
    std::sort(chunks.begin(), chunks.end(), [](const Chunk& a, const Chunk& b) { return a.start < b.start; });
    std::vector<std::vector<std::string>> hooks(chunks.size());
    for (const std::string& a : addresses) {
        uint32_t value = uint32_t(std::stoul(a, nullptr, 16));
        size_t owner = 0;
        for (size_t i = 0; i < chunks.size() && chunks[i].start <= value; i++) owner = i;
        hooks[owner].push_back(a);
    }
    for (size_t i = 0; i < chunks.size(); i++) {
        std::string text = read_text(chunks[i].path);
        const std::string include = "#include \"../generated.h\"";
        size_t at = text.find(include);
        if (at != std::string::npos)
            text.replace(at, include.size(), "#include \"generated.h\"\nint native_replaced(CPUState* ctx, u32 pc);");
        for (const std::string& a : hooks[i]) {
            // The translator writes Windows line endings; the hook goes after the label's line, whichever ending.
            std::string label = "label_" + a + ":";
            size_t pos = text.find(label);
            size_t end = pos == std::string::npos ? pos : text.find('\n', pos);
            if (pos == std::string::npos || end == std::string::npos || text.find(label, pos + 1) != std::string::npos)
                return "The translation doesn't have the function at " + a + " where the runtime expects it.";
            text.insert(end + 1, "    if (native_replaced(ctx, 0x" + a + "u)) return;\n");
        }
        std::ofstream out(to / chunks[i].path.filename(), std::ios::binary);
        out << text;
        if (!out) return "Couldn't write " + (to / chunks[i].path.filename()).u8string() + ".";
    }
    return "";
}

// ---- Go Vacation's RSO modules (what scripts/rel_build.py does for this project's own build) ----
// Nearly all of the game's code is in modules packed in files/BIN000.DAT. The game unpacks one at a time to the
// bottom of the memory left over after main.dol, the same address every time, and links it there itself. DolRecomp
// reads the older REL format, not RSO, so each module is rewritten as the REL that links to the same bytes at the same
// address; functions are renamed rel<n>_..., since every module uses the same addresses. Keep in step with
// scripts/rel_build.py: both write the same files.
constexpr uint32_t kModuleBase = 0x8020DD60u;  // the bottom of MEM1's arena once main.dol has started
constexpr uint32_t kText = 1;                  // the one section with code; RSO doesn't mark it as REL does

uint32_t be32(const std::string& b, size_t o) {
    if (o + 4 > b.size()) return 0;
    return uint32_t((unsigned char)b[o]) << 24 | uint32_t((unsigned char)b[o + 1]) << 16 |
           uint32_t((unsigned char)b[o + 2]) << 8 | uint32_t((unsigned char)b[o + 3]);
}

void set32(std::string& b, size_t o, uint32_t v) {
    if (o + 4 > b.size()) return;
    for (int i = 0; i < 4; i++) b[o + i] = char(v >> (24 - 8 * i));
}

std::string text_at(const std::string& b, size_t o) {
    if (o >= b.size()) return "";
    size_t end = b.find('\0', o);
    return b.substr(o, end == std::string::npos ? end : end - o);
}

std::string hex8(uint32_t v) {
    char s[9];
    std::snprintf(s, sizeof s, "%08X", v);
    return s;
}

// The game's own compression (its decompressor is at 0x8000C840).
bool unpack(const std::string& in, std::string& out) {
    if (in.size() < 0x20 || be32(in, 0) != 0x5A3F2E00u) return false;
    size_t i = 0x20 + size_t(be32(in, 4)), end = i + be32(in, 8), size = be32(in, 12);
    if (end > in.size()) return false;
    out.clear();
    out.reserve(size);
    while (i + 1 < end) {
        unsigned t = (unsigned char)in[i] | (unsigned char)in[i + 1] << 8;
        i += 2;
        if (t >= 0xFF00) {
            size_t n = (t & 255) + 1;
            if (i + n > in.size()) return false;
            out.append(in, i, n);
            i += n;
        } else {
            size_t n = (t & 31) + 3, d = (t >> 5) + 1;
            if (d > out.size()) return false;
            size_t from = out.size() - d;
            for (size_t k = 0; k < n; k++) out.push_back(out[from + k]);
        }
    }
    return out.size() == size;
}

// Every file in a U8 archive (these are all at its top level), by name.
std::map<std::string, std::string> archive(const std::string& b) {
    std::map<std::string, std::string> files;
    size_t root = be32(b, 4), count = be32(b, root + 8), names = root + 12 * count;
    if (count > 10000) return files;
    for (size_t i = 1; i < count; i++) {
        uint32_t t = be32(b, root + 12 * i), o = be32(b, root + 12 * i + 4), s = be32(b, root + 12 * i + 8);
        if (!(t >> 24) && o <= b.size() && s <= b.size() - o) files[text_at(b, names + (t & 0xFFFFFF))] = b.substr(o, s);
    }
    return files;
}

// main.dol's sections by their number in the symbol table ("static"), as the SDK's RSOListInit sets them (0x8008DDF0).
uint32_t static_section(uint32_t n) {
    switch (n) {
    case 1: return 0x80004000u;
    case 2: return 0x80007540u;
    case 5: return 0x801419E0u;
    case 6: return 0x8014BFE0u;
    case 7: return 0x8017FAC0u;
    case 8: return 0x8017D2C0u;
    case 9: return 0x8017E820u;
    case 11: return 0x8017DC80u;
    case 12: return 0x8017FAA0u;
    default: return 0;
    }
}

struct Module {
    uint32_t number = 0, code_end = 0;
    std::string name, plf, data;
    std::string declarations; // for rel_table.c
    std::set<std::string> wanted; // addresses its relocations and exports name
};

// The RSO module as a version 3 REL: same sections at the same offsets, so the same addresses once linked.
std::string to_rel(Module& m, const std::map<std::string, uint32_t>& symbols, std::string& rel) {
    const std::string& b = m.data;
    uint32_t h[22];
    for (int i = 0; i < 22; i++) h[i] = be32(b, 4 * i);
    uint32_t count = h[2], fix = h[14]; // external relocations onward are dropped, and BSS follows
    if (count < 2 || count > 64 || fix > b.size()) return "The module " + m.name + " is damaged.";
    struct Section { uint32_t offset, size; };
    std::vector<Section> sections;
    uint32_t first = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < count; i++) {
        sections.push_back({be32(b, h[3] + 8 * i), be32(b, h[3] + 8 * i + 4)});
        if (sections[i].offset & ~1u) first = std::min(first, sections[i].offset & ~1u);
    }
    if (0x4C + 8 * count > first) return "The module " + m.name + " has no room for its header.";
    std::vector<uint32_t> imports;
    for (uint32_t i = 0; i < h[20] / 12; i++) {
        std::string name = text_at(b, size_t(h[21]) + be32(b, h[19] + 12 * i));
        auto s = symbols.find(name);
        if (s == symbols.end()) return "The module " + m.name + " needs " + name + ", which main.dol doesn't have.";
        imports.push_back(s->second);
    }
    struct Reloc {
        uint32_t at, kind, section, add;
        bool operator<(const Reloc& o) const { return std::tie(at, kind, section, add) < std::tie(o.at, o.kind, o.section, o.add); }
    };
    rel = b.substr(0, fix);
    std::vector<Reloc> relocs[2]; // [0] against main.dol, [1] against itself
    for (uint32_t i = 0; i < h[13] / 12; i++) {
        uint32_t at = be32(b, h[12] + 12 * i), info = be32(b, h[12] + 12 * i + 4), add = be32(b, h[12] + 12 * i + 8);
        relocs[1].push_back({at, info & 255, info >> 8, add});
        if (info >> 8 == kText) m.wanted.insert(hex8(kModuleBase + sections[kText].offset + add));
    }
    for (uint32_t i = 0; i < h[15] / 12; i++) {
        uint32_t at = be32(b, h[14] + 12 * i), info = be32(b, h[14] + 12 * i + 4), add = be32(b, h[14] + 12 * i + 8);
        if (info >> 8 >= imports.size()) return "The module " + m.name + " is damaged.";
        uint32_t target = imports[info >> 8] + add;
        if ((info & 255) == 109) { // R_PPC_EMB_SDA21: small data, over r13 or r2 as the game's linker (0x8008EA60) does
            uint32_t reg = 0, base = 0;
            if (target >= static_section(8) && target < static_section(9)) reg = 13, base = 0x801852C0u; // .sdata, .sbss
            else if (target >= static_section(9) && target < static_section(7)) reg = 2, base = 0x80186820u; // .sdata2, .sbss2
            set32(rel, at, (be32(rel, at) & 0xFFE00000u) | reg << 16 | ((target - base) & 0xFFFFu));
        }
        else
            relocs[0].push_back({at, info & 255, 0, target});
    }
    for (uint32_t i = 0; i < h[17] / 16; i++)
        if (be32(b, h[16] + 16 * i + 8) == kText)
            m.wanted.insert(hex8(kModuleBase + sections[kText].offset + be32(b, h[16] + 16 * i + 4)));
    for (int i = 0; i < 3; i++) m.wanted.insert(hex8(kModuleBase + sections[kText].offset + h[9 + i])); // prolog, epilog, unresolved

    std::string table;
    auto entry = [&](uint32_t step, uint32_t kind, uint32_t section, uint32_t add) {
        table.push_back(char(step >> 8)), table.push_back(char(step));
        table.push_back(char(kind)), table.push_back(char(section));
        for (int i = 0; i < 4; i++) table.push_back(char(add >> (24 - 8 * i)));
    };
    size_t starts[2];
    for (int k = 0; k < 2; k++) {
        starts[k] = table.size();
        std::sort(relocs[k].begin(), relocs[k].end());
        uint32_t where = 0xFFFFFFFFu, p = 0;
        for (const Reloc& r : relocs[k]) {
            uint32_t mine = 0;
            while (mine < count && !((sections[mine].offset & ~1u) && r.at >= (sections[mine].offset & ~1u) &&
                                     r.at < (sections[mine].offset & ~1u) + sections[mine].size))
                mine++;
            if (mine == count) return "The module " + m.name + " is damaged.";
            if (mine != where) {
                where = mine, p = sections[mine].offset & ~1u;
                entry(0, 202, mine, 0);
            }
            for (; r.at - p > 0xFFFF; p += 0xFFFF) entry(0xFFFF, 201, 0, 0);
            entry(r.at - p, r.kind, r.section, r.add);
            p = r.at;
        }
        entry(0, 203, 0, 0);
    }
    size_t table_at = (rel.size() + 31) & ~size_t(31), imports_at = table_at + table.size();
    rel.resize(table_at, '\0');
    rel += table;
    rel.resize(rel.size() + 16, '\0');
    set32(rel, imports_at, 0), set32(rel, imports_at + 4, uint32_t(table_at + starts[0]));
    set32(rel, imports_at + 8, m.number), set32(rel, imports_at + 12, uint32_t(table_at + starts[1]));
    const uint32_t top[12] = {m.number, 0, 0, count, 0x4C, 0, 0, 3, h[7], uint32_t(table_at), uint32_t(imports_at), 16};
    for (int i = 0; i < 12; i++) set32(rel, 4 * i, top[i]);
    for (int i = 0; i < 3; i++) rel[0x30 + i] = b[0x20 + i], set32(rel, 0x34 + 4 * i, h[9 + i]);
    rel[0x33] = 0;
    set32(rel, 0x40, 32), set32(rel, 0x44, 32), set32(rel, 0x48, fix);
    for (uint32_t i = 0; i < count; i++) {
        set32(rel, 0x4C + 8 * i, sections[i].offset | (i == kText));
        set32(rel, 0x50 + 8 * i, sections[i].size);
    }
    m.code_end = kModuleBase + sections[kText].offset + sections[kText].size;
    m.plf = text_at(b.substr(h[4], h[5]), 0);
    return "";
}

// ---- Slimming: DolRecomp gives every instruction a label the chunk can be entered at. That's right for a main.dol,
// where anything might be a target, but it keeps the compiler from joining any two instructions, and a module says in
// its relocations every address in it that's ever used. So only the real targets keep their entry: branch targets,
// the instruction after each call, the addresses the relocations name, and the first floating-point instruction of
// each straight run (the system switches floating point on lazily, and goes back to the instruction that asked).
// The modules compile several times faster and smaller like this, and run faster.
bool is_hex8(std::string_view s) {
    if (s.size() < 8) return false;
    for (int i = 0; i < 8; i++)
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'A' && s[i] <= 'F'))) return false;
    return true;
}

std::string_view stripped(std::string_view l) {
    while (!l.empty() && (l.front() == ' ' || l.front() == '\t')) l.remove_prefix(1);
    while (!l.empty() && (l.back() == ' ' || l.back() == '\t')) l.remove_suffix(1);
    return l;
}

bool starts(std::string_view l, std::string_view with) { return l.substr(0, with.size()) == with; }

bool is_label(std::string_view l) { return l.size() == 15 && starts(l, "label_") && l[14] == ':' && is_hex8(l.substr(6)); }

// "ctx->pc = 0x80001234u;" or the same for lr, at the start of l: its address, or nothing.
std::string_view address_set(std::string_view l) {
    if ((starts(l, "ctx->pc = 0x") || starts(l, "ctx->lr = 0x")) && l.size() >= 22 && is_hex8(l.substr(12)) && l.substr(20, 2) == "u;")
        return l.substr(12, 8);
    return {};
}

bool only_address_set(std::string_view l) {
    l = stripped(l);
    return l.size() == 22 && !address_set(l).empty();
}

struct Block {
    std::string_view address;
    std::vector<std::string_view> lines;
};

// A chunk may start with loops DolRecomp gave functions of their own; only its last function has the entry switch.
struct Function {
    std::vector<std::string_view> head; // up to its first label
    std::vector<Block> blocks;
};

struct Chunk {
    std::string file, text;
    std::vector<Function> functions;
};

void split_chunk(Chunk& c) {
    std::string_view t = c.text;
    c.functions.emplace_back();
    for (size_t at = 0; at <= t.size();) {
        size_t end = t.find('\n', at);
        if (end == std::string_view::npos) end = t.size();
        std::string_view l = t.substr(at, end - at);
        if (!l.empty() && l.back() == '{' && (starts(l, "static void ") || starts(l, "void ")) && !c.functions.back().blocks.empty())
            c.functions.emplace_back();
        Function& f = c.functions.back();
        if (is_label(l)) f.blocks.push_back({l.substr(6, 8), {}});
        else if (f.blocks.empty()) f.head.push_back(l);
        else f.blocks.back().lines.push_back(l);
        at = end + 1;
    }
}

// Every address a chunk's own code names as somewhere to go, in this chunk or another.
void entry_targets(const Function& c, std::set<std::string>& found) {
    for (const Block& b : c.blocks)
        for (size_t i = 0; i < b.lines.size(); i++) {
            std::string_view l = b.lines[i];
            if (i == 0 && only_address_set(l)) continue; // the instruction's own address, which every one starts by noting
            for (size_t p = l.find("goto label_"); p != std::string_view::npos; p = l.find("goto label_", p + 1))
                if (l.size() > p + 19 && l[p + 19] == ';' && is_hex8(l.substr(p + 11))) found.emplace(l.substr(p + 11, 8));
            for (size_t p = l.find("ctx->"); p != std::string_view::npos; p = l.find("ctx->", p + 1)) {
                std::string_view a = address_set(l.substr(p));
                if (!a.empty()) found.emplace(a);
            }
        }
}

std::string slim(const Function& c, const std::set<std::string>& wanted) {
    std::set<std::string_view> keep;
    std::string body;
    bool fp_ready = false;
    auto put = [&](std::string_view l) { body.append(l), body.push_back('\n'); };
    for (size_t n = 0; n < c.blocks.size(); n++) {
        const Block& b = c.blocks[n];
        bool enter = n == 0 || wanted.count(std::string(b.address));
        if (enter) fp_ready = false;
        size_t check = 0;
        while (check < b.lines.size() && !starts(stripped(b.lines[check]), "if (!ppc_fp_available_inline(ctx, ")) check++;
        size_t skip = b.lines.size(), from = 0;
        if (check < b.lines.size()) {
            if (fp_ready) skip = check;
            else enter = fp_ready = true;
        }
        if (enter) {
            keep.insert(b.address);
            body += "label_", body.append(b.address), body += ":\n";
        } else if (!b.lines.empty() && only_address_set(b.lines[0])) {
            bool uses = false;
            for (size_t i = 1; i < b.lines.size(); i++)
                if (i != skip && (b.lines[i].find("return;") != std::string_view::npos || b.lines[i].find("ctx->pc") != std::string_view::npos))
                    uses = true;
            if (!uses) from = 1;
        }
        for (size_t i = from; i < b.lines.size(); i++)
            if (i != skip) put(b.lines[i]);
    }
    if (!body.empty()) body.pop_back();
    std::string top;
    for (size_t i = 0; i < c.head.size(); i++) {
        std::string_view l = c.head[i];
        if (starts(l, "    case 0x") && l.size() >= 19 && !keep.count(l.substr(11, 8))) continue;
        top.append(l), top.push_back('\n');
    }
    const std::string last = "    default: return;\n    }\n"; // an address nothing named: say so, don't run on
    if (top.size() >= last.size() && top.compare(top.size() - last.size(), last.size(), last) == 0)
        top.replace(top.size() - last.size(), last.size(), "    default: rel_no_entry(ctx); return;\n    }\n");
    return top + body;
}

bool is_ident(char c) { return std::isalnum((unsigned char)c) || c == '_'; }

// func_XXXXXXXX (upper-case hex) becomes rel<id>_XXXXXXXX, so modules sharing a slot don't collide.
std::string rename_functions(const std::string& text, uint32_t id) {
    const std::string prefix = "rel" + std::to_string(id) + "_";
    std::string out;
    out.reserve(text.size() + text.size() / 32);
    size_t i = 0;
    while (true) {
        size_t f = text.find("func_", i);
        if (f == std::string::npos) {
            out.append(text, i, std::string::npos);
            return out;
        }
        out.append(text, i, f - i);
        bool ok = (f == 0 || !is_ident(text[f - 1])) && f + 13 <= text.size() && (f + 13 == text.size() || !is_ident(text[f + 13]));
        for (size_t k = 0; ok && k < 8; k++) {
            char c = text[f + 5 + k];
            ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F');
        }
        if (ok) {
            out += prefix;
            out.append(text, f + 5, 8);
            i = f + 13;
        } else {
            out += "func_";
            i = f + 5;
        }
    }
}

std::vector<std::string> function_names(const std::string& text) {
    std::vector<std::string> names;
    for (size_t f = text.find("void func_"); f != std::string::npos; f = text.find("void func_", f + 1))
        if (f + 18 <= text.size() && text[f + 18] == '(') names.push_back(text.substr(f + 10, 8));
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

void unix_lines(std::string& text) { text.erase(std::remove(text.begin(), text.end(), '\r'), text.end()); }

// One module: rewritten as a REL, translated, slimmed and put in out. The module's lines for rel_table.c go in m.
std::string build_module(const fs::path& dir, const fs::path& gen, const fs::path& out, Module& m,
                         const std::map<std::string, uint32_t>& symbols) {
    std::error_code ec;
    std::string rel, problem = to_rel(m, symbols, rel), id = std::to_string(m.number);
    if (!problem.empty()) return problem;
    m.data.clear(), m.data.shrink_to_fit();
    fs::path to = gen / m.name, file = gen / (m.name + ".rel");
    fs::create_directories(to, ec);
    {
        std::ofstream f(file, std::ios::binary);
        f << rel;
        if (!f) return "Couldn't write the modules: is the disk full?";
    }
    std::string base = "0x" + hex8(kModuleBase);
    int code = run(dir, to, quote(dir / "builder" / "dolrecomp.exe") + L" --cpu broadway --rel-base " +
                                std::wstring(base.begin(), base.end()) + L" " + quote(file) + L" SGVEAF " + quote(to), nullptr);
    if (code != 0) return "The translator stopped on the module " + m.name + " (exit code " + std::to_string(code) + "). See build-log.txt.";
    std::vector<std::unique_ptr<Chunk>> chunks;
    for (auto& e : fs::directory_iterator(to / "generated" / "chunks", ec)) {
        auto c = std::make_unique<Chunk>();
        c->file = e.path().filename().string();
        std::string text = read_text(e.path());
        unix_lines(text);
        const std::string include = "#include \"../generated.h\"";
        size_t at = text.find(include);
        if (at != std::string::npos) text.replace(at, include.size(), "void rel_no_entry(CPUState* ctx);");
        c->text = rename_functions(text, m.number);
        split_chunk(*c);
        for (const Function& f : c->functions) entry_targets(f, m.wanted);
        chunks.push_back(std::move(c));
    }
    if (chunks.empty()) return "The translation of " + m.name + " has no code in it.";
    for (auto& c : chunks) {
        std::ofstream f(out / ("rel" + id + "_" + c->file), std::ios::binary);
        for (size_t i = 0; i < c->functions.size(); i++) f << (i ? "\n" : "") << slim(c->functions[i], m.wanted);
        if (!f) return "Couldn't write the modules' code: is the disk full?";
    }
    std::string header = read_text(to / "generated" / "generated.h");
    unix_lines(header);
    size_t start = header.find("static inline DolRecompFunction dolrecomp_find_original(u32 address) {\n");
    size_t stop = start == std::string::npos ? start : header.find("\n}\n", start);
    if (stop == std::string::npos) return "The translation of " + m.name + " has no function table.";
    start = header.find('\n', start) + 1;
    for (const std::string& name : function_names(header)) m.declarations += "void rel" + id + "_" + name + "(CPUState* ctx);\n";
    m.declarations += "static DolRecompFunction rel_find_" + id + "(u32 address) {\n" +
                      rename_functions(header.substr(start, stop - start), m.number) + "\n}\n\n";
    fs::remove_all(to, ec);  // the slimmed copies are made; this saves gigabytes
    fs::remove(file, ec);
    return "";
}

std::string build_modules(const fs::path& dir, const fs::path& game, unsigned jobs,
                          const std::function<void(const std::string&)>& say) {
    std::error_code ec;
    fs::path work = dir / "build", gen = work / "relgen", out = work / "rel" / "chunks";
    fs::create_directories(gen, ec);
    fs::create_directories(out, ec);
    say("Unpacking the game's modules...");
    std::vector<Module> modules;
    std::map<std::string, uint32_t> symbols; // what main.dol offers the modules, by name
    for (auto& [name, packed] : archive(read_text(game / "files" / "BIN000.DAT"))) {
        std::string b;
        if (!unpack(packed, b)) return "Couldn't unpack the module " + name + ".";
        if (name == "static") {
            for (uint32_t i = 0; i < be32(b, 68) / 16; i++) {
                size_t at = size_t(be32(b, 64)) + 16 * i;
                symbols[text_at(b, size_t(be32(b, 72)) + be32(b, at))] = static_section(be32(b, at + 8)) + be32(b, at + 4);
            }
            continue;
        }
        Module m;
        m.number = uint32_t(modules.size()) + 1;
        m.name = name;
        m.data = std::move(b);
        modules.push_back(std::move(m));
    }
    if (modules.empty() || symbols.empty()) return "The game's files/BIN000.DAT has no modules. Is this Go Vacation (USA)?";

    // Several at a time; each in its own output folder.
    std::atomic<size_t> next{0}, finished{0};
    std::vector<std::string> problems(modules.size());
    std::vector<std::thread> workers;
    for (unsigned t = 0; t < std::max(1u, jobs); t++)
        workers.emplace_back([&]() {
            for (size_t i; (i = next++) < modules.size(); finished++) problems[i] = build_module(dir, gen, out, modules[i], symbols);
        });
    while (finished < modules.size()) {
        say("Translating the game's modules: " + std::to_string(finished.load()) + " of " + std::to_string(modules.size()) + "...");
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    for (auto& w : workers) w.join();
    for (const std::string& p : problems)
        if (!p.empty()) return p;

    std::ofstream t(work / "rel" / "rel_table.c", std::ios::binary);
    t << "/* Made by scripts/rel_build.py: every translated module and its lookup. */\n#include \"generated.h\"\n#include \"rel.h\"\n\n";
    for (const Module& m : modules) t << m.declarations;
    t << "const RelModule rel_modules[] = {\n";
    for (const Module& m : modules) {
        std::string plf;
        for (char c : m.plf) plf += c == '\\' ? std::string("\\\\") : std::string(1, c);
        t << "    {\"" << m.name << "\", \"" << plf << "\", 0x" << hex8(kModuleBase) << "u, 0x" << hex8(m.code_end) << "u, rel_find_" << m.number << "},\n";
    }
    t << "};\nconst unsigned rel_module_count = sizeof rel_modules / sizeof *rel_modules;\n";
    t.close();
    if (!t) return "Couldn't write the module table.";
    fs::remove_all(gen, ec);
    return "";
}

int count_files(const fs::path& folder, const std::string& extension) {
    int n = 0;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(folder, ec))
        if (e.path().extension() == extension) n++;
    return n;
}

std::string mode_name(Mode m) { return m == Mode::Measuring ? "measuring" : m == Mode::Fast ? "fast" : "plain"; }

}  // namespace

bool available(const fs::path& dir) { return fs::exists(dir / "builder" / "game.mk"); }

std::string version(const fs::path& dir) { return trim(read_text(dir / "builder" / "version.txt")); }

fs::path game_exe(const fs::path& dir) { return dir / "VacationRecomp-Game.exe"; }

bool built(const fs::path& dir, const std::string& dol_hash, Mode* mode) {
    if (!fs::exists(game_exe(dir))) return false;
    std::istringstream s(read_text(dir / "game-build.txt"));
    std::string v, h, m;
    std::getline(s, v);
    std::getline(s, h);
    std::getline(s, m);
    if (trim(v) != version(dir) || trim(h) != dol_hash) return false;
    if (mode) *mode = trim(m) == "measuring" ? Mode::Measuring : trim(m) == "fast" ? Mode::Fast : Mode::Plain;
    return true;
}

int measured_files(const fs::path& dir) { return count_files(dir / "build" / "obj", ".gcda"); }

std::string build(const fs::path& dir, const fs::path& main_dol, const std::string& dol_hash, Mode mode,
                  const std::function<void(const std::string&)>& say) {
    std::error_code ec;
    fs::path work = dir / "build", obj = work / "obj";
    unsigned jobs = std::max(1u, std::thread::hardware_concurrency());
    note(dir, "building (" + mode_name(mode) + ") with toolkit " + version(dir));

    if (mode != Mode::Fast) {
        // A fresh translation each time: it takes seconds, and old objects or counts can't leak in.
        fs::remove_all(work, ec);
        if (fs::exists(work)) return "Couldn't clear the old build folder: is the game still running?";
        fs::create_directories(work / "recomp", ec);
        say("Translating your game's code (this part takes seconds)...");
        // It runs in its own output folder, as it may write beside where it runs.
        int code = run(dir, work / "recomp", quote(dir / "builder" / "dolrecomp.exe") + L" --cpu broadway -j" + std::to_wstring(jobs) + L" " +
                                quote(main_dol) + L" SGVEAF " + quote(work / "recomp"), nullptr);
        if (code != 0) return "The translator stopped (exit code " + std::to_string(code) + "). See build-log.txt.";
        say("Adding the runtime's hooks...");
        std::string problem = add_hooks(dir);
        if (!problem.empty()) return problem;
        fs::remove_all(work / "recomp" / "generated" / "chunks", ec);  // build/chunks has the copies now
        problem = build_modules(dir, main_dol.parent_path().parent_path(), jobs, say);
        if (!problem.empty()) return problem;
    } else {
        if (measured_files(dir) == 0) return "There are no measurements yet: play the game for a while first, then close it.";
        // The counts stay; the objects go, so everything is compiled again with them.
        for (auto& e : fs::directory_iterator(obj, ec))
            if (e.path().extension() == ".o") fs::remove(e.path(), ec);
    }

    int total = count_files(work / "chunks", ".c") + count_files(work / "rel" / "chunks", ".c") +
                count_files(dir / "builder" / "src", ".c") + 2;
    std::atomic<bool> done{false};
    auto progress = [&]() {
        int made = count_files(obj, ".o");
        const char* what = mode == Mode::Fast ? "Building the faster version" : mode == Mode::Measuring ? "Building the measuring version"
                                                                                                         : "Building the game";
        say(std::string(what) + ": " + std::to_string(std::min(made, total)) + " of " + std::to_string(total) +
            " parts compiled. This takes a while; the launcher can stay open.");
    };
    progress();
    std::wstring pgo = mode == Mode::Measuring ? L" PGO=gen" : mode == Mode::Fast ? L" PGO=use" : L"";
    fs::remove(game_exe(dir), ec);
    if (fs::exists(game_exe(dir))) return "Couldn't replace the game: close it first.";
    std::string v = version(dir);  // one copy: a range needs both ends from the same string
    int code = run(dir, dir, quote(dir / "builder" / "toolchain" / "bin" / "mingw32-make.exe") + L" -f builder/game.mk -j" +
                            std::to_wstring(jobs) + L" VERSION=" + std::wstring(v.begin(), v.end()) + pgo,
                   progress);
    if (code != 0 || !fs::exists(game_exe(dir)))
        return "The compiler stopped (exit code " + std::to_string(code) + "). The end of build-log.txt says why.";

    std::ofstream stamp(dir / "game-build.txt", std::ios::trunc);
    stamp << version(dir) << "\n" << dol_hash << "\n" << mode_name(mode) << "\n";
    if (mode == Mode::Plain) fs::remove_all(work, ec);  // nothing more is needed from it
    note(dir, "built (" + mode_name(mode) + ")");
    return "";
}

}  // namespace builder
