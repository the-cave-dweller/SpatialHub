/* saver.h — (2.0) the screen saver on a screen without 3D (or with Full 3D mode off): a window over everything, transparent where nothing is drawn, that
   lets the mouse through when the windows stay in sight. `spatialhub screensaver`, which the service starts (SaverKeeper) and the panel to try it.
   With Full 3D mode on its screen, its viewer draws it, in 3D */
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

/* `spatialhub screensaver --output X [--try | --preview]`: until it is told to end (SIGTERM); with --try, until the user comes back; with --preview, under the
   settings panel, which is in its column (Fondos' «Vista previa»), taking what is changed there as it goes */
int cmdSaver(int argc, char **argv);

/* starts and ends them when the computer is not used, in a thread of the service */
class SaverKeeper {
public:
  struct Screen {
    std::string connector, key;
    bool own = false;   /* Full 3D mode has it: its viewer draws the screen saver */
  };
  SaverKeeper();
  ~SaverKeeper();
  bool start(std::function<std::vector<Screen>()> screens, std::function<bool(const std::string &)> busy, std::string *err);
  // Keep the idle watcher alive, but do not enumerate screens or run savers during playback.
  void suspend(bool pause);
  void stop();

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};
