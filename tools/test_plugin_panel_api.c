/* Minimal local panel host for the packaged Hello example. */
#include <assert.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <spatialhub/plugin.h>

struct state { int rows, value, logs; };
static const char *translate(void *ctx, const char *message) {
  assert(ctx && message);
  return message;
}
static void log_error(void *ctx, const char *message) {
  assert(ctx && message && *message);
  ((struct state *)ctx)->logs++;
}
static void add(void *ctx, const ShpRow *row) {
  struct state *s = ctx;
  assert(row->struct_size == sizeof *row && row->label && *row->label);
  s->rows++;
  if (row->kind == SHP_ROW_SWITCH) {
    assert(!strcmp(row->id, "on"));
    s->value = row->value;
  }
}
int main(int argc, char **argv) {
  assert(argc == 4);
  void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!lib) { fputs(dlerror(), stderr); return 1; }
  ShpPanelEntry entry = (ShpPanelEntry)dlsym(lib, SHP_PANEL_ENTRY_SYMBOL);
  assert(entry && !entry(0) && !entry(2));
  const ShpPanelModule *p = entry(SHP_ABI_VERSION);
  assert(p && p->struct_size == sizeof *p && p->abi_version == 1 && !strcmp(p->version, "1.0.0"));
  assert(!strcmp(p->name, "hello") && p->page_count == 1 && p->pages);
  struct state state = {.value = -1};
  ShpPanelHost host = {.struct_size=sizeof host, .abi_version=SHP_ABI_VERSION, .context=&state,
    .log=log_error, .tr=translate, .add_row=add, .config_path=argv[2]};
  void *instance = p->create(&host);
  assert(instance);
  p->rows(instance, 0);
  assert(state.rows == 3 && !state.value);
  ShpAction action = {.struct_size=sizeof action, .id="bad"};
  assert(!p->apply(instance, 0, &action));
  action.id="on";
  assert(p->apply(instance, 0, &action));
  p->destroy(instance);
  instance = p->create(&host);
  assert(instance);
  p->rows(instance, 0);
  assert(state.rows == 6 && state.value == 1);
  assert(p->apply(instance, 0, &action));
  p->destroy(instance);
  host.config_path=argv[3];
  instance = p->create(&host);
  assert(instance && !p->apply(instance, 0, &action));
  p->rows(instance, 0);
  assert(!state.value && state.logs == 1);
  p->destroy(instance);
  dlclose(lib);
  puts("PASS ABI check, panel rows, switch persistence after reload and failed save");
}
