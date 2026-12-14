/* plataforma.h — (v1.18) what is asked of the operating system, behind an interface.
   Rodolfo: «ve la viabilidad de portar a windows», «Sí, prepáralo». It is the first step: that the common code stops
   calling the system on its own. Here go the loose primitives (processes, addresses, the executable itself); the big
   pieces already had their interface in src/ (wm.h, capture.h, overlay.h, atajos.h, notify.h, bandeja.h, mpris.h, camera.h,
   lens.h, scaler.h, ircam.h) and their Linux implementation is in src/linux. This one's: src/linux/plataforma.cpp and, for
   what is POSIX and also serves macOS (lanzarSuelto), src/posix/plataforma.cpp.
   What still calls the system from the common code is listed in docs/PORT-WINDOWS.md (and macOS's, in docs/PORT-MAC.md):
   it will be moved through here. */
#pragma once

#include <string>
#include <vector>

namespace plat {

/* the path of the running executable (empty if unknown) */
std::string rutaEjecutable();

/* Launches a program that lives on its own: it is not our child (no need to reap it), it outlives whoever launched it and
   inherits neither input nor output. `argv[0]` is looked up in PATH. Returns whether the intermediary could be launched
   (not whether the program exists) */
bool lanzarSuelto(const std::vector<std::string> &argv);

/* Opens an address (or a file) with whatever the user has set: the browser, the file manager */
bool abrirDireccion(const std::string &url);

/* That process is still alive and its name starts with `prefijo` (empty: any name) */
bool procesoVivo(long pid, const std::string &prefijo = std::string());
#ifdef _WIN32
/* (Windows) a library by its file name (UTF-8), looked up beside the program, then where Windows looks
   (LoadLibraryExW with LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS); null if it is not there.
   Linux's callers keep their dlopen; docs/PORT-WINDOWS.md «Plugin ABI on Windows» */
void *loadModule(const std::string &file);
/* one of its functions by name, or null */
void *moduleSymbol(void *module, const char *name);
/* lets it go */
bool freeModule(void *module);
/* (Windows, M8) the first process of this session whose executable is called `exeName` (case does not matter: «steam.exe»), or 0.
   Linux walks /proc at the caller */
long findProcess(const std::string &exeName);
/* (Windows, M8) a flag other processes of the session can see by its name while one holds it (a named event in Local\):
   `holdFlag` raises it (null if it could not), `releaseFlag` lets it go, `flagHeld` asks whether anyone holds it */
void *holdFlag(const std::string &name);
void releaseFlag(void *flag);
bool flagHeld(const std::string &name);
/* (Windows, M8) what a signal does between processes on Linux: `listenSignal` makes the named event this process waits on
   (Local\<name>, auto-reset), `sendSignal` raises another process's (false if nobody listens), `waitSignal` waits for one of
   `events` up to `ms` milliseconds and returns its index, or -1 */
void *listenSignal(const std::string &name);
bool sendSignal(const std::string &name);
int waitSignal(void *const *events, int count, int ms);
/* (Windows, M8) a program without a console (the panel) started from the desktop has nowhere to print: its output and errors go to
   the end of `file` then; with a console or a pipe (a terminal, CTest), they stay where they are */
void logWhenDetached(const std::string &file);
/* (Windows, M8) the text (UTF-8) to Windows' clipboard; false when it could not be opened */
bool copyToClipboard(const std::string &text);
/* (Windows) the folders the common code finds through the XDG variables and HOME, set when they are not: XDG_CONFIG_HOME
   %APPDATA% (the settings in %APPDATA%\spatialhub, as config_dir.h names them), XDG_STATE_HOME and XDG_DATA_HOME
   %LOCALAPPDATA%\spatialhub (the state in its odysseyvk folder, as on Linux), HOME %USERPROFILE%. Called first by each
   program, before any path is asked for; what it sets is inherited by what they start */
void prepareEnvironment();
#endif

}  // namespace plat
