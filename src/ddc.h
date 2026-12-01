/* ddc.h — (v1.65) DDC/CI with the monitor over i2c-dev, and EdgeSync: the lights under the screen (Edge Lighting) following the
   colours of the picture. The monitor's firmware does it; the PC only turns it on and off.

   Where it comes from (Samsung Display Manager on Windows, `DisplayToolkit.dll`, and MEASURED on Rodolfo's G90XF on 28 Nov):
     - everything goes over ordinary DDC/CI (on Windows, dxva2's `SetVCPFeature`), with the maker's VCP codes;
     - 0xEB is the mode register and has to be put at 0xA1 («Enable») before anything: without it the monitor answers the
       readings of 0xF8..0xFA but ignores the writes. With the Enable the capabilities string gains
       `E2 E3 E4 EB ED EE EF F3 F8 F9 FA FC` and the maximums become real (F8 7, F9 5, FA 0x2F);
     - 0xF8 is a bit field, when reading and when writing: bit0 the light, bit1 the sync with the picture, bit2 (only when reading)
       «this monitor syncs by the edge». 0 = off, 1 = light with its effect, 3 = light + EdgeSync. The 0x10/0x11 that SDM's
       `SetSync` sends are over the maximum and do nothing here;
     - 0xF9 is the effect (0..5; 0xFD = does not apply) and the sync only takes with 3 (the static one): with another, bit1 does not
       stay. SDM does the same when it applies a profile with sync: effect 3, wait, sync;
     - 0xFA is the effect's colour (0..0x2F; 0xFD = does not apply). It is not touched: the monitor remembers it by itself.
   The bus is not fixed by number (it changes between boots): the /dev/i2c-N of a graphics card whose EDID is the 3D monitor's is
   looked for. */
#ifndef ODYSSEY_DDC_H
#define ODYSSEY_DDC_H

#include <cstddef>
#include <cstdint>
#include <string>

namespace ddc {

/* what the monitor answers to a VCP reading: the two bytes of the value and the two of the maximum */
struct Valor {
  int actual = -1;
  int maximo = -1;
};

class Bus {
public:
  Bus() = default;
  Bus(const Bus &) = delete;
  Bus &operator=(const Bus &) = delete;
  ~Bus();
  /* The 3D monitor's /dev/i2c-N, or empty (and why in `err`). Only the buses that hang from a graphics card (PCI class 0x03)
     are looked at: the others belong to the computer (the memory, the sensors) and nothing is written to them.
     `ODYSSEYVK_DDC=/dev/i2c-N` fixes it by hand. */
  static std::string buscar(std::string *err = nullptr);
  bool abrir(const std::string &dev);
  void cerrar();
  bool abierto() const { return fd_ >= 0; }
  bool leer(uint8_t codigo, Valor &v);
  bool escribir(uint8_t codigo, uint16_t valor);
  const std::string &ultimoError() const { return error_; }

private:
  bool mandar(const uint8_t *datos, size_t n);
  bool recibir(uint8_t *datos, size_t n);
  int fd_ = -1;
  bool porArchivo_ = false;   /* this adapter has no I2C_RDWR: I2C_SLAVE + read/write */
  std::string error_;
};

namespace luces {

struct Estado {
  std::string bus;           /* /dev/i2c-N */
  bool habilitado = false;   /* 0xEB == 0xA1: the monitor heeds the lights' orders */
  bool luz = false;          /* bit0 of 0xF8 */
  bool sincronia = false;    /* bit1 of 0xF8: EdgeSync */
  int crudo = -1;            /* 0xF8 as it is */
  int modo = -1;             /* 0xEB as it is */
  int efecto = -1;           /* 0xF9: 0..5; -1 = does not apply (light off or syncing) */
  int color = -1;            /* 0xFA: 0..0x2F; -1 = does not apply */
};

/* It only reads: it changes nothing in the monitor (not even the Enable). `dev` empty = look for the bus. */
bool leerEstado(Estado &e, std::string *err = nullptr, const std::string &dev = std::string());

/* Turns EdgeSync on or off. If it is already as asked it writes nothing. When turning it on it notes how the light and the effect
   were (in ~/.local/state/odysseyvk/luces) and gives them back when turning it off. `hecho` tells what was sent, for the log. */
bool edgeSync(bool encender, Estado *queda = nullptr, std::string *err = nullptr, std::string *hecho = nullptr,
              const std::string &dev = std::string());

}  // namespace luces
}  // namespace ddc

#endif
