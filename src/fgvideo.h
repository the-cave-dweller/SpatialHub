#pragma once
/* fgvideo.h — (v1.18) frame generation for VIDEOS (not games), inside the viewer.
   Rodolfo: «y no puedes poner una capa de vulkan entre los videos (no juegos) y el 3d donde se puedan generar?» and
   «todo esto puede no afectar a como lo hace con los juegos?, digo, ser independiente».

   A Vulkan layer only lives inside the program that draws (the game, mpv): between the video's window and the viewer there
   is none. So here the viewer talks to mako-fg-host (MAKO FG, the one `odysseyvk mako instalar` installs) through its
   protocol 3, the same one MAKO's layer uses (engine/mako-backend/src/mako_fg.cpp):
     - Hello (protocol 3), Devices (the viewer's card, by its deviceUUID) and Open with 2 input images and N output ones,
       optimal RGBA8 with exported dedicated memory (opaque fd), and an exported timeline semaphore
     - each real frame of the video is copied to input b%2 and signals v; Schedule with times i/(N+1); the host signals
       v+1..v+N as each generated one is done; the next real one is v+N+1
   MEASURED on 27 Nov with a 24 fps clip (tools/prueba_fg_video.cpp): 1.7 ms per frame at 1080p and 2.3 ms at 4K on the 4090.

   The generated ones are copied to a ring of our own (the host rewrites its outputs on the next batch, and the viewer may
   have frames in flight still reading them) and are shown spread over the video's interval: with x2, the generated one
   between the previous real one and the new one as soon as the new one arrives, and the new one half an interval later. So
   the video runs N/(N+1) of an interval behind (21 ms with 24 fps and x2).

   Independent of games: it only opens with 3D over something that is not a game; its mako-fg-host is not any game's;
   nothing goes to the Steam line or the layer. If anything fails, it is turned off for the session and 3D goes on with the
   real frames. */
#include "vkdev.h"
#include "frame_trace.h"

#include <string>
#include <vector>

class FgVideo {
public:
  FgVideo() = default;
  ~FgVideo() { cerrar(); }
  FgVideo(const FgVideo &) = delete;
  FgVideo &operator=(const FgVideo &) = delete;

  /* opens (or leaves as it is if it already fits) the host and the images for w x h frames with this multiplier (2 to 4) */
  /* `formato`: the source's (B8G8R8A8 for the capture, R8G8B8A8 for the CPU upload): the ring has the same one, because the
     bytes go through the host's RGBA8 images as they are */
  /* `most`: (v1.78) room for so many generated per real one, whatever the multiplier (those made to measure for ShaderBeam, haz_clock.h) */
  bool preparar(VkDev &dev, int w, int h, int mult, VkFormat formato, std::string *err, int most = 0);
  void cerrar();
  bool abierto() const { return ctx_ >= 0; }
  int multiplicador() const { return mult_; }
  int room() const { return (int)n_; }   /* (v1.78) how many can be generated per real one */

  /* a new real frame (the image imported from the capture, in GENERAL): it is copied to the input, the generated ones are
     requested and their moments planned. False if the host failed (then it is closed) */
  /* `times`: (v1.78) the moments to generate (0 to 1 between the previous real one and this); without it, the multiplier's. They are brought
     from the host one by one, as they are shown: the first one is waited for, and the others are done by then */
  bool nuevoReal(const VkImg &src, double ahora, std::string *err, const std::vector<float> *times = nullptr,
                 frame_trace::Capture capture = {});
  /* what has to be drawn now: the view of a generated one, or VK_NULL_HANDLE (the real one). `cambio` = other than before */
  VkImageView vista(double ahora, bool *cambio);
  /* (v1.70) the same by its place in the batch (0 the first generated one, multiplicador()-1 the real one) and not by the clock: with
     ShaderBeam by itself each CRT refresh has its frame, and by the clock a millisecond's difference skipped one or lit it twice */
  VkImageView vistaEn(size_t place, bool *cambio);
  /* (v1.18) that view's image (in GENERAL) and its size: ReShade's effects go over the generated ones too */
  VkImage imagenDe(VkImageView v, frame_trace::Generated *identity = nullptr) const {
    for (const Img &im : anillo_)
      if (im.view == v && v != VK_NULL_HANDLE) {
        if (identity) *identity = im.identity;
        return im.img;
      }
    return VK_NULL_HANDLE;
  }
  int ancho() const { return w_; }
  int alto() const { return h_; }
  /* how many have been shown (for the log and the state) */
  long reales() const { return reales_; }
  long generados() const { return generadosVistos_; }

private:
  struct Img {
    VkImage img = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    frame_trace::Generated identity;
  };
  bool crearExportada(Img &im, VkImageUsageFlags uso, int *fd, std::string *err);
  bool crearAnillo(Img &im, std::string *err);
  void destruir(Img &im);
  bool bring(size_t i, std::string *err);   /* (v1.78) generated one number i of the batch, from the host to the ring, if it is not there yet */
  bool enviar(size_t k, uint64_t espera, uint64_t senal, std::string *err);   /* buffer k of cbs_, with its fence */

  VkDev *dev_ = nullptr;
  int w_ = 0, h_ = 0;
  VkFormat formato_ = VK_FORMAT_B8G8R8A8_UNORM;
  uint32_t n_ = 0;   /* generated per real one, at most */
  int mult_ = 1;
  struct Pending {
    size_t output = 0, ring = 0;
    uint64_t value = 0;
    bool here = false;
    frame_trace::Generated identity;
  };
  std::vector<Pending> pending_;   /* (v1.78) the batch's generated ones that are brought one by one */
  int control_ = -1, ctx_ = -1;
  std::vector<Img> fuente_, destino_, anillo_;
  VkSemaphore tl_ = VK_NULL_HANDLE;
  VkCommandPool pool_ = VK_NULL_HANDLE;
  std::vector<VkCommandBuffer> cbs_;
  std::vector<VkFence> vallas_;
  size_t cbSig_ = 0;
  uint64_t valor_ = 1, ultimoFin_ = 0;
  long lote_ = 0;
  uint64_t traceBatch_ = 0;
  frame_trace::Capture traceInput_;
  size_t anilloSig_ = 0;
  /* the plan: when to show each generated one of the last batch, and then the real one */
  std::vector<std::pair<double, VkImageView>> plan_;
  VkImageView ultimaVista_ = VK_NULL_HANDLE;
  double ultimoReal_ = -1.0, intervalo_ = 1.0 / 24.0;
  long reales_ = 0, generadosVistos_ = 0;
};
