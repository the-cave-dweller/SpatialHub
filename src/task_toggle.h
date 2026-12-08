/* task_toggle.h — (3.1.2) the hub's entry in the task bar hides and shows it. Rodolfo: «si toco el ícono en la barra de tareas se oculte; si
   bien no creo que pueda seguir la animación del sistema, sí que se oculte».

   The panel is a layer surface, which no task bar lists; its entry is a 1x1 transparent xdg toplevel (overlay.cpp, ponBarra) with the
   hub's app id. Clicking a task in KDE's task manager minimises it when it is the active window and activates (or unminimises) it
   otherwise. xdg-shell tells a client nothing of that, but the panel already watches the windows through KDE's window protocol (wm.h),
   which lists its own entry with its states. So:
   - its entry minimised (the task clicked while active)              -> the panel hides (its own fade);
   - its entry back from minimised (clicked again)                     -> the panel shows where and as it was;
   - while the panel shows it asks for its entry to be the active window, so the next click minimises it rather than activating it.
   The launcher (the .desktop entry, the menu) started again with no arguments does the same through SIGUSR2, and the panel sets its
   entry's minimised state to match, so the task bar and the panel never disagree. A plain activation of the entry is NOT taken as a
   click: KWin also activates it by itself when another window closes, and the panel must not vanish then.
   Header-only and pure; tools/test_task_toggle.cpp */
#pragma once

namespace tasktoggle {

enum class Do { Nothing, Hide, Show };

/* what was last seen of the panel's own entry */
struct Watch {
  bool seen = false, minimized = false;
};

/* one look at the entry: whether it is listed and minimised; `hidden` whether the panel is hidden now. The first look only learns */
inline Do step(Watch &w, bool present, bool minimized, bool hidden) {
  if (!present) {
    w.seen = false;
    return Do::Nothing;
  }
  const bool first = !w.seen, was = w.minimized;
  w.seen = true, w.minimized = minimized;
  if (first || minimized == was) return Do::Nothing;
  if (minimized) return hidden ? Do::Nothing : Do::Hide;
  return hidden ? Do::Show : Do::Nothing;
}

/* the launcher started again (SIGUSR2): the other way round from now */
inline Do relaunch(bool hidden) { return hidden ? Do::Show : Do::Hide; }

/* the hide's fade: what is seen at `t` seconds of `duration` (eased in, so it leaves quickly at the end) */
inline float fade(double t, double duration) {
  if (duration <= 0.0 || t >= duration) return 0.0f;
  if (t <= 0.0) return 1.0f;
  const double k = t / duration;
  return (float)(1.0 - k * k);
}

}  // namespace tasktoggle
