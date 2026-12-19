/* Game modules: Go Vacation keeps nearly all of its game code in RSO modules (the town, the menus, each minigame),
   packed in files/BIN000.DAT. The game unpacks one at a time to the bottom of the free memory after main.dol's own,
   which is the same address every time, links it there with the SDK's own linker, runs it and throws it away. So
   each module was translated ahead of time for that one address (scripts/rel_build.py), the game's linker works as
   it is, and the runtime only has to know which module is in. */
#ifndef REL_H
#define REL_H
#include <stdio.h>
#include "cpu/cpu.h"

#define REL_SPACE_BASE 0x80000000u
#define REL_SPACE_END 0x81800000u
#define HOST_MEM1_SIZE (0x82000000u - 0x80000000u)

typedef void (*RelFunction)(CPUState* ctx);

typedef struct {
    const char* name;  /* its name in BIN000.DAT */
    const char* plf;   /* the linker's name for it, in its header: how the runtime knows it */
    u32 base, end;     /* where it goes, and the end of its code */
    RelFunction (*find)(u32 address);
} RelModule;

extern const RelModule rel_modules[]; /* rel_table.c, made by scripts/rel_build.py */
extern const unsigned rel_module_count;

/* The translated code at pc in the module that is linked now, or NULL. */
RelFunction rel_find(u32 pc);
/* The game is about to link (RSOLinkList) or has finished with (RSOUnLinkList) the module at r3. */
void rel_linking(CPUState* ctx);
void rel_unlinking(CPUState* ctx);
void rel_write_report(FILE* out);

#endif
