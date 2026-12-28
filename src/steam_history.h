#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace steamhistory {
using Names = std::map<std::string, std::string>;

// The Linux client's v42 shards hold a public game catalogue. Only accept
// named games in the selected account's play history. Cached art, store
// visits and the presence of a record alone say nothing about ownership.
inline void readShard(std::string_view data, const std::set<std::string> &played, Names &out) {
  constexpr size_t header = 44, stride = 80;
  const auto word = [](std::string_view b, size_t p) -> uint32_t {
    if (p > b.size() || b.size()-p < 4) return UINT32_MAX;
    const auto *s = reinterpret_cast<const unsigned char *>(b.data()+p);
    return s[0] | uint32_t(s[1])<<8 | uint32_t(s[2])<<16 | uint32_t(s[3])<<24;
  };
  if (data.size() < header || data.size() > 8*1024*1024 ||
      word(data,0) != 0x0756442a || word(data,4) != 1) return;
  const size_t entries = word(data,16), table = word(data,20), keys = word(data,24);
  const size_t strings = word(data,28), payload = word(data,32);
  if (entries > data.size()/stride || entries*stride != table || keys > 65536 ||
      table > data.size()-header || strings > data.size()-header-table ||
      payload != data.size()-header-table-strings) return;
  const auto names = data.substr(header+table, strings);
  const auto records = data.substr(header+table+strings);
  std::vector<std::string_view> dict;
  size_t pos = 0;
  for (size_t i=0; i<keys; ++i) {
    const auto end = names.find('\0',pos);
    if (end == names.npos) return;
    dict.push_back(names.substr(pos,end-pos));
    pos = end+1;
  }
  for (size_t i=0; i<entries; ++i) {
    const size_t at = header + i*stride;
    const uint32_t app = word(data,at);
    const size_t offset = word(data,at+4), size = word(data,at+8);
    if (!app || offset > payload || size > payload-offset || size < 50) continue;
    const auto id = std::to_string(app);
    if (!played.count(id)) continue;
    // Skip the metadata digest. Only read the leading common fields.
    const auto r = records.substr(offset+20,size-20);
    const auto field = [&](size_t at, char kind, std::string_view key) {
      if (at >= r.size() || r[at] != kind) return false;
      const auto index = word(r,at+1);
      return index < dict.size() && dict[index] == key;
    };
    if (!field(0,0,"appinfo") || !field(5,2,"appid") || word(r,10)!=app ||
        !field(14,0,"common") || !field(19,1,"name")) continue;
    const auto end = r.find('\0',24);
    if (end == r.npos || end <= 24 || end > 536 || !field(end+1,1,"type")) continue;
    const auto type = r.substr(end+6,5);
    if (type != std::string_view("Game\0",5) && type != std::string_view("game\0",5)) continue;
    const auto name = r.substr(24,end-24);
    if (name.find_first_of("\r\n\t") == name.npos) out.emplace(id, name);
  }
}
} // namespace steamhistory
