// CPU-only check of the user-supplied model locator (src/neural_model.h). It builds a tiny stand-in folder in a
// temporary directory: no real weights are read, written or needed.
//   c++ -std=c++17 -O2 tools/test_neural_model.cpp src/json_mini.cpp -o /tmp/neural_model && /tmp/neural_model
#include "../src/neural_model.h"

#include <cstdio>
#include <stdexcept>
#include <unistd.h>

namespace {
namespace fs = std::filesystem;

void require(bool ok, const std::string &message) {
  if (!ok) throw std::runtime_error(message);
}
void put(const fs::path &path, const std::string &bytes) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << bytes;
}
std::string manifest(const std::string &a, const std::string &b, int tensors, const std::string &secondFile = "decoder32.e4m3") {
  auto upper = [](std::string s) {
    for (char &c : s) c = (char)std::toupper((unsigned char)c);
    return s;
  };
  return "{\"source\":{\"file\":\"nvngx_dlssnr.dll\",\"build\":\"0.0.0.0\",\"sha256\":\"00\",\"resource\":\"X\",\"verified\":\"True\"},"
         "\"network\":\"full\",\"totals\":{\"blockCount\":1,\"tensorCount\":" + std::to_string(tensors) +
         ",\"byteLength\":" + std::to_string(a.size() + b.size()) + "},"
         "\"stages\":[{\"id\":\"encoder32\",\"file\":\"encoder32.e4m3\",\"packedByteLength\":" + std::to_string(a.size()) +
         ",\"sha256\":\"" + upper(sha256Hex(a)) + "\"},{\"id\":\"decoder32\",\"file\":\"" + secondFile +
         "\",\"packedByteLength\":" + std::to_string(b.size()) + ",\"sha256\":\"" + upper(sha256Hex(b)) + "\"}],"
         "\"tensors\":[{\"name\":\"t0\"},{\"name\":\"t1\"},{\"name\":\"t2\"}]}";
}
} // namespace

int main() {
  const fs::path root = fs::temp_directory_path() / ("spatialhub-neural-model-" + std::to_string(getpid()));
  int result = 0;
  try {
    const std::string a(4096, 'a'), b(1024, 'b');
    const fs::path home = root / "home", ours = home / ".local/share/odysseyvk/models/neural-rendering/full",
                   forge = home / ".local/share/neural-forge/model/full";

    const auto where = neuralmodel::candidates("full", home.string(), "", "");
    require(where.size() == 3 && where[0].first == (home / ".local/share/spatialhub/plugins/neural/model/full").string() && where[1].first == ours.string() &&
                where[2].first == forge.string() && where[2].second == "neural-forge", "ours first, then Neural Forge's");
    const auto named = neuralmodel::candidates("small", home.string(), (root / "data").string(), (root / "named").string());
    require(named.size() == 4 && named[0].second == "environment" &&
                named[2].first == (root / "data/odysseyvk/models/neural-rendering/small").string(), "a named folder first, XDG data next");
    require(neuralmodel::candidates("full", "", "", "").empty(), "no home, nowhere to look");

    std::vector<std::string> looked;
    neuralmodel::Model none = neuralmodel::find(where, &looked);
    require(!none.found && !none.whole && looked.size() == 3 && !none.problem.empty(), "nothing extracted yet");

    put(forge / "manifest.json", manifest(a, b, 3));
    put(forge / "model/encoder32.e4m3", a);
    neuralmodel::Model partial = neuralmodel::find(where);
    require(partial.found && !partial.whole && partial.problem == "model/decoder32.e4m3 is missing", "one stage file missing");
    put(forge / "model/decoder32.e4m3", b + "x");
    partial = neuralmodel::read(forge.string());
    require(partial.found && !partial.whole && partial.problem.find("1025 bytes") != std::string::npos, "a stage of another size");
    put(forge / "model/decoder32.e4m3", b);
    neuralmodel::Model whole = neuralmodel::find(where);
    require(whole.whole && whole.origin == "neural-forge" && whole.network == "full" && whole.build == "0.0.0.0" &&
                whole.sourceFile == "nvngx_dlssnr.dll" && whole.tensors == 3 && whole.bytes == a.size() + b.size() &&
                whole.stages.size() == 2 && whole.stages[1].bytes == b.size(), "Neural Forge's extraction, read where it is");
    require(neuralmodel::verify(whole), "both stages match their SHA-256 (written in capitals, as the manifest has them)");

    std::string changed = b;
    changed[7] = 'c';
    put(forge / "model/decoder32.e4m3", changed);
    neuralmodel::Model damaged = neuralmodel::read(forge.string());
    require(damaged.whole && !neuralmodel::verify(damaged) && !damaged.whole &&
                damaged.problem == "model/decoder32.e4m3 does not match the SHA-256 of its manifest", "same size, other bytes");
    put(forge / "model/decoder32.e4m3", b);

    put(ours / "manifest.json", manifest(a, b, 3));
    require(neuralmodel::find(where).origin == "neural-forge", "a half-made folder of ours does not hide a whole one");
    put(ours / "model/encoder32.e4m3", a);
    put(ours / "model/decoder32.e4m3", b);
    require(neuralmodel::find(where).origin == "spatialhub", "ours wins once it is whole");

    const fs::path odd = root / "odd";
    put(odd / "manifest.json", manifest(a, b, 4));
    require(!neuralmodel::read(odd.string()).whole && neuralmodel::read(odd.string()).problem.find("tensors") != std::string::npos,
            "the tensor list must match the totals");
    put(odd / "manifest.json", manifest(a, b, 3, "../decoder32.e4m3"));
    require(!neuralmodel::read(odd.string()).whole && neuralmodel::read(odd.string()).problem.find("plain file name") != std::string::npos,
            "a stage may not point outside its folder");
    put(odd / "manifest.json", "[1, 2");
    require(!neuralmodel::read(odd.string()).found, "not JSON");
    std::puts("PASS neural model locator");
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    result = 1;
  }
  std::error_code ec;
  fs::remove_all(root, ec);
  return result;
}
