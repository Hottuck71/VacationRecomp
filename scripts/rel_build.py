"""Translates Go Vacation's RSO modules with DolRecomp, each for the one address the game loads modules at.

Nearly all of the game's code is in modules packed in files/BIN000.DAT. The game unpacks one at a time to the bottom
of the memory left over after main.dol, the same address every time, and links it there itself. DolRecomp reads the
older REL format, not RSO, so each module is rewritten as the REL that links to the same bytes at the same address;
functions are renamed rel<n>_..., since every module uses the same addresses. The launcher's builder.cpp does the
same on the player's PC. Keep the two in step.

usage: python rel_build.py <DATA folder> <dolrecomp.exe> <work_dir> <out_dir> [-jN]
  <out_dir>/chunks/rel<n>_*.c and <out_dir>/rel_table.c
"""
import hashlib
import os
import re
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

BASE = 0x8020DD60  # where every module lands: the bottom of MEM1's arena once main.dol has started
# main.dol's sections by their number in the symbol table ("static"), as the SDK's RSOListInit sets them (0x8008DDF0).
STATIC = {1: 0x80004000, 2: 0x80007540, 5: 0x801419E0, 6: 0x8014BFE0, 7: 0x8017FAC0, 8: 0x8017D2C0,
          9: 0x8017E820, 11: 0x8017DC80, 12: 0x8017FAA0, 0xFFF1: 0}

TEXT = 1  # the one section with code; RSO doesn't mark it as REL does


def small_data(address):
    """The register that reaches an address of main.dol, and that register's value (set at 0x8000428C)."""
    if STATIC[8] <= address < STATIC[9]:  # .sdata, .sbss
        return 13, 0x801852C0
    if STATIC[9] <= address < STATIC[7]:  # .sdata2, .sbss2
        return 2, 0x80186820
    return 0, 0


def u32s(b, o, n):
    return struct.unpack_from(f">{n}I", b, o)


def cstr(b, o):
    return b[o:b.index(0, o)].decode("latin-1")


def unpack(b):
    """The game's own compression (its decompressor is at 0x8000C840)."""
    magic, skip, packed, size = u32s(b, 0, 4)
    if magic != 0x5A3F2E00:
        raise SystemExit("not a packed file")
    i = 0x20 + skip
    end = i + packed
    out = bytearray()
    while i < end:
        t = b[i] | b[i + 1] << 8
        i += 2
        if t >= 0xFF00:
            n = (t & 255) + 1
            out += b[i:i + n]
            i += n
        else:
            n, d = (t & 31) + 3, (t >> 5) + 1
            if d >= n:
                out += out[len(out) - d:len(out) - d + n]
            else:
                for _ in range(n):
                    out.append(out[-d])
    if len(out) != size:
        raise SystemExit("a packed file didn't unpack to its size")
    return bytes(out)


def archive(b):
    """name -> data for every file in a U8 archive (these are all at its top level)."""
    root = u32s(b, 4, 1)[0]
    count = u32s(b, root + 8, 1)[0]
    names = root + 12 * count
    for i in range(1, count):
        t, o, s = u32s(b, root + 12 * i, 3)
        if not t >> 24:
            yield cstr(b, names + (t & 0xFFFFFF)), b[o:o + s]


def exports(b):
    h = u32s(b, 0, 22)
    table = {}
    for i in range(h[17] // 16):
        name, value, section, _ = u32s(b, h[16] + 16 * i, 4)
        table[cstr(b, h[18] + name)] = STATIC[section] + value
    return table


def to_rel(b, number, symbols):
    """The RSO module as a version 3 REL: same sections at the same offsets, so the same addresses once linked."""
    h = u32s(b, 0, 22)
    count, sections = h[2], [u32s(b, h[3] + 8 * i, 2) for i in range(h[2])]
    fix = h[14]  # RSOGetFixedSize(module, 2): external relocations onward are dropped, and BSS follows
    out = bytearray(b[:fix])
    imports = [symbols[cstr(b, h[21] + u32s(b, h[19] + 12 * i, 1)[0])] for i in range(h[20] // 12)]
    relocs = {0: [], number: []}
    for i in range(h[13] // 12):
        at, info, add = u32s(b, h[12] + 12 * i, 3)
        relocs[number].append((at, info & 255, info >> 8, add))
    for i in range(h[15] // 12):
        at, info, add = u32s(b, h[14] + 12 * i, 3)
        target = (imports[info >> 8] + add) & 0xFFFFFFFF
        if info & 255 == 109:  # R_PPC_EMB_SDA21: small data, reached over r13 or r2, as the game's linker (0x8008EA60) does
            register, base = small_data(target)
            word = u32s(out, at, 1)[0]
            struct.pack_into(">I", out, at, word & 0xFFE00000 | register << 16 | target - base & 0xFFFF)
            continue
        relocs[0].append((at, info & 255, 0, target))
    first = min(o & ~1 for o, s in sections if o & ~1)
    if 0x4C + 8 * count > first:
        raise SystemExit("no room for a REL header")
    table = bytearray()
    starts = {}
    spans = [(o & ~1, (o & ~1) + s, i) for i, (o, s) in enumerate(sections) if o & ~1]
    for module in (0, number):
        starts[module] = len(table)
        where, p = -1, 0
        for at, kind, section, add in sorted(relocs[module]):
            mine = next(i for lo, hi, i in spans if lo <= at < hi)
            if mine != where:
                where, p = mine, sections[mine][0] & ~1
                table += struct.pack(">HBBI", 0, 202, mine, 0)
            while at - p > 0xFFFF:
                table += struct.pack(">HBBI", 0xFFFF, 201, 0, 0)
                p += 0xFFFF
            table += struct.pack(">HBBI", at - p, kind, section, add)
            p = at
        table += struct.pack(">HBBI", 0, 203, 0, 0)
    table_at = (len(out) + 31) & ~31
    out += bytes(table_at - len(out)) + table
    imports_at = len(out)
    for module in (0, number):
        out += struct.pack(">II", module, table_at + starts[module])
    section_of = lambda field: b[0x20 + field]
    struct.pack_into(">12I", out, 0, number, 0, 0, count, 0x4C, 0, 0, 3, h[7], table_at, imports_at, 16)
    struct.pack_into(">4B", out, 0x30, section_of(0), section_of(1), section_of(2), 0)
    struct.pack_into(">3I", out, 0x34, h[9], h[10], h[11])
    struct.pack_into(">3I", out, 0x40, 32, 32, fix)
    for i, (o, s) in enumerate(sections):
        struct.pack_into(">2I", out, 0x4C + 8 * i, o | (i == TEXT), s)
    code_end = sections[TEXT][0] + sections[TEXT][1]
    used = {f"{BASE + (sections[TEXT][0] + add):08X}" for _, _, section, add in relocs[number] if section == TEXT}
    used.update(f"{BASE + (sections[TEXT][0] + u32s(b, h[16] + 16 * i + 4, 1)[0]):08X}" for i in range(h[17] // 16)
                if u32s(b, h[16] + 16 * i + 8, 1)[0] == TEXT)
    used.update(f"{BASE + sections[TEXT][0] + h[9 + i]:08X}" for i in range(3))  # prolog, epilog, unresolved
    return bytes(out), BASE + code_end, (BASE + fix + 31 & ~31) + h[7], used


# ---- Slimming: DolRecomp gives every instruction a label the chunk can be entered at. That's right for a main.dol,
# where anything might be a target, but it keeps the compiler from joining any two instructions, and a module says in
# its relocations every address in it that's ever used. So only the real targets keep their entry: branch targets,
# the instruction after each call, the addresses the relocations name, and the first floating-point instruction of
# each straight run (the system switches floating point on lazily, and goes back to the instruction that asked).
# The modules compile several times faster and smaller like this, and run faster.
LABEL = re.compile(r"^label_([0-9A-F]{8}):$")
GOTO = re.compile(r"goto label_([0-9A-F]{8});")
PC_SET = re.compile(r"ctx->(?:pc|lr) = 0x([0-9A-F]{8})u;")
FP_CHECK = "if (!ppc_fp_available_inline(ctx, "


def split_chunk(text):
    """A chunk's functions, each (lines up to its first label, [(address, lines)] per instruction). A chunk may start
    with loops DolRecomp gave functions of their own; only the last function has the entry switch."""
    functions, head, blocks = [], [], None
    for l in text.split("\n"):
        m = LABEL.match(l)
        if l.endswith("{") and l.startswith(("static void ", "void ")) and blocks is not None:
            functions.append((head, blocks))
            head, blocks = [], None
        if m:
            blocks = blocks or []
            blocks.append((m[1], []))
        else:
            (head if blocks is None else blocks[-1][1]).append(l)
    return functions + [(head, blocks or [])]


def entry_targets(blocks):
    """Every address a chunk's own code names as somewhere to go, in this chunk or another."""
    found = set()
    for address, lines in blocks:
        for i, l in enumerate(lines):
            if i == 0 and PC_SET.fullmatch(l.strip()):
                continue  # the instruction's own address, which every one starts by noting
            found.update(GOTO.findall(l))
            found.update(PC_SET.findall(l))
    return found


def slim(head, blocks, wanted):
    keep, fp_ready, out = set(), False, []
    for n, (address, lines) in enumerate(blocks):
        enter = n == 0 or address in wanted
        if enter:
            fp_ready = False
        check = next((i for i, l in enumerate(lines) if l.strip().startswith(FP_CHECK)), -1)
        if check >= 0 and fp_ready:
            lines = lines[:check] + lines[check + 1:]
        elif check >= 0:
            enter = fp_ready = True
        if enter:
            keep.add(address)
            out.append(f"label_{address}:")
        elif PC_SET.fullmatch(lines[0].strip()) and not any("return;" in l or "ctx->pc" in l for l in lines[1:]):
            lines = lines[1:]
        out += lines
    top = [l for l in head if not l.startswith("    case 0x") or l[11:19] in keep]
    if top[-2:] == ["    default: return;", "    }"]:
        top[-2] = "    default: rel_no_entry(ctx); return;"  # an address nothing named: say so, don't run on
    return "\n".join(top + out)


FUNC = re.compile(r"\bfunc_([0-9A-F]{8})\b")


def main():
    data, dolrecomp, work, out = sys.argv[1:5]
    jobs = next((int(a[2:]) for a in sys.argv if a.startswith("-j")), os.cpu_count() or 4)
    out_chunks = os.path.join(out, "chunks")
    os.makedirs(out_chunks, exist_ok=True)
    os.makedirs(work, exist_ok=True)
    packed = dict(archive(open(os.path.join(data, "files", "BIN000.DAT"), "rb").read()))
    with ThreadPoolExecutor(jobs) as pool:
        files = dict(zip(packed, pool.map(unpack, packed.values())))
    symbols = exports(files.pop("static"))

    def one(item):
        number, name = item
        b = files[name]
        rel, code_end, end, wanted = to_rel(b, number, symbols)
        path = os.path.join(work, name + ".rel")
        gen = os.path.join(work, name)
        stamp = os.path.join(gen, "stamp.txt")
        want = f"{BASE:08X} {hashlib.sha256(rel).hexdigest()}\n"
        if not (os.path.exists(stamp) and open(stamp).read() == want):
            open(path, "wb").write(rel)
            os.makedirs(gen, exist_ok=True)
            r = subprocess.run([dolrecomp, "--cpu", "broadway", "--rel-base", f"0x{BASE:08X}", path, "SGVEAF", gen],
                               capture_output=True, text=True)
            if r.returncode:
                raise SystemExit(f"dolrecomp failed on {name}:\n{r.stdout}\n{r.stderr}")
            open(stamp, "w").write(want)
        gen = os.path.join(gen, "generated")
        chunks = {}
        for chunk in sorted(os.listdir(os.path.join(gen, "chunks"))):
            text = open(os.path.join(gen, "chunks", chunk), encoding="utf-8", errors="replace").read()
            text = text.replace('#include "../generated.h"', "void rel_no_entry(CPUState* ctx);", 1)
            chunks[chunk] = split_chunk(FUNC.sub(lambda m: f"rel{number}_{m.group(1)}", text))
            for _, blocks in chunks[chunk]:
                wanted |= entry_targets(blocks)
        for chunk, functions in chunks.items():
            text = "\n".join(slim(head, blocks, wanted) for head, blocks in functions)
            target = os.path.join(out_chunks, f"rel{number}_{chunk}")
            if not os.path.exists(target) or open(target, encoding="utf-8", errors="replace").read() != text:
                with open(target, "w", encoding="utf-8", newline="\n") as f:
                    f.write(text)
        header = open(os.path.join(gen, "generated.h"), encoding="utf-8").read()
        body = re.search(r"static inline DolRecompFunction dolrecomp_find_original\(u32 address\) \{\n(.*?)\n\}\n", header, re.S)
        lookup = FUNC.sub(lambda m: f"rel{number}_{m.group(1)}", body.group(1))
        code = "".join(f"void rel{number}_{a}(CPUState* ctx);\n" for a in sorted(set(FUNC.findall(header))))
        code += f"static DolRecompFunction rel_find_{number}(u32 address) {{\n{lookup}\n}}\n\n"
        h = u32s(b, 0, 22)
        plf = b[h[4]:h[4] + h[5]].split(b"\0")[0].decode("latin-1").replace("\\", "\\\\")
        return code, f'    {{"{name}", "{plf}", 0x{BASE:08X}u, 0x{code_end:08X}u, rel_find_{number}}},\n', end

    with ThreadPoolExecutor(jobs) as pool:
        done = list(pool.map(one, enumerate(sorted(files), 1)))
    with open(os.path.join(out, "rel_table.c"), "w", encoding="utf-8", newline="\n") as f:
        f.write("/* Made by scripts/rel_build.py: every translated module and its lookup. */\n")
        f.write('#include "generated.h"\n#include "rel.h"\n\n' + "".join(d[0] for d in done))
        f.write("const RelModule rel_modules[] = {\n" + "".join(d[1] for d in done) + "};\n")
        f.write("const unsigned rel_module_count = sizeof rel_modules / sizeof *rel_modules;\n")
    print(f"{len(done)} modules translated; the highest ends at {max(d[2] for d in done):08X}")


if __name__ == "__main__":
    main()
