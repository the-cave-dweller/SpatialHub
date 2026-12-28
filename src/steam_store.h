#pragma once

#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// Store navigation is independent of rendering, game launches and accounts.
// A view supplies a destination, never a command or an arbitrary URL.
namespace steamstore {
enum class Surface { Desktop, Controller };

class Request {
public:
  static Request home(Surface surface) { return {Page::Store, surface}; }
  static std::optional<Request> product(Surface surface, std::string_view id) {
    // Steam AppIDs are nonzero uint32 values. Reject shortcuts, qualified
    // IDs from other stores and partially parsed strings.
    if (id.empty() || id.size() > 10 || id.front() == '0') return std::nullopt;
    uint32_t app = 0;
    const auto result = std::from_chars(id.data(), id.data() + id.size(), app);
    if (result.ec != std::errc{} || result.ptr != id.data() + id.size() || !app) return std::nullopt;
    return Request(Page::Store, surface, app);
  }
  static std::optional<Request> install(std::string_view id) {
    auto request = product(Surface::Desktop,id);
    if (request) request->page_ = Page::Install;
    return request;
  }
  static Request library() { return {Page::Library, Surface::Desktop}; }
  static Request bigPicture() { return {Page::BigPicture, Surface::Controller}; }
  static Request friends() { return {Page::Friends, Surface::Controller}; }

  bool controller() const { return surface_ == Surface::Controller; }
  bool store() const { return page_ == Page::Store; }
  std::string clientURI() const {
    if (page_ == Page::Install) return "steam://install/" + std::to_string(app_);
    if (page_ == Page::Library) return "steam://open/games";
    if (page_ == Page::BigPicture) return "steam://open/bigpicture";
    if (page_ == Page::Friends) return "steam://open/friends";
    if (app_) return "steam://store/" + std::to_string(app_);
    return controller() ? "steam://open/bigpicture/store" : "steam://store";
  }

  // A browser link is available to a future store view only on explicit request.
  std::optional<std::string> webURL() const {
    if (!store()) return std::nullopt;
    const std::string root = "https://store.steampowered.com/";
    return app_ ? root + "app/" + std::to_string(app_) + "/" : root;
  }

private:
  enum class Page { Store, Install, Library, BigPicture, Friends };
  Request(Page page, Surface surface, uint32_t app = 0) : page_(page), surface_(surface), app_(app) {}
  Page page_;
  Surface surface_;
  uint32_t app_;
  friend class Route;
};

// The caller owns the focus timeout and cancels the route on task switches.
// Each step can be consumed once, including across repeated focus events.
class Route {
public:
  Route(Request destination, bool observing) : destination_(destination) {
    if (!observing && destination_.store()) destination_.surface_ = Surface::Desktop;
  }

  bool fullscreen() const {
    return destination_.controller() && destination_.page_ != Request::Page::Friends;
  }
  bool pending() const { return state_ == State::Waiting; }

  std::optional<Request> next(bool focused, bool occupied) {
    if (occupied) state_ = State::Done;
    if (state_ == State::Done) return std::nullopt;
    if (fullscreen() && destination_.store() && !focused) {
      if (pending()) return std::nullopt;
      state_ = State::Waiting;
      return Request::bigPicture();
    }
    state_ = State::Done;
    return destination_;
  }

private:
  enum class State { Initial, Waiting, Done };
  Request destination_;
  State state_ = State::Initial;
};

inline bool clientWindow(std::string_view lowerAppId) {
  return lowerAppId == "steam" || lowerAppId == "com.valvesoftware.steam";
}
} // namespace steamstore
