/* An offline test adapter. Replace the in-memory model with the compositor's
   own event and request APIs. Do not substitute a different capture target. */
#include <spatialhub/desktop.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <unistd.h>

typedef struct {
    int events;
    ShdWindow window;
} Session;

static void *open_session(const char *desktop, const char *directory, const char *config) {
    (void)directory;
    (void)config;
    if (strcmp(desktop, "sample-test")) return NULL;
    Session *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->events = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (s->events < 0) { free(s); return NULL; }
    s->window = (ShdWindow){.struct_size = sizeof(ShdWindow), .id = "test-1",
        .app_id = "sample", .title = "Example", .states = SHD_ACTIVE | SHD_FULLSCREEN | SHD_MOVABLE,
        .width = 1920, .height = 1080, .window_type = -1};
    return s;
}
static void end_session(void *p) { close(((Session *)p)->events); free(p); }
static int descriptor(void *p) { return ((Session *)p)->events; }
static int dispatch(void *p) {
    eventfd_t updates;
    return eventfd_read(descriptor(p), &updates) == 0 ? 1 : 0;
}
static uint32_t capabilities(void *p) {
    (void)p;
    return SHD_WINDOWS | SHD_OUTPUTS | SHD_STACK | SHD_SET_STATE | SHD_PLACE | SHD_MOVE_OUTPUT | SHD_SHOW_DESKTOP;
}
static int snapshot(void *p, const ShdSnapshot *sink) {
    if (!sink || sink->struct_size < sizeof(*sink)) return 0;
    ShdOutput a = {sizeof(a), "LEFT", 0, 0, 1920, 1080, 3840, 2160, 60000};
    ShdOutput b = {sizeof(b), "RIGHT", 1920, 0, 1920, 1080, 1920, 1080, 120000};
    return sink->output(sink->context, &a) && sink->output(sink->context, &b) &&
           sink->window(sink->context, &((Session *)p)->window);
}
static int request(void *p, const ShdRequest *r) {
    ShdWindow *w = &((Session *)p)->window;
    if (!r || r->struct_size < sizeof(*r)) return 0;
    if (r->operation == SHD_SHOW_DESKTOP) w->states |= SHD_MINIMIZED;
    else if (!r->id || strcmp(r->id, w->id)) return 0;
    else if (r->operation == SHD_SET_STATE)
        w->states = r->enabled ? w->states | r->states : w->states & ~r->states;
    else if (r->operation == SHD_PLACE && (w->states & SHD_ACTIVE) && !(w->states & SHD_FULLSCREEN)) {
        w->x = r->x; w->y = r->y; w->width = r->width; w->height = r->height;
    } else if (r->operation == SHD_MOVE_OUTPUT && r->output) {
        if (strcmp(r->output, "RIGHT") == 0) w->x = 1920;
        else if (strcmp(r->output, "LEFT") == 0) w->x = 0;
        else return 0;
    } else return 0;
    return eventfd_write(descriptor(p), 1) == 0;
}
const ShdDesktop *shd_desktop_entry(uint32_t abi) {
    static const ShdDesktop module = {sizeof(ShdDesktop), SHD_ABI_VERSION,
        open_session, end_session, capabilities, descriptor, dispatch, snapshot, request, NULL};
    return abi == SHD_ABI_VERSION ? &module : NULL;
}
