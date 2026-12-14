/* util_depth.cpp — (Windows, M-C of docs/PORT-WINDOWS.md) the functions of util.cpp that the depth network (depth.cpp)
   needs, until util.cpp itself joins spatialhub_core (the M0 queue). They do what util.cpp's do; the models' folder is
   %LOCALAPPDATA%/spatialhub/models/, where Linux has ~/.local/share/odysseyvk/models/: the same files, downloaded from the same
   place (Depth Anything V2 Small, Apache-2.0, huggingface.co/onnx-community/depth-anything-v2-small). When util.cpp joins the
   core, its carpetaRedes takes this folder under _WIN32 and this file goes. */
#include "util.h"

#include <windows.h>

#include <cstdlib>
#include <filesystem>
#include <string>

std::string strTrim(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && (unsigned char)s[a] <= ' ') a++;
  while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
  return s.substr(a, b - a);
}

std::string strLower(std::string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
  return s;
}

const char *entornoOdyssey(const char *nombre) {
  if (!nombre || !*nombre) return nullptr;
  if (const char *v = std::getenv(nombre)) return v;
  static const std::string pref = "ODYSSEYVK_", viejo = "ODYSSEY3D_";
  if (std::string(nombre).compare(0, pref.size(), pref) != 0) return nullptr;
  static std::string altern;
  altern = viejo + (nombre + pref.size());
  return std::getenv(altern.c_str());
}

namespace {
/* %LOCALAPPDATA% in UTF-8 with forward slashes (Windows takes them, and the file-name checks look for '/') */
std::string localAppData() {
  wchar_t w[32768];
  const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", w, 32768);
  if (n == 0 || n >= 32768) return ".";
  const int k = WideCharToMultiByte(CP_UTF8, 0, w, (int)n, nullptr, 0, nullptr, nullptr);
  std::string s((size_t)(k > 0 ? k : 0), '\0');
  if (k > 0) WideCharToMultiByte(CP_UTF8, 0, w, (int)n, &s[0], k, nullptr, nullptr);
  for (char &c : s)
    if (c == '\\') c = '/';
  return s;
}
bool existsUtf8(const std::string &path) {
  std::error_code ec;
  return std::filesystem::is_regular_file(std::filesystem::u8path(path), ec);
}
}  // namespace

std::string carpetaRedes() { return localAppData() + "/spatialhub/models/"; }
std::string rutaRedLigera() { return carpetaRedes() + "depth_anything_v2_small_fp16.onnx"; }
std::string rutaRedVieja() { return carpetaRedes() + "depth_anything_v2_small.onnx"; }
std::string rutaRedVideo() { return carpetaRedes() + "video_depth_anything_small_fp32.onnx"; }

bool esRedDeVideo(const std::string &ruta) {
  const size_t p = ruta.find_last_of("/\\");
  return strLower(p == std::string::npos ? ruta : ruta.substr(p + 1)).find("video") != std::string::npos;
}

/* as util.cpp's: FP32 first (1.18), then FP16 */
std::string rutaRedNuestra() {
  if (existsUtf8(rutaRedVieja())) return rutaRedVieja();
  if (existsUtf8(rutaRedLigera())) return rutaRedLigera();
  return rutaRedVieja();
}
