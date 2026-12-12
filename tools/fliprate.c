/* fliprate.c — (3.2.34) how many times a second each monitor really changes picture: the page flips of every CRTC of a
   graphics card, read from its DRM device without being its master. Nothing is changed and no window is opened, so it can run
   next to a game.

     cc -O2 tools/fliprate.c -o fliprate $(pkg-config --cflags --libs libdrm)
     fliprate /dev/dri/cardN SECONDS [--dump]

   It polls each plane's framebuffer some thousands of times a second and counts the changes. --dump also prints every change
   («F PLANE SECONDS»), to see how the flips of two monitors fall against each other.

   WHAT IT WAS MADE FOR. 12 Dec 2026, the first day both of Rodolfo's monitors hung from the RTX 5080 (the Odyssey at 164.98
   Hz and the CRT at 75 Hz): the viewer said it presented 45 frames a second and waited up to 60 ms to present, and its card
   time per frame was seven times what the same session cost on the RTX 4090 that morning, with the neural network costing
   about the same on both (8.0 and 9.4 ms). This said where the frames went: the Odyssey changed picture 31.6 times a second
   and the CRT 35.9, the two rates moving together second by second (correlation 0.80), and the Odyssey's intervals were sums
   of the CRT's refresh and its own. The limit was in the page flips, not in the viewer's drawing. */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

static double now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec / 1e9;
}

int main(int argc, char **argv) {
  if (argc < 3) {
    fprintf(stderr, "usage: fliprate /dev/dri/cardN SECONDS [--dump]\n");
    return 2;
  }
  const int dump = argc > 3 && !strcmp(argv[3], "--dump");
  const int fd = open(argv[1], O_RDWR | O_CLOEXEC);
  if (fd < 0) {
    perror(argv[1]);
    return 1;
  }
  drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1);
  drmModePlaneRes *pr = drmModeGetPlaneResources(fd);
  if (!pr) {
    perror("drmModeGetPlaneResources");
    return 1;
  }
  enum { MAXP = 64 };
  uint32_t last[MAXP] = {0}, crtc[MAXP] = {0};
  long flips[MAXP] = {0}, polls = 0;
  double gap[MAXP] = {0}, at[MAXP] = {0};
  const int n = pr->count_planes < MAXP ? (int)pr->count_planes : MAXP;
  const double secs = atof(argv[2]), t0 = now();
  while (now() - t0 < secs) {
    for (int i = 0; i < n; i++) {
      drmModePlane *p = drmModeGetPlane(fd, pr->planes[i]);
      if (!p) continue;
      const double t = now();
      if (p->fb_id && p->fb_id != last[i]) {
        if (last[i]) {
          flips[i]++;
          if (at[i] > 0 && t - at[i] > gap[i]) gap[i] = t - at[i];
          if (dump) printf("F %u %.6f\n", pr->planes[i], t - t0);
        }
        last[i] = p->fb_id, at[i] = t;
      }
      if (p->crtc_id) crtc[i] = p->crtc_id;
      drmModeFreePlane(p);
    }
    polls++;
    usleep(150);
  }
  const double dt = now() - t0;
  printf("%s: %ld polls a second\n", argv[1], (long)(polls / dt));
  for (int i = 0; i < n; i++) {
    if (!crtc[i] && !flips[i]) continue;
    int w = 0, h = 0;
    double hz = 0.0;
    drmModeCrtc *cr = crtc[i] ? drmModeGetCrtc(fd, crtc[i]) : NULL;
    if (cr) {
      w = cr->mode.hdisplay, h = cr->mode.vdisplay;
      if (cr->mode.vtotal && cr->mode.htotal) hz = cr->mode.clock * 1000.0 / ((double)cr->mode.vtotal * cr->mode.htotal);
      drmModeFreeCrtc(cr);
    }
    printf("plane %u on crtc %u (%dx%d @ %.2f Hz): %.1f changes of picture a second, longest gap %.1f ms\n", pr->planes[i], crtc[i], w, h, hz,
           flips[i] / dt, gap[i] * 1000.0);
  }
  drmModeFreePlaneResources(pr);
  close(fd);
  return 0;
}
