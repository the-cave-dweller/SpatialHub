#pragma once
/* efectos_vk.h — (v1.18) the ReShade effects chain on the card: what runs in the viewer on each frame of a game, before the
   3D (see efectos.h).

   Like ReShade, without its runtime: each compiled effect (efectos::compilar) gives its textures, its samplers, its uniform
   buffer and its passes. Here:
     - the source (the game's capture, each frame's image) is copied to an RGBA8 image of our own, A; ReShade's "back buffer"
       is A and B in turns: each pass that draws to the back buffer reads one (the COLOR texture) and writes the other, and
       the output is the last one written. All in VK_IMAGE_LAYOUT_GENERAL, like the viewer's;
     - the depth (ReShade.fxh's DEPTH texture) comes from the 3D's map (R8G8, 255 = near): it is stretched to an image of our
       own of fixed size and two passes (shaders/efx_prof.frag) remove its 8-bit steps without moving the edges and leave it
       like that of a game with reversed Z and the far plane at 1000, ReShade's defaults: ReShade::GetLinearizedDepth gives
       z / 1000, with the nearest thing at 1 unit and the sky on the far plane;
     - the uniforms go in the command buffer (vkCmdUpdateBuffer): they change on each frame without stepping on one in
       flight;
     - it is compiled in another thread: meanwhile the viewer goes on with the previous chain (or without effects).
   What there is not: compute passes, 3D textures and the stencil (which in SMAA only saves work). An effect with any of that
   is skipped and the log says so. */
#include "efectos.h"

#include <vulkan/vulkan.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class VkDev;

class CadenaEfectos {
public:
  CadenaEfectos() = default;
  ~CadenaEfectos();
  CadenaEfectos(const CadenaEfectos &) = delete;
  CadenaEfectos &operator=(const CadenaEfectos &) = delete;

  void iniciar(VkDev *dev) { dev_ = dev; }
  void destruir();
  /* the settings that hold now (a game's, or nothing: Ajustes{} with none on) */
  void ajustar(const efectos::Ajustes &a);
  /* (v1.23) the size of the chain's back buffer when it is not the source's: the final resolution of the video upscaling
     above the screen's (6K, 8K). 0 = the source's. The source then reaches the back buffer repeated without a filter (each
     of its pixels, whole): the upscaling, which goes first, reads it by indices and leaves the back buffer at that size */
  void fijarSalida(int w, int h) { salW_ = w, salH_ = h; }
  int anchoSalida() const { return w_; }
  int altoSalida() const { return h_; }
  /* before recording the frame: with a w x h source, is there a chain ready? It picks up what is compiled and creates the
     card's part (waits for the card to finish if the chain changes). Leaves in *salida the image to show */
  bool preparar(int w, int h, VkImageView *salida);
  /* it has to be run again even if the source has not changed (a new setting, or an effect with time) */
  bool sucia() const { return sucia_; }
  /* records the chain in cb: from `fuente` (in GENERAL) to the output. `prof` (GENERAL) may be null: the 3D's map (R8G8, the
     nearness in .r) or, with `dosBytes`, the viewer's refined depth (r + g/255) */
  void grabar(VkCommandBuffer cb, VkImage fuente, int w, int h, VkImage prof, int pw, int ph, bool dosBytes = false);
  /* the view of the last pass's output (empty without a chain): the viewer's captures use it, like the screen */
  VkImageView vistaSalida() const { return cadena_.empty() ? VK_NULL_HANDLE : (salidaEnB_ ? b_.todo[0] : a_.todo[0]); }
  /* the output's image (for the test, which reads it) */
  VkImage imagenSalida() const { return salidaEnB_ ? b_.img : a_.img; }
  /* (v1.18) some effect in the chain reads the depth: with a new map it has to be run again even if the source is the same
     (a paused game, a photo). Without a chain (the effects off) it does not: MEASURED on 28 Nov in ShaderHub, on removing
     MXAO the flag stayed on and the depth network kept running for nobody (34 ms per map, a third of a core and 16 % of its
     card) until the session closed */
  bool conProfundidad() const { return conProf_ && !cadena_.empty(); }
  /* (3.6.32) for a second chain with the same settings: these, how many times they have been set, and whether what comes out
     depends on when it runs */
  const efectos::Ajustes &settings() const { return ajustes_; }
  uint64_t settingsSerial() const { return settingsSerial_; }
  bool changesWithTime() const;
  bool readsDepth() const { return conProfundidad() && !skipUnusedDepth_; }   /* and not only names it, as ReShade.fxh does */
  /* for the log: what runs and what does not */
  std::string resumen() const;

private:
  struct Img {
    VkImage img = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkFormat fmt = VK_FORMAT_UNDEFINED;
    uint32_t w = 0, h = 0, niveles = 1;
    VkImageView todo[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};   /* to sample: [0] UNORM, [1] SRGB */
    VkImageView base[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};   /* level 0, to draw */
  };
  struct Pase {
    VkPipeline pipe = VK_NULL_HANDLE;
    std::vector<int> destinos;   /* indices into the effect's texs; empty = the back buffer */
    bool srgb = false, cargar = false, limpiar = false, copiarAntes = false, mipmaps = false;
    uint32_t vertices = 3, vw = 0, vh = 0;
  };
  struct Efecto {
    std::string nombre;
    std::shared_ptr<efectos::Compilado> comp;
    std::vector<Img> texs;            /* the .fx's own (the COLOR and DEPTH ones have no image of their own) */
    std::vector<int> texDe;           /* per module texture: index into texs, -1 COLOR, -2 DEPTH */
    std::vector<VkSampler> muestreadores;
    std::vector<VkShaderModule> modulos;
    VkDescriptorSetLayout dslUbo = VK_NULL_HANDLE, dslMuestras = VK_NULL_HANDLE;
    VkPipelineLayout lay = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet setUbo = VK_NULL_HANDLE, setMuestras[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};   /* COLOR = A or B */
    VkBuffer ubo = VK_NULL_HANDLE;
    VkDeviceMemory uboMem = VK_NULL_HANDLE;
    std::vector<uint8_t> datos;       /* the uniform buffer, on the CPU */
    std::vector<Pase> pases;
    bool conTiempo = false;           /* some uniform with a source (timer, frametime...) */
  };
  struct Pedido {   /* what the other thread compiles */
    std::string clave;
    int w = 0, h = 0;
    std::vector<efectos::Efecto> lista;
    std::vector<std::shared_ptr<efectos::Compilado>> hechos;
    std::vector<std::string> fallos;
    std::atomic<bool> listo{false};
  };

  bool crearImg(Img &i, uint32_t w, uint32_t h, VkFormat f, uint32_t niveles, VkImageUsageFlags uso, std::string *err);
  void borrarImg(Img &i);
  uint32_t tipoMemoria(uint32_t bits, VkMemoryPropertyFlags props) const;
  bool construir(Pedido &p, std::string *err);
  bool construirEfecto(Efecto &e, const efectos::Efecto &aj, std::string *err);
  void borrarEfecto(Efecto &e);
  void borrarCadena();
  void llenarValores(Efecto &e, const efectos::Efecto &aj);
  void llenarFuentes(Efecto &e);
  bool subirTextura(Img &i, const std::string &ruta, std::string *err);
  void mipmaps(VkCommandBuffer cb, Img &i);
  std::string claveDe(int w, int h) const;
  bool armarProf(std::string *err);
  void borrarProf();
  void pasadaProf(VkCommandBuffer cb, int modo, Img &destino, bool dosBytes);

  VkDev *dev_ = nullptr;
  efectos::Ajustes ajustes_;
  uint64_t settingsSerial_ = 0;
  std::vector<Efecto> cadena_;
  std::vector<efectos::Efecto> ajustesCadena_;   /* those of each effect of the chain, in order */
  Img a_, b_, prof_;
  /* (v1.18) the effects' depth (shaders/efx_prof.frag): the stretched map, the horizontal pass and, in prof_, the vertical
     one already as game depth */
  Img profCruda_, profTmp_;
  VkSampler muestraProf_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout dslProf_ = VK_NULL_HANDLE;
  VkPipelineLayout layProf_ = VK_NULL_HANDLE;
  VkDescriptorPool poolProf_ = VK_NULL_HANDLE;
  VkDescriptorSet setProf_[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};   /* reads profCruda_ · reads profTmp_ */
  VkPipeline pipeProf_ = VK_NULL_HANDLE;
  VkShaderModule modProf_[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
  int w_ = 0, h_ = 0;
  int salW_ = 0, salH_ = 0;         /* (v1.23) the requested back buffer (0 = the source's) */
  int fuenteW_ = 0, fuenteH_ = 0;   /* and the source it was prepared with */
  std::string claveHecha_;
  std::shared_ptr<Pedido> pedido_;
  std::vector<std::string> fallos_;
  bool sucia_ = false;
  bool salidaEnB_ = false;
  bool profPuesta_ = false;
  bool conProf_ = false;
  bool skipUnusedDepth_ = false;
  bool profDos_ = false;   /* the last one came refined (to say so in the log when it changes) */
  uint64_t cuadros_ = 0;
  double t0_ = -1.0, tAnterior_ = -1.0;
  VkPhysicalDeviceMemoryProperties memProps_{};
  bool memLeida_ = false;
};
