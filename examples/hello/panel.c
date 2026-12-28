/* Adapted from the-cave-dweller/spatialhub-plugins, examples/hello.
   SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
   The host supplies the settings path and draws the controls. */
#define _POSIX_C_SOURCE 200809L
#include <spatialhub/plugin.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
  const ShpPanelHost *host;
  int on;
} Hello;

/* The plugins directory may be missing on first use. Replace only a complete settings file. */
static int save(const char *path, int on) {
  char *tmp = malloc(strlen(path) + sizeof ".XXXXXX");
  if (!tmp) return 0;
  strcpy(tmp, path);
  for (char *p = tmp + 1; *p; ++p) {
    if (*p != '/') continue;
    *p = 0;
    if (mkdir(tmp, 0700) != 0 && errno != EEXIST) {
      free(tmp);
      return 0;
    }
    *p = '/';
  }
  strcat(tmp, ".XXXXXX");
  int fd = mkstemp(tmp), saved = 0;
  if (fd >= 0) {
    const char *line = on ? "on = 1\n" : "on = 0\n";
    ssize_t written = write(fd, line, strlen(line));
    saved = close(fd) == 0 && written == (ssize_t)strlen(line) && rename(tmp, path) == 0;
    if (!saved) unlink(tmp);
  }
  free(tmp);
  return saved;
}
static void *create(const ShpPanelHost *host) {
  if (!host || host->struct_size < sizeof *host || host->abi_version != SHP_ABI_VERSION ||
      !host->config_path || !*host->config_path || !host->tr || !host->add_row) return NULL;
  Hello *h = calloc(1, sizeof *h);
  if (!h) return NULL;
  h->host = host;
  FILE *f = fopen(host->config_path, "r");
  if (f) {
    if (fscanf(f, "on = %d", &h->on) != 1) h->on = 0;
    fclose(f);
  }
  return h;
}
static void destroy(void *self) { free(self); }
static int note(void *self, uint32_t page, char *out, size_t size) {
  (void)page;
  Hello *h = self;
  return snprintf(out, size, "%s", h->host->tr(h->host->context, h->on ? "On" : "Off"));
}
static void row(Hello *h, uint32_t kind, const char *id, const char *label, int value) {
  ShpRow r;
  memset(&r, 0, sizeof r);
  r.struct_size = sizeof r, r.kind = kind, r.id = id, r.label = h->host->tr(h->host->context, label), r.value = value;
  h->host->add_row(h->host->context, &r);
}
static void rows(void *self, uint32_t page) {
  (void)page;
  Hello *h = self;
  row(h, SHP_ROW_SECTION, NULL, "Hello", 0);
  row(h, SHP_ROW_INFO, NULL, "This page comes from a plugin.", 0);
  row(h, SHP_ROW_SWITCH, "on", "On", h->on);
}
static int apply(void *self, uint32_t page, const ShpAction *a) {
  Hello *h = self;
  if (page || !a || a->struct_size < offsetof(ShpAction, sub) || !a->id || strcmp(a->id, "on") != 0) return 0;
  if (!save(h->host->config_path, !h->on)) {
    if (h->host->log) h->host->log(h->host->context, "Could not save the switch setting.");
    return 0;
  }
  h->on = !h->on;
  return 1;
}
static const ShpPage kPages[] = {{.id = "main", .title = "Hello"}};
static const ShpPanelModule kModule = {
    .struct_size = sizeof(ShpPanelModule), .abi_version = SHP_ABI_VERSION, .name = "hello", .version = "1.0.0",
    .page_count = 1, .pages = kPages, .create = create, .destroy = destroy, .note = note, .rows = rows, .apply = apply};
const ShpPanelModule *shp_panel_entry(uint32_t host_abi) { return host_abi == SHP_ABI_VERSION ? &kModule : NULL; }
