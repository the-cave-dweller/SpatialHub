// c++ -std=c++17 -Isrc tools/test_steam_history.cpp -o test_steam_history
#include "steam_history.h"
#include <cassert>
#include <cstdio>

static std::string number(uint32_t v) {
  std::string bytes;
  for (int i=0; i<4; ++i) bytes += char((v>>(i*8))&255);
  return bytes;
}

int main() {
  using namespace steamhistory;
  constexpr char dict[] = "appinfo\0appid\0common\0name\0type";
  const std::string keys(dict,sizeof dict);
  auto field=[](char type, int index) { return type+number(index); };
  const auto body = std::string(20,0)+field(0,0)+field(2,1)+number(1234)+field(0,2)+field(1,3)+
                    "Example"+char(0)+field(1,4)+"Game"+char(0)+char(8)+char(8);
  const auto header = number(0x0756442a)+number(1)+number(0)+number(256)+number(1)+number(80)+
                      number(5)+number(keys.size())+number(body.size())+number(0)+number(0);
  const auto shard = header+number(1234)+number(0)+number(body.size())+std::string(68,0)+keys+body;
  const std::set<std::string> played{"1234"};
  Names results;
  readShard(shard,{},results);
  readShard(shard,{"5678"},results);
  for (size_t len=0;len<shard.size();++len) readShard(shard.substr(0,len),played,results);
  for (int offset : {0,4,16,20,24,28,32,44,48,52}) readShard(std::string(shard).replace(offset,4,number(UINT32_MAX)),played,results);
  readShard(std::string(shard).replace(shard.find("Game"),4,"Tool"),played,results);
  assert(results.empty());
  readShard(shard,played,results);
  readShard(shard,played,results);
  assert(results.size()==1 && results.at("1234")=="Example");
  std::puts("Steam v42 history, app type, bounds and duplicate guards passed");
}
