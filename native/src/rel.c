/* Keeps track of which of the game's RSO modules is in memory, so calls into it reach its translation. See rel.h.
   The header's layout is the SDK's RSO format, as documented publicly (for example wiibrew.org, "RSO"). */
#include <string.h>
#include "rel.h"

extern FILE* report;
u8* plain_memory(u32 addr, u32 size);
u64 load_be(const u8* p, u32 size);
void host_stop(const char* reason);

static const RelModule* linked;
static u32 links, unlinks;

static u32 rd32(u32 a) {
    u8* p = plain_memory(a & 0x3FFFFFFFu, 4);
    return p ? (u32)load_be(p, 4) : 0;
}

RelFunction rel_find(u32 pc) {
    if (linked && pc >= linked->base && pc < linked->end) return linked->find(pc);
    return NULL;
}

void rel_linking(CPUState* ctx) {
    u32 x = ctx->gpr[3], name_at = x + rd32(x + 0x10), size = rd32(x + 0x14);
    char name[160] = "";
    const u8* p = size && size < sizeof name ? plain_memory(name_at & 0x3FFFFFFFu, size) : NULL;
    if (p) memcpy(name, p, size);
    const RelModule* m = NULL;
    for (unsigned i = 0; i < rel_module_count; i++)
        if (!strcmp(rel_modules[i].plf, name)) m = &rel_modules[i];
    fprintf(report, "Module: %s at %08X (bss %08X, %u bytes)%s\n", m ? m->name : name, x, ctx->gpr[4], rd32(x + 0x1C),
            m ? "" : ": no translation");
    if (!m || m->base != x) {
        if (m) fprintf(report, "Module: %s was translated for %08X\n", m->name, m->base);
        host_stop("a game module with no translation");
        return;
    }
    linked = m;
    links++;
}

void rel_unlinking(CPUState* ctx) {
    (void)ctx;
    if (linked) fprintf(report, "Module: %s is done\n", linked->name);
    linked = NULL;
    unlinks++;
}

/* A chunk was entered at an instruction that isn't one of its entries (scripts/rel_build.py keeps only the real
   targets): nothing should do that, so say where instead of going round for ever. */
void rel_no_entry(CPUState* ctx) {
    fprintf(report, "No entry at %08X in %s (lr %08X)\n", ctx->pc, linked ? linked->name : "no module", ctx->lr);
    host_stop("jumped into the middle of a module's code");
}

void rel_write_report(FILE* out) {
    fprintf(out, "modules: %u linked, %u done; linked now: %s\n", links, unlinks, linked ? linked->name : "none");
}
