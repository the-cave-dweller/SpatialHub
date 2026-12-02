/* saver_windows.h — (1.98) for a screen saver without 3D: where the windows of its screen are, and who goes about on them (penguins.h), in a thread of its
   own. It only looks: nothing of the desktop changes */
#pragma once

#include <memory>
#include <string>
#include <vector>

class SaverWindows {
public:
  struct Box {   /* in widths of the screen, and how near it is; and which one it is (a panel's begins with «panel ») */
    float x = 0, y = 0, w = 0, h = 0, depth = 0;
    std::string id;
  };
  SaverWindows();
  ~SaverWindows();
  SaverWindows(const SaverWindows &) = delete;
  SaverWindows &operator=(const SaverWindows &) = delete;

  bool start(const std::string &connector, std::string *err);
  void stop();
  /* which one is out (screensavers.h), in percent how many there are and how fast, and whether it covers the windows */
  void saver(const std::string &id, int many, int speed, bool covers);
  /* the windows and the panels, from the bottom to the top */
  std::vector<Box> boxes() const;
  /* who goes about, as the drawing takes them */
  std::vector<float> folk() const;
  /* something is at full screen there */
  bool fullScreen() const;

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};
