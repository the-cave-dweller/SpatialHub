/* test_dlss_import.cpp — src/dlss_import.h in folders of its own: the Downloads folder from user-dirs.dirs, the file only by its exact
   name at the top, the PE check on built files (not NVIDIA's), a stand-in extractor, the note that stops a second extraction.
   g++ -std=c++17 -O1 -Isrc tools/test_dlss_import.cpp -o /tmp/test_dlss_import && /tmp/test_dlss_import   (needs `cc` for a stand-in extract.so) */
#include "dlss_import.h"

#include <cstdio>
#include <cstdlib>

static int failures = 0;
#define CHECK(c)                                                                     \
  do {                                                                               \
    if (!(c)) std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c), failures++; \
  } while (0)

template <class T>
static void put(std::string &b, size_t off, T v) {
  if (b.size() < off + sizeof v) b.resize(off + sizeof v);
  std::memcpy(&b[off], &v, sizeof v);
}
/* a minimal PE32+ with one section holding an export table of `name` */
static std::string pe(uint16_t machine, const char *name, size_t pad) {
  std::string b(0x400, '\0');
  b[0] = 'M', b[1] = 'Z';
  const uint32_t at = 0x80;
  put<uint32_t>(b, 0x3c, at);
  put<uint32_t>(b, at, 0x4550);
  put<uint16_t>(b, at + 4, machine);
  put<uint16_t>(b, at + 6, 1);
  put<uint16_t>(b, at + 20, 240);   /* optional header size */
  put<uint16_t>(b, at + 24, 0x20b);
  put<uint32_t>(b, at + 24 + 112, 0x1000);   /* export directory RVA */
  const size_t sec = at + 24 + 240;
  put<uint32_t>(b, sec + 8, 0x1000), put<uint32_t>(b, sec + 12, 0x1000), put<uint32_t>(b, sec + 16, 0x200), put<uint32_t>(b, sec + 20, 0x200);
  /* the export directory at file 0x200 (RVA 0x1000): one name, its pointer list at RVA 0x1040, the name at RVA 0x1050 */
  put<uint32_t>(b, 0x200 + 24, 1), put<uint32_t>(b, 0x200 + 32, 0x1040);
  put<uint32_t>(b, 0x240, 0x1050);
  std::memcpy(&b[0x250], name, std::strlen(name) + 1);
  b.resize(b.size() + pad, '\0');
  return b;
}

int main() {
  char tmpl[] = "/tmp/dlss-import-XXXXXX";
  const std::string root = ::mkdtemp(tmpl);
  ::setenv("HOME", root.c_str(), 1);
  ::setenv("XDG_CONFIG_HOME", (root + "/config").c_str(), 1);
  ::setenv("XDG_DATA_HOME", (root + "/data").c_str(), 1);
  ::setenv("XDG_STATE_HOME", (root + "/state").c_str(), 1);
  ::setenv("PATH", (root + "/bin:/usr/bin:/bin").c_str(), 1);
  ::unsetenv("NEURAL_FORGE_CLI");
  CHECK(dlssimport::downloadsDir() == root + "/Downloads");
  std::filesystem::create_directories(root + "/config");
  std::ofstream(root + "/config/user-dirs.dirs") << "XDG_DESKTOP_DIR=\"$HOME/Escritorio\"\nXDG_DOWNLOAD_DIR=\"$HOME/Descargas\"\n";
  CHECK(dlssimport::downloadsDir() == root + "/Descargas");
  CHECK(dlssimport::scan().outcome == dlssimport::Outcome::Nothing && dlssimport::scan().verdict == dlssimport::Verdict::Missing);

  /* checks */
  CHECK(dlssimport::check("hello") == dlssimport::Verdict::NotPe);
  CHECK(dlssimport::check(pe(0x14c, "NVSDK_NGX_Init", 0)) == dlssimport::Verdict::Not64);
  CHECK(dlssimport::check(pe(0x8664, "SomethingElse", 0)) == dlssimport::Verdict::NoNgxExports);
  CHECK(dlssimport::check(pe(0x8664, "NVSDK_NGX_Init", 0)) == dlssimport::Verdict::BadSize);
  const std::string good = pe(0x8664, "NVSDK_NGX_Init", dlssimport::kLeast);
  CHECK(dlssimport::check(good) == dlssimport::Verdict::Ok);

  /* only the exact name at the top */
  std::filesystem::create_directories(root + "/Descargas/sub");
  std::ofstream(root + "/Descargas/sub/nvngx_dlssnr.dll") << good;
  std::ofstream(root + "/Descargas/NVNGX_DLSSNR.DLL") << good;
  CHECK(dlssimport::scan().verdict == dlssimport::Verdict::Missing);
  std::ofstream(root + "/Descargas/nvngx_dlssnr.dll") << "not a dll";
  CHECK(dlssimport::scan().outcome == dlssimport::Outcome::WrongFile && dlssimport::scan().verdict == dlssimport::Verdict::NotPe);
  std::ofstream(root + "/Descargas/nvngx_dlssnr.dll", std::ios::trunc) << good;
  CHECK(dlssimport::scan().outcome == dlssimport::Outcome::NeedsExtractor);

  /* a stand-in extractor that writes the extraction where Neural Forge's would */
  std::filesystem::create_directories(root + "/bin");
  {
    std::ofstream s(root + "/bin/neural-forge-cli");
    s << "#!/bin/sh\n[ \"$1\" = extract-model ] && [ -f \"$2\" ] || exit 2\nmkdir -p \"$XDG_DATA_HOME/neural-forge/model/full\" && echo '{}' > "
         "\"$XDG_DATA_HOME/neural-forge/model/full/manifest.json\"\necho \"$2\" >> \"$HOME/calls\"\n";
  }
  ::chmod((root + "/bin/neural-forge-cli").c_str(), 0755);
  const dlssimport::Result r = dlssimport::extract(dlssimport::scan());
  CHECK(r.outcome == dlssimport::Outcome::Extracted && r.sha256.size() == 64);
  CHECK(std::filesystem::exists(root + "/Descargas/nvngx_dlssnr.dll"));   /* never removed */
  CHECK(dlssimport::extractedHash() == r.sha256);
  CHECK(dlssimport::scan().outcome == dlssimport::Outcome::AlreadyDone);
  CHECK(dlssimport::extract(dlssimport::scan()).outcome == dlssimport::Outcome::AlreadyDone);
  std::string calls;
  plugins::readText(root + "/calls", &calls);
  CHECK(std::count(calls.begin(), calls.end(), '\n') == 1);

  /* (2.8.2) the plugin's extract.so goes first: a stand-in built here, which writes into the plugin's place, and one of another ABI */
  auto library = [&](const std::string &name, int abi) {
    const std::string src = root + "/" + name + ".c", so = root + "/" + name + ".so";
    std::ofstream(src) << "#include <stdio.h>\n#include <stdlib.h>\n#include <sys/stat.h>\nint shn_extract_abi(void){return " << abi
                       << ";}\nint shn_extract_dlssnr(const char*d,const char*o,int r,char*m,size_t n){(void)o;(void)r;char p[4096];"
                          "snprintf(p,sizeof p,\"mkdir -p \\\"%s/spatialhub/plugins/neural/model/full\\\" && echo '{}' > \\\"%s/spatialhub/plugins/neural/model/full/manifest.json\\\"\","
                          "getenv(\"XDG_DATA_HOME\"),getenv(\"XDG_DATA_HOME\"));if(system(p))return 1;"
                          "snprintf(m,n,\"state = extracted\\nfolder = %s/spatialhub/plugins/neural/model/full\\nbuild = 310.5\\n\",getenv(\"XDG_DATA_HOME\"));"
                          "FILE*f=fopen(d,\"rb\");if(!f)return 1;fclose(f);return 0;}\n";
    CHECK(std::system(("cc -shared -fPIC -o '" + so + "' '" + src + "'").c_str()) == 0);
    return so;
  };
  std::filesystem::remove_all(root + "/data/neural-forge"), std::filesystem::remove(dlssimport::statePath());
  ::setenv("SPATIALHUB_NEURAL_EXTRACT", library("other", 2).c_str(), 1);
  CHECK(dlssimport::extract(dlssimport::scan()).outcome == dlssimport::Outcome::Failed);
  ::setenv("SPATIALHUB_NEURAL_EXTRACT", library("extract", 1).c_str(), 1);
  const dlssimport::Result own = dlssimport::extract(dlssimport::scan());
  CHECK(own.outcome == dlssimport::Outcome::Extracted && own.folder == dlssimport::extractionDir() && own.detail == "extracted");
  CHECK(std::filesystem::exists(dlssimport::extractionDir() + "/manifest.json") && dlssimport::extractionThere());
  CHECK(dlssimport::scan().outcome == dlssimport::Outcome::AlreadyDone);
  calls.clear();
  plugins::readText(root + "/calls", &calls);
  CHECK(std::count(calls.begin(), calls.end(), '\n') == 1);   /* Neural Forge's command line was not used */
  ::unsetenv("SPATIALHUB_NEURAL_EXTRACT");
  std::filesystem::remove_all(root);
  std::printf(failures ? "test_dlss_import: %d failures\n" : "test_dlss_import: all passed\n", failures);
  return failures ? 1 : 0;
}
