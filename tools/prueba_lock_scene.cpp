// Test the Qt Quick component in an isolated Xvfb window. The test keeps its frames in memory.
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QQuickItem>
#include <QQuickView>
#include <QSignalSpy>
#include <QTest>

#include <cstdio>
#include <functional>

static bool waitFor(const std::function<bool()> &ready, int timeout = 3000) {
  QElapsedTimer timer;
  timer.start();
  while (!ready() && timer.elapsed() < timeout) QTest::qWait(20);
  return ready();
}

int main(int argc, char **argv) {
  QGuiApplication app(argc, argv);
  if (argc < 2 || argc > 3 || app.platformName() != QStringLiteral("xcb") || !qEnvironmentVariableIsSet("SPATIALHUB_VIRTUAL_TEST"))
    return 2;
  const bool software = argc == 3 && QString::fromLocal8Bit(argv[2]) == QStringLiteral("software");
  QQuickView view;
  view.setResizeMode(QQuickView::SizeRootObjectToView);
  view.setSource(QUrl::fromLocalFile(QFileInfo(QString::fromLocal8Bit(argv[1])).absoluteFilePath()));
  view.resize(320, 180);
  view.show();
  QQuickItem *root = view.rootObject();
  if (!root || !waitFor([&] { return view.isExposed(); })) return 2;
  QQuickItem *effect = nullptr;
  for (QQuickItem *child : root->childItems())
    if (child->property("sceneTime").isValid()) effect = child;
  if (!effect) return 2;

  int failures = 0;
  auto check = [&](bool passed, const char *name) {
    std::printf("%s %s\n", passed ? "PASS" : "FAIL", name);
    if (!passed) ++failures;
  };
  auto time = [&] { return effect->property("sceneTime").toDouble(); };
  auto available = [&] { return root->property("sceneAvailable").toBool(); };
  const QRgb fallback = qRgb(8, 13, 25);
  if (software) {
    QTest::qWait(250);
    const QImage image = view.grabWindow();
    check(!available() && time() == 0 && !image.isNull() && image.pixel(30, 30) == fallback,
          "Qt Quick software backend draws the static fallback without ticking");
    return failures != 0;
  }

  for (const char *scene : {"bubbles", "snow", "stars", "lights", "ball"}) {
    root->setProperty("scene", QString::fromLatin1(scene));
    const double before = time();
    const bool started = waitFor([&] { return available() && time() > before + 0.05; });
    const QImage first = view.grabWindow();
    const double takenAt = time();
    const bool advanced = waitFor([&] { return time() > takenAt + 0.18; });
    const QImage later = view.grabWindow();
    check(started && advanced && !first.isNull() && !later.isNull() && first.pixel(30, 30) != fallback && first != later, scene);
  }

  root->setProperty("fps", 12);
  QSignalSpy updates(effect, effect->metaObject()->method(effect->metaObject()->indexOfSignal("sceneTimeChanged()")));
  QTest::qWait(420);
  check(updates.isValid() && updates.size() >= 2 && updates.size() <= 6, "FPS limits scene uniform updates");
  root->setProperty("fps", 30);

  root->setProperty("running", false);
  const double paused = time();
  QTest::qWait(190);
  check(time() == paused, "parent stops animation for a sleeping or inactive output");
  root->setProperty("running", true);
  check(waitFor([&] { return time() > paused; }), "parent restarts animation on wake");

  root->setVisible(false);
  const double hidden = time();
  QTest::qWait(190);
  check(time() == hidden, "hidden background stops animation even if running is true");
  root->setVisible(true);
  check(waitFor([&] { return time() > hidden; }), "visible background resumes animation");

  view.blockSignals(true);
  // Blocking the window signal models a compositor that stopped presenting this output.
  QTest::qWait(150);
  const double stalled = time();
  QTest::qWait(190);
  check(time() == stalled, "missing swap acknowledgements stop scene updates");
  view.blockSignals(false);
  view.update();
  check(waitFor([&] { return time() > stalled; }), "swaps rearm animation after presentation resumes");

  view.hide();
  const double windowHidden = time();
  QTest::qWait(190);
  check(time() == windowHidden, "hiding the window stops its background timer");

  root->setSize(QSizeF(3840, 2160));
  const QSizeF capped = effect->property("resolution").toSizeF();
  check(capped == QSizeF(1920, 1080), "4K outputs use a capped 16:9 render target");
  root->setSize(QSizeF(320, 180));
  view.show();
  root->setProperty("scene", QStringLiteral("../not-a-scene"));
  QTest::qWait(150);
  const QImage image = view.grabWindow();
  check(!available() && !image.isNull() && image.pixel(30, 30) == fallback, "unknown scene safely uses the dark fallback");
  return failures != 0;
}
