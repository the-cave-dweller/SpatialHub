/* sdbus.h — (v1.95) the user's bus library, wherever it comes from: systemd's, elogind's (the same headers) or basu, which is it on its own, for the
   systems without systemd (service.h) */
#pragma once

#ifdef HAVE_SDBUS
#ifdef HAVE_BASU
#include <basu/sd-bus.h>
#else
#include <systemd/sd-bus.h>
#endif
#endif
