//
// Created by cpasjuste on 17/01/2020.
//

#include <stdio.h>
#include <kos/dbgio.h>
#include "ds/include/console.h"
#include "ds/include/SDL/SDL_console.h"
#include "ds/include/fs.h"

// dummy console for guard_irq_handler in src/ds/src/irq/exceptions.c
static char consoleLines[16][16];
static ConsoleInformation dummyConsole = {
        .ConsoleLines = (char **) consoleLines
};

int ds_printf(const char *fmt, ...) {
    char buff[512];
    va_list args;
    int i;

    va_start(args, fmt);
    i = vsnprintf(buff, sizeof(buff), fmt, args);
    va_end(args);

    printf("%s", buff);

    return i;
}

void dbgio_set_dev_fb() {
    dbgio_dev_select("fb");
}

ConsoleInformation *GetConsole() {
    return &dummyConsole;
}

int CallCmdFile(const char *fn, int argc, char *argv[]) {
    return CMD_ERROR;
}

void LockVideo() {}

void UnlockVideo() {}

void ShutdownVideoThread() {}

void *IMG_Load(const char *file) {
    return NULL;
}

void SDL_FreeSurface(SDL_Surface *surface) {}

// ds settings are not used by retrodream, isoldr (naomi mie pad) handles NULL
void *GetSettings() {
    return NULL;
}

Cmd_t *AddCmd(const char *cmd, const char *helpmsg, CmdHandler *handler) {
    return NULL;
}

void RemoveCmd(Cmd_t *cmd) {}

Cmd_t *GetCmdByName(const char *name) {
    return NULL;
}

// called by isoldr (isoldr_exec) before running the loader (quick == true)
void ShutdownDS(bool quick) {
#ifdef DS_PROF
    profiler_stop();
	profiler_clean_up();
#endif
    //dbglog(DBG_INFO, "Shutting down DreamShell Core...\n");

    //char fn[MAX_FN_LEN];
    //snprintf(fn, MAX_FN_LEN, "%s/lua/shutdown.lua", getenv("PATH"));
    //LuaDo(LUA_DO_FILE, fn, GetLuaState());

    //ShutdownCmd();
    ShutdownVideoThread();
    //ShutdownApps();
    //ShutdownConsole();
    //ShutdownModules();
    //ShutdownEvents();
    //ShutdownLua();
    //ShutdownNet();

    //expt_shutdown();
    // unmount sd/ide fat partitions and shutdown sd/g1-ata devices
    ShutdownFS();
}

// retrodream doesn't load ds modules (klf) at runtime: modules are embedded,
// so we don't need to export ds/kos symbols (empty, null terminated, tables)
export_sym_t ds_symtab[] = {{NULL, 0}};
export_sym_t gcc_symtab[] = {{NULL, 0}};

#ifdef __EMBEDDED_MODULE_DEBUG__
export_sym_t ds_isofs_symtab[] = {{NULL, 0}};
export_sym_t ds_isoldr_symtab[] = {{NULL, 0}};
export_sym_t ds_bflash_symtab[] = {{NULL, 0}};
#endif