/* Public store-adapter entry points for check_stores.py. This driver never
   launches a store, contacts an account or starts a game. */
#include "json_mini.h"
#include "stores.h"

#include <iostream>
#include <unistd.h>

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  const std::string op = argv[1], id = argc > 2 ? argv[2] : "";
  json::Value result = json::Value::object();
  std::vector<std::string> command;
  std::string error;
  if (op == "default-card") {
    for (const auto &gpu : integ::tarjetasParaJuego())
      if (gpu.predeterminada) result.at("pci") = json::Value::str(gpu.pci);
  } else if (op == "steam-flatpak") {
    result.at("installed") = json::Value::boolean(stores::steamFlatpakInstalled());
  } else if (op == "client") {
    command = stores::clientCommand(stores::storeOf(id));
  } else if (op == "list" || op == "available") {
    json::Value games = json::Value::array();
    result.at("revision") = json::Value::str(stores::libraryRevision());
    for (const auto &g : (op == "list" ? stores::games() : stores::availableGames())) {
      json::Value game = json::Value::object();
      game.at("id") = json::Value::str(g.id);
      game.at("name") = json::Value::str(g.name);
      if (op == "available" || !g.installed) game.at("installed") = json::Value::boolean(g.installed);
      game.at("cover") = json::Value::str(g.cover);
      games.items.push_back(game);
    }
    result.at("games") = games;
  } else if (op == "process") {
    result.at("id") = json::Value::str(stores::gameIdOfProcess(::getpid()));
  } else if (op == "route") {
    command = stores::commandFor(id);
    result.at("file") = json::Value::str(stores::fileOf(id));
  } else if (op == "prepare") {
    result.at("ok") = json::Value::boolean(stores::prepareLaunch(id, command, &error));
  } else if (op == "settings" && argc == 5) {
    const std::string mode = argv[3];
    std::string written = argv[4];
    integ::Recipe recipe;
    if (mode == "native" || mode == "scaled") {
      recipe.gamescope = true;
      recipe.fullscreen = recipe.cursor = true;
      recipe.gsOther = "-r 60";
      recipe.gsArgs = {"-f", "--force-grab-cursor", "-r", "60"};
      recipe.vars = {"ENABLE_MAKO=1", "NEURAL_FORGE_ENABLE=1"};
      recipe.front = {"spatialhub game"};
      recipe.options = "--fixture";
      if (mode == "scaled") {
        recipe.render = "1280x720";
        recipe.output = "1920x1080";
      }
    } else if (mode == "effects") {
      recipe.vars = {"MANGOHUD=1"};
    } else if (mode != "off") return 2;
    result.at("current") = json::Value::boolean(stores::upToDate(id, recipe, written));
    result.at("ok") = json::Value::boolean(stores::write(id, recipe, written, &error));
    result.at("written") = json::Value::str(written);
  } else return 2;
  json::Value args = json::Value::array();
  for (const auto &arg : command) args.items.push_back(json::Value::str(arg));
  result.at("command") = args;
  result.at("error") = json::Value::str(error);
  std::cout << "RESULT " << json::write(result, 0) << '\n';
}
