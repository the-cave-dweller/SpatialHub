/* accounts.h — (1.98) Epic Games, GOG and Amazon Games in Juegos with the user's own account, without another launcher.

   Rodolfo, after the stores read from Heroic, Lutris and Faugus: «no tengo heroic ni otras tiendas instaladas», pointing at
   Heronite, which already does it; «si lo haces que sea de la forma mas eficiente que puedas, incluso si quieres usar c++ o
   rust». Heronite is GPL-3.0 and SpatialHub under a noncommercial license: nothing of its code is here, only the same approach, which is also
   Heroic's: the stores' own open tools, run as separate programs, keep the session and will install the games
   (legendary for Epic, gogdl for GOG, nile for Amazon; they come inside Heroic's package, or in the PATH). What they lack is
   done here: GOG's library through its web API with the token gogdl keeps, and every cover.

   Signing in needs no window of ours: the store's page opens in the browser and the code it gives is pasted in the panel
   (Epic: the authorizationCode on legendary.gl/epiclogin; GOG: the final address, with code=; Amazon: the final address,
   with openid.oa2.authorization_code=). The sessions live in ~/.config/spatialhub/stores/, apart from Heroic's.

   Everything slow (the tools start Python, the library and the covers come from the network) runs in a process of its own
   (`spatialhub stores refresh`, or the panel's `--stores-refresh`), which leaves small files in ~/.cache/spatialhub/stores/:
   the panel only reads them, and never waits for the network. */
#ifndef ODYSSEY_ACCOUNTS_H
#define ODYSSEY_ACCOUNTS_H

#include <string>
#include <vector>

namespace accounts {

enum { kEpic = 0, kGog, kAmazon, kCount };
const char *key(int a);    /* "epic", "gog", "amazon": the beginning of its games' ids */
const char *name(int a);   /* «Epic Games», «GOG», «Amazon Games» */
const char *tool(int a);   /* "legendary", "gogdl", "nile" */
/* the store of an id ("epic:Quail" → kEpic), or -1 */
int ofId(const std::string &id);

/* the tool, in the PATH or inside Heroic's package; "" if it is not on the computer */
std::string toolPath(int a);
bool available(int a);

struct Status {
  bool signedIn = false;
  std::string user;          /* the account's name, when the store gives it */
  bool refreshing = false;   /* a refresh is running now */
  long long updated = 0;     /* when the library was last brought (seconds); 0 = never */
  std::string error;         /* why the last sign in or refresh failed, as the tool said it ("" = it went well) */
};
Status status(int a, bool readCatalogue = true);
// Launch a worker only for connected accounts with stale data.
void startDueRefresh();

/* the page to sign in, to open in the browser (Amazon's is asked of nile, which remembers what goes with it) */
std::string loginUrl(int a, std::string *err = nullptr);
/* with what was pasted (the code, the final address or Epic's whole JSON) */
bool signIn(int a, const std::string &pasted, std::string *err = nullptr);
bool signOut(int a, std::string *err = nullptr);

struct Owned {
  std::string id;           /* the store's own: Epic's app_name, GOG's product id, Amazon's product id */
  std::string title;
  std::string cover;        /* the downloaded cover's file, "" while there is none */
  bool installed = false;
  std::string platform;     /* «Windows», «Linux» (Epic) */
};
/* the library as the last refresh left it (fast: a small file) */
std::vector<Owned> library(int a);

/* starts a refresh of the library and its covers in a process of its own (nothing if one is running) */
void startRefresh(int a);
/* the refresh itself (that process): the library, then the covers; 0 if it went well */
int refreshMain(const std::string &which);

/* what changes when a session, a library or a refresh changes: the panel remakes Juegos when it does */
std::string signature(std::string *activity = nullptr);

/* ---- (phase 2) installing, in ~/Games/SpatialHub, in a process of its own (one at a time) ---- */
struct Install {
  bool running = false;   /* installing (or removing) now */
  bool removing = false;
  bool failed = false;    /* it stopped without finishing: `error` says why (the tool's last line) */
  float percent = 0.0f;   /* 0..100, as the tool says it */
  std::string error;
};
Install installState(const std::string &fullId);
/* the title of what is being installed now, or "" */
std::string busyWith();
/* starts installing it (or, with `remove`, uninstalling it); false and `err` = what is being installed, if something is */
bool startInstall(const std::string &fullId, const std::string &title, bool remove, std::string *err = nullptr);
/* stops it (the tool keeps what it downloaded: Epic's goes on from there next time) */
bool cancelInstall(const std::string &fullId);
/* that process: the tool, its progress in a small file, and the library's «installed» updated */
int installMain(const std::string &which, const std::string &id, const std::string &title, bool remove);
/* what changes with an install's progress: the panel remakes the rows (without reading the covers again) */
std::string progressSignature();

/* how an installed game is started: through its tool, with `wrapper` (what Integraciones puts in front of the game: gamescope, env
   with the variables, the commands) and umu-run for Windows games as its --wrapper, and `gameArgs` after the game (Epic). Empty if
   it cannot be yet */
std::vector<std::string> launchCommand(const std::string &fullId, const std::string &wrapper = std::string(), const std::string &gameArgs = std::string());
/* that --wrapper as it would go (for the panel): with umu-run at the end for a Windows game */
std::string wrapperFor(const std::string &fullId, const std::string &wrapper);

}  // namespace accounts

#endif
