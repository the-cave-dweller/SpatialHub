/* (v1.65) DDC/CI with the monitor and EdgeSync: see ddc.h */
#include "ddc.h"

#include "util.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <unistd.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <sys/file.h>
#include <sys/ioctl.h>

namespace fs = std::filesystem;

namespace ddc {
namespace {

const uint16_t kDirDdc = 0x37;    /* the monitor, for DDC/CI */
const uint16_t kDirEdid = 0x50;   /* its EDID */

void dormir(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

std::string hex2(int v) {
  char t[8];
  std::snprintf(t, sizeof t, "0x%02X", v & 0xff);
  return t;
}

/* The PCI address an i2c adapter hangs from («0000:01:00.0») if it is a graphics card (class 0x03), or empty. Going up in
   sysfs, the first parent with `class` is the PCI device: NVIDIA's adapter hangs straight from it, and AMD's and Intel's from their DRM
   connector (cardN-DP-M), which has no `class` either. */
std::string tarjetaDe(const fs::path &sys) {
  std::error_code ec;
  fs::path p = fs::canonical(sys, ec);
  if (ec) return {};
  for (int n = 0; n < 12 && p.has_parent_path() && p != p.root_path(); n++, p = p.parent_path()) {
    std::string clase;
    if (readSmallFile((p / "class").string(), clase))
      return strTrim(clase).rfind("0x03", 0) == 0 ? p.filename().string() : std::string();
  }
  return {};
}

bool leerEdid(int fd, uint8_t *edid) {
  uint8_t cero = 0;
  struct i2c_msg m[2];
  m[0].addr = kDirEdid, m[0].flags = 0, m[0].len = 1, m[0].buf = &cero;
  m[1].addr = kDirEdid, m[1].flags = I2C_M_RD, m[1].len = 128, m[1].buf = edid;
  struct i2c_rdwr_ioctl_data d;
  d.msgs = m, d.nmsgs = 2;
  if (::ioctl(fd, I2C_RDWR, &d) < 0) {
    if (errno != EINVAL && errno != ENOTTY && errno != EOPNOTSUPP) return false;   /* nobody answers on that bus */
    if (::ioctl(fd, I2C_SLAVE, kDirEdid) < 0) return false;
    if (::write(fd, &cero, 1) != 1 || ::read(fd, edid, 128) != 128) return false;
  }
  static const uint8_t kCabecera[8] = {0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00};
  return std::memcmp(edid, kCabecera, 8) == 0;
}

/* the 3D monitor: Samsung's («SAM», 4C 2D) and with G90XF in its name, the same conectorConEdid looks at */
bool esElMonitor3D(const uint8_t *edid) {
  if (edid[8] != 0x4c || edid[9] != 0x2d) return false;
  return std::string((const char *)edid, 128).find("G90XF") != std::string::npos;
}

bool edidDelMonitorEn(const std::string &dev, int *fallo = nullptr) {
  const int fd = ::open(dev.c_str(), O_RDWR | O_CLOEXEC);
  if (fd < 0) {
    if (fallo) *fallo = errno;
    return false;
  }
  uint8_t edid[128] = {0};
  const bool es = leerEdid(fd, edid) && esElMonitor3D(edid);
  ::close(fd);
  return es;
}

}  // namespace

Bus::~Bus() { cerrar(); }

std::string Bus::buscar(std::string *err) {
  if (const char *fijo = entornoOdyssey("ODYSSEYVK_DDC"); fijo && *fijo) return fijo;
  /* last time's, if it is still the monitor's: that way the service does not go through all the buses each time */
  static std::string ultimo;
  if (!ultimo.empty() && edidDelMonitorEn(ultimo)) return ultimo;
  ultimo.clear();
  /* if it is known which card the 3D monitor hangs from, only its buses; if not, those of all the graphics cards */
  const std::string tarjeta = pciDeConector(conectorConEdid("G90XF"));
  std::vector<int> nums;
  std::error_code ec;
  for (const fs::directory_entry &d : fs::directory_iterator("/sys/bus/i2c/devices", ec)) {
    const std::string n = d.path().filename().string();
    if (n.rfind("i2c-", 0) != 0 || n.size() < 5) continue;
    if (!std::all_of(n.begin() + 4, n.end(), [](char c) { return c >= '0' && c <= '9'; })) continue;
    const std::string t = tarjetaDe(d.path());
    if (t.empty() || (!tarjeta.empty() && t != tarjeta)) continue;
    nums.push_back(std::atoi(n.c_str() + 4));
  }
  std::sort(nums.begin(), nums.end());
  bool sinNodo = false, sinPermiso = false;
  for (int n : nums) {
    const std::string dev = "/dev/i2c-" + std::to_string(n);
    int fallo = 0;
    if (edidDelMonitorEn(dev, &fallo)) {
      ultimo = dev;
      return dev;
    }
    if (fallo == ENOENT) sinNodo = true;
    else if (fallo == EACCES || fallo == EPERM) sinPermiso = true;
  }
  if (err) {
    if (nums.empty()) *err = "the graphics card has no i2c buses (is the i2c-dev module missing?)";
    else if (sinNodo) *err = "the /dev/i2c-N are missing: load the i2c-dev module (modprobe i2c-dev, or install again with edgesync on)";
    else if (sinPermiso) *err = "no permission on the graphics card's /dev/i2c-N (OdysseyVK's udev rule gives it)";
    else *err = "no i2c bus of the graphics card answers with the 3D monitor's EDID";
  }
  return {};
}

bool Bus::abrir(const std::string &dev) {
  cerrar();
  porArchivo_ = false;
  fd_ = ::open(dev.c_str(), O_RDWR | O_CLOEXEC);
  if (fd_ < 0) {
    error_ = "could not open " + dev + ": " + std::strerror(errno);
    return false;
  }
  /* the lock between processes that ddcutil uses (and whoever goes through libddcutil, like KDE's brightness): two DDC
     conversations at once on the same bus step on each other. If somebody holds it for more than 3 s it goes on without it: the
     readings carry a checksum and are retried */
  for (int i = 0; i < 30; i++) {
    if (::flock(fd_, LOCK_EX | LOCK_NB) == 0 || errno != EWOULDBLOCK) break;
    dormir(100);
  }
  return true;
}

void Bus::cerrar() {
  if (fd_ >= 0) {
    ::close(fd_);   /* releases the lock too */
    fd_ = -1;
  }
}

bool Bus::mandar(const uint8_t *datos, size_t n) {
  if (!porArchivo_) {
    struct i2c_msg m;
    m.addr = kDirDdc, m.flags = 0, m.len = (uint16_t)n, m.buf = const_cast<uint8_t *>(datos);
    struct i2c_rdwr_ioctl_data d;
    d.msgs = &m, d.nmsgs = 1;
    if (::ioctl(fd_, I2C_RDWR, &d) >= 0) return true;
    if (errno != EINVAL && errno != ENOTTY && errno != EOPNOTSUPP) {
      error_ = std::string("i2c write: ") + std::strerror(errno);
      return false;
    }
    porArchivo_ = true;
  }
  if (::ioctl(fd_, I2C_SLAVE, kDirDdc) < 0) {
    error_ = std::string("I2C_SLAVE: ") + std::strerror(errno);
    return false;
  }
  if (::write(fd_, datos, n) != (ssize_t)n) {
    error_ = std::string("i2c write: ") + std::strerror(errno);
    return false;
  }
  return true;
}

bool Bus::recibir(uint8_t *datos, size_t n) {
  if (!porArchivo_) {
    struct i2c_msg m;
    m.addr = kDirDdc, m.flags = I2C_M_RD, m.len = (uint16_t)n, m.buf = datos;
    struct i2c_rdwr_ioctl_data d;
    d.msgs = &m, d.nmsgs = 1;
    if (::ioctl(fd_, I2C_RDWR, &d) >= 0) return true;
    error_ = std::string("i2c read: ") + std::strerror(errno);
    return false;
  }
  if (::ioctl(fd_, I2C_SLAVE, kDirDdc) < 0 || ::read(fd_, datos, n) != (ssize_t)n) {
    error_ = std::string("i2c read: ") + std::strerror(errno);
    return false;
  }
  return true;
}

/* «Get VCP Feature»: 51 82 01 code sum; 40 ms later the monitor has the 11-byte answer:
   6E 88 02 result code type maxH maxL valH valL sum. The sums are the XOR of everything, starting with the address (6E when sending, 50
   when receiving). An empty message (6E 80) is «not yet»: it is retried. */
bool Bus::leer(uint8_t codigo, Valor &v) {
  if (fd_ < 0) {
    error_ = "the bus is not open";
    return false;
  }
  for (int intento = 0; intento < 4; intento++) {
    if (intento) dormir(60 * intento);
    uint8_t p[5] = {0x51, 0x82, 0x01, codigo, 0};
    p[4] = (uint8_t)(0x6e ^ p[0] ^ p[1] ^ p[2] ^ p[3]);
    if (!mandar(p, sizeof p)) continue;
    dormir(50);
    uint8_t r[11] = {0};
    if (!recibir(r, sizeof r)) continue;
    if ((r[1] & 0x7f) == 0) {
      error_ = "the monitor answered with an empty message to code " + hex2(codigo);
      continue;
    }
    uint8_t suma = 0x50;
    for (int i = 0; i < 10; i++) suma ^= r[i];
    if (r[1] != 0x88 || r[2] != 0x02 || r[4] != codigo || suma != r[10]) {
      error_ = "odd DDC answer to code " + hex2(codigo);
      continue;
    }
    if (r[3] != 0) {
      error_ = "the monitor does not take code " + hex2(codigo);
      return false;
    }
    v.maximo = (r[6] << 8) | r[7];
    v.actual = (r[8] << 8) | r[9];
    return true;
  }
  return false;
}

/* «Set VCP Feature»: 51 84 03 code valH valL sum, and 50 ms for the monitor to take it */
bool Bus::escribir(uint8_t codigo, uint16_t valor) {
  if (fd_ < 0) {
    error_ = "the bus is not open";
    return false;
  }
  uint8_t p[7] = {0x51, 0x84, 0x03, codigo, (uint8_t)(valor >> 8), (uint8_t)(valor & 0xff), 0};
  p[6] = (uint8_t)(0x6e ^ p[0] ^ p[1] ^ p[2] ^ p[3] ^ p[4] ^ p[5]);
  for (int intento = 0; intento < 3; intento++) {
    if (intento) dormir(60);
    if (!mandar(p, sizeof p)) continue;
    dormir(50);
    return true;
  }
  return false;
}

namespace luces {
namespace {

const uint8_t kModo = 0xEB, kLuz = 0xF8, kEfecto = 0xF9, kColor = 0xFA;
const int kHabilitado = 0xA1;   /* Samsung Display Manager's «Enable» */
const int kNoAplica = 0xFD;
const int kEfectoFijo = 3;      /* the only effect with which the monitor lets the sync in */

bool abrirBus(Bus &b, const std::string &dev, std::string &cual, std::string *err) {
  std::string e;
  cual = dev.empty() ? Bus::buscar(&e) : dev;
  if (cual.empty()) {
    if (err) *err = e;
    return false;
  }
  if (!b.abrir(cual)) {
    if (err) *err = b.ultimoError();
    return false;
  }
  return true;
}

bool leerByte(Bus &b, uint8_t codigo, int &v) {
  Valor x;
  if (!b.leer(codigo, x)) return false;
  v = x.actual & 0xff;
  return true;
}

/* It writes and waits for the monitor to show it when read again; if not, it sends it again (four times at most). MEASURED: with the Enable
   just set, and between the effect and the sync, the monitor needs a moment, and an order that arrives too early is lost without an
   error. */
bool poner(Bus &b, uint8_t codigo, int valor, const std::function<bool(int)> &vale, std::string *hecho) {
  for (int intento = 0; intento < 4; intento++) {
    if (!b.escribir(codigo, (uint16_t)valor)) continue;
    if (hecho) *hecho += (hecho->empty() ? "" : " ") + hex2(codigo) + "<-" + hex2(valor);
    for (int k = 0; k < 4; k++) {
      dormir(k == 0 ? 50 : 150);
      int v = -1;
      if (leerByte(b, codigo, v) && vale(v)) return true;
    }
  }
  return false;
}

bool habilitar(Bus &b, std::string *hecho) {
  int modo = -1;
  if (leerByte(b, kModo, modo) && modo == kHabilitado) return true;
  return poner(b, kModo, kHabilitado, [](int v) { return v == kHabilitado; }, hecho);
}

/* how the lights were before turning the sync on, to give them back when turning it off */
bool leerAntes(bool &luz, int &efecto) {
  std::string t;
  if (!readSmallFile(rutaEstadoOdyssey("luces"), t)) return false;
  int l = -1, e = -1;
  if (std::sscanf(t.c_str(), "luz = %d efecto = %d", &l, &e) != 2) return false;
  luz = l != 0;
  efecto = (e >= 0 && e <= 5) ? e : -1;
  return true;
}

void apuntarAntes(bool luz, int efecto) {
  const std::string ruta = rutaEstadoOdyssey("luces");
  std::error_code ec;
  fs::create_directories(fs::path(ruta).parent_path(), ec);
  if (FILE *f = std::fopen(ruta.c_str(), "we")) {
    std::fprintf(f, "luz = %d\nefecto = %d\n", luz ? 1 : 0, efecto);
    std::fclose(f);
  }
}

void llenar(Bus &b, const std::string &cual, Estado &e) {
  e = Estado();
  e.bus = cual;
  int v = -1;
  if (leerByte(b, kLuz, v)) e.crudo = v, e.luz = (v & 1) != 0, e.sincronia = (v & 2) != 0;
  if (leerByte(b, kModo, v)) e.modo = v, e.habilitado = v == kHabilitado;
  if (leerByte(b, kEfecto, v) && v != kNoAplica) e.efecto = v;
  if (leerByte(b, kColor, v) && v != kNoAplica) e.color = v;
}

}  // namespace

bool leerEstado(Estado &e, std::string *err, const std::string &dev) {
  Bus b;
  std::string cual;
  if (!abrirBus(b, dev, cual, err)) return false;
  llenar(b, cual, e);
  if (e.crudo < 0) {
    if (err) *err = "the monitor does not answer over DDC/CI on " + cual + ": " + b.ultimoError();
    return false;
  }
  return true;
}

bool edgeSync(bool encender, Estado *queda, std::string *err, std::string *hecho, const std::string &dev) {
  Bus b;
  std::string cual;
  if (!abrirBus(b, dev, cual, err)) return false;
  int luz = -1;
  if (!leerByte(b, kLuz, luz)) {
    if (err) *err = "the monitor does not answer over DDC/CI on " + cual + ": " + b.ultimoError();
    return false;
  }
  const bool puesta = (luz & 2) != 0;
  bool ok = true;
  if (encender != puesta) {
    if (!habilitar(b, hecho)) {
      if (err) *err = "the monitor did not take the lights' Enable (0xEB = 0xA1)";
      return false;
    }
    if (encender) {
      const bool luzAntes = (luz & 1) != 0;
      /* with the light off the effect is not read (0xFD) nor can it be changed: the light first */
      if (!luzAntes) ok = poner(b, kLuz, 1, [](int v) { return (v & 1) != 0; }, hecho);
      int efecto = -1;
      if (ok && (!leerByte(b, kEfecto, efecto) || efecto > 5)) efecto = -1;
      if (ok) apuntarAntes(luzAntes, efecto);
      if (ok && efecto != kEfectoFijo) ok = poner(b, kEfecto, kEfectoFijo, [](int v) { return v == kEfectoFijo; }, hecho);
      ok = ok && poner(b, kLuz, 3, [](int v) { return (v & 2) != 0; }, hecho);
      if (!ok && err) *err = "the monitor did not let the lights' sync be turned on";
    } else {
      bool luzAntes = true;
      int efectoAntes = -1;
      const bool apuntado = leerAntes(luzAntes, efectoAntes);
      ok = poner(b, kLuz, 1, [](int v) { return (v & 3) == 1; }, hecho);
      if (ok && efectoAntes >= 0 && efectoAntes != kEfectoFijo)
        ok = poner(b, kEfecto, efectoAntes, [efectoAntes](int v) { return v == efectoAntes; }, hecho);
      if (ok && !luzAntes) ok = poner(b, kLuz, 0, [](int v) { return (v & 1) == 0; }, hecho);
      if (ok && apuntado) ::unlink(rutaEstadoOdyssey("luces").c_str());
      if (!ok && err) *err = "the monitor did not let the lights' sync be turned off";
    }
  }
  if (queda) llenar(b, cual, *queda);
  return ok;
}

}  // namespace luces
}  // namespace ddc
