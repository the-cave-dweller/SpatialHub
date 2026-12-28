/* stores.h — (1.98) the other stores in Juegos: Heroic (Epic, GOG, Amazon and its own added games), Lutris and Faugus
   Launcher, next to Steam.

   Rodolfo: «tambien mete otras tiendas al launcher, con el icono de cada una junto al texto de juegos dentro de la pestaña,
   manten la integracion consistente con nuestras opciones y estilos, y si esas tiendas tienen su propia forma de meter
   parametros rediseña nuestras opciones para adecuarse», and «la vista general no debe tener tiendas separadas (…) los
   juegos»: all the games go mixed in one list, and the stores' icons next to the title show one store alone.

   Each store is read from its own files, as Steam is (nothing is asked of its program): the installed games, their names,
   when they were last played and their covers. A game of another store is called by its store and its own id, so that it
   never meets a Steam appid: «heroic:gog:1423049311», «lutris:12», «faugus:elden-ring». That is the id the panel, the
   favourites, the hidden ones, the effects and integraciones.conf keep.

   Integraciones (what goes around the game: the variables, the commands in front, gamescope and the game's options) is the
   same for every store; what changes is where each store keeps it, and each one gets it in its own fields:
     Steam    one launch line: «gamescope … -- env VARIABLES commands %command% options» (integraciones.h)
     Heroic   GamesConfig/<game>.json: its environment variables, its wrappers, its game arguments and its own gamescope
     Lutris   the game's .yml: system.env, system.prefix_command, game.args and its own gamescope (system.gamescope_*)
     Faugus   games.json: launch_arguments (what goes before the game) and game_arguments
   With gamescope on, the variables go after its «--» with `env` (in the wrappers or the command in front), as in Steam's line:
   otherwise gamescope itself would take ODYSSEYVK=1 or ENABLE_MAKO=1. What the user had in those fields stays: OdysseyVK
   remembers what it put (integ::Juego::written) and only takes that away when it changes. Heroic and Faugus rewrite their
   file from what they have in memory, so with their window open it is written when it closes, like Steam; Lutris reads it
   on each launch and gets it at once. */
#ifndef ODYSSEY_STORES_H
#define ODYSSEY_STORES_H

#include <string>
#include <vector>

#include "integraciones.h"

namespace stores {

/* (1.98) Epic, GOG and Amazon with the user's own account (accounts.h), after the launchers that are read */
enum { kSteam = 0, kHeroic, kLutris, kFaugus, kEpic, kGog, kAmazon, kGuesthouse, kCount };
struct Info {
  const char *key;    /* "steam", "heroic"...: the beginning of its games' ids, and what serve.conf keeps */
  const char *name;   /* «Heroic»: a name, it is not translated */
};
const Info &info(int store);
/* the store of a game's id: digits = Steam; «heroic:…» Heroic...; -1 if it is none */
int storeOf(const std::string &id);
/* a game of a store other than Steam */
bool isOther(const std::string &id);
/* The owning game's identity from its process, including Heroic's native
   game-scoped variables when its already-running client handles the launch. */
std::string gameIdOfProcess(long pid);

/* its program or its data are on the computer */
bool installed(int store);
// The Steam library can exist on disk without a working client.
bool steamFlatpakInstalled();
/* its window is open: what is written in its files waits until it closes (Steam: integ::steamAbierto) */
bool isOpen(int store);
/* the store's icon from the desktop's icon theme, a PNG ("" if there is none) */
std::string iconFile(int store);

struct Game {
  int store = kHeroic;
  std::string id;          /* «heroic:legendary:Quail» */
  std::string name;
  long long lastPlayed = 0; /* seconds; 0 = never */
  std::string cover;    /* its vertical cover's file (JPEG or PNG, maybe without an extension); "" = none */
  std::string detail;     /* where it comes from inside the store: «Epic», «GOG», «Amazon», the Lutris runner... */
  bool installed = true;   /* Epic, GOG and Amazon list the whole library: what is not installed goes in grey in its store's view */
};
/* the installed games of Heroic, Lutris and Faugus, and the whole library of Epic, GOG and Amazon (Steam's: prefs::juegosSteam) */
// App Windows are launchers only. Recipe writers must exclude them.
std::vector<Game> games(bool includeGuesthouse = true);
// Read-only catalogue entries for the on-demand desktop library. Never feed
// these into launch routing, process matching or recipe writing.
std::vector<Game> availableGames();
std::vector<std::string> clientCommand(int store);
bool openClient(int store);
std::string libraryRevision();

/* Starts it through its store. On success, err may carry a routing warning. */
bool launch(const std::string &id, std::string *err = nullptr);
/* what is run for it (for the log and the test) */
std::vector<std::string> commandFor(const std::string &id);
/* Prepare the selected game's launch without starting a process. Lutris reads
   the identity from this game's YAML, including when its client is open. If
   annotation is unavailable the command stays usable and err explains why. */
bool prepareLaunch(const std::string &id, std::vector<std::string> &argv, std::string *err = nullptr);

/* ---- Integraciones in the store's own fields ---- */
/* the stores whose files Integraciones writes (Heroic, Lutris, Faugus); Epic, GOG and Amazon will take it when they launch (phase 3) */
bool writable(int store);
/* what goes in each of that store's fields, in its own words, for the panel: «Variables» → «ODYSSEYVK=1 ENABLE_MAKO=1» */
struct Field {
  std::string name, value;
};
std::vector<Field> fields(const std::string &id, const integ::Recipe &r);
/* the game's file in that store already has what `r` asks for (`written`: what was put the last time) */
bool upToDate(const std::string &id, const integ::Recipe &r, const std::string &written);
/* writes it, taking away first what was put the last time (`written`, which is updated). A copy of the file is kept in
   ~/.local/state/odysseyvk/stores/ the first time */
bool write(const std::string &id, const integ::Recipe &r, std::string &written, std::string *err = nullptr);
/* the file that is written for that game (for the panel and the log) */
std::string fileOf(const std::string &id);

}  // namespace stores

#endif
