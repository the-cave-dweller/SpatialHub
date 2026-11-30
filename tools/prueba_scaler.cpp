/* tools/prueba_scaler.cpp — (v1.16, from Noa3's PR #2) what Scaler::set3d takes for good or for a failure depending on
   SG_IO's answer, without a monitor: the ioctl is replaced by a fake one and the "device" is /dev/null.
     c++ -std=c++17 -Isrc tools/prueba_scaler.cpp src/linux/scaler.cpp -Wl,--wrap=ioctl -o prueba-scaler && ./prueba-scaler
   A failure of the monitor (status), the adapter (host) or the driver must come out as a failure; the bytes it did not
   take (resid) are noted but do not make it fail (see scaler.cpp). */
#include "scaler.h"

#include <scsi/sg.h>

#include <cstdarg>
#include <cstdio>

static int scsi, host, driver, resid, llamadas;
extern "C" int __wrap_ioctl(int, unsigned long cmd, ...) {
  if (cmd != SG_IO) return -1;
  ++llamadas;
  va_list args;
  va_start(args, cmd);
  auto *h = va_arg(args, sg_io_hdr_t *);
  va_end(args);
  h->status = (unsigned char)scsi;
  h->host_status = (unsigned short)host;
  h->driver_status = (unsigned short)driver;
  h->resid = resid;
  return 0;
}

int main() {
  Scaler scaler;
  if (!scaler.open("/dev/null")) return 1;
  struct Caso { int scsi, host, driver, resid; bool bien; } casos[] = {
      {0, 0, 0, 0, true},     /* all good */
      {2, 0, 0, 0, false},    /* CHECK CONDITION from the monitor */
      {0, 3, 0, 0, false},    /* the adapter (e.g. a timeout) */
      {0, 0, 4, 0, false},    /* the driver */
      {0, 0, 0, 512, true},   /* took nothing: noted, not a failure (until measured on the monitor) */
      {0, 0, 0, 1, true},     /* one byte short: same */
  };
  int fallos = 0;
  for (const Caso &c : casos) {
    scsi = c.scsi, host = c.host, driver = c.driver, resid = c.resid;
    int vistoScsi = -1, vistoHost = -1;
    const bool r = scaler.set3d(true, &vistoScsi, &vistoHost);
    const bool ok = r == c.bien && vistoScsi == c.scsi && vistoHost == c.host && scaler.ultimoResid() == c.resid;
    std::printf("%s status=%d host=%d driver=%d resid=%d -> %s%s%s\n", ok ? "bien " : "MAL  ", c.scsi, c.host, c.driver,
                c.resid, r ? "aceptado" : "fallo", r ? "" : ": ", r ? "" : scaler.lastError().c_str());
    fallos += ok ? 0 : 1;
  }
  std::printf("%d llamadas a SG_IO, %d fallos de la prueba\n", llamadas, fallos);
  return fallos ? 1 : 0;
}
