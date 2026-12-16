#include "efectos.h"
#include "effect_module.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>

int main(int argc, char **argv) {
  if (argc != 3)
    return 2;
  namespace fs = std::filesystem;
  fs::create_directories(argv[2]);
  const auto info = efectos::describir(argv[1]);
  if (!info.ok) {
    std::cerr << info.error << '\n';
    return 1;
  }
  std::cout << "depth=" << info.usaProfundidad << " compute=" << info.computo
            << " controls=" << info.controles.size() << '\n';
  for (const auto &c : info.controles) {
    std::cout << c.nombre << " =";
    for (int k = 0; k < c.componentes; ++k)
      std::cout << ' ' << c.defecto[k];
    std::cout << '\n';
  }
  for (int width : {1920, 3840}) {
    const auto fx = efectos::compilar(argv[1], width, width * 9 / 16, {});
    if (!fx || !fx->ok) {
      std::cerr << (fx ? fx->error : "No module") << '\n';
      return 1;
    }
    std::cout << "width=" << width << " modules=" << fx->spirv.size() << " warnings=" << fx->avisos << '\n';
    for (const auto &texture : fx->modulo->textures)
      std::cout << "texture " << texture.name << " " << texture.semantic << ' ' << texture.width << 'x'
                << texture.height << '\n';
    for (const auto &technique : fx->modulo->techniques)
      for (const auto &pass : technique.passes)
        std::cout << "pass " << technique.name << ' ' << pass.name << ' ' << pass.vs_entry_point << ' '
                  << pass.ps_entry_point << '\n';
    for (const auto &[entry, words] : fx->spirv) {
      const auto name = std::to_string(width) + "-" + entry + ".spv";
      if (fs::path(name).filename() != name)
        return 1;
      std::cout << name << ' ' << words.size() * 4 << " bytes\n";
      std::ofstream file(fs::path(argv[2]) / name, std::ios::binary);
      file.write(reinterpret_cast<const char *>(words.data()), words.size() * 4);
      if (!file)
        return 1;
    }
    if (fx->spirv.empty())
      return 1;
  }
  return 0;
}
