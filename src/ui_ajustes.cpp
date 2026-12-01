/* ui_ajustes.cpp — the 3D viewer's settings window (a process APART from the viewer).

   What it is for: the viewer keeps the keyboard and mouse of the panel's screen, so inside the overlay one can only tune
   with the keys and there is no way to choose WHICH depth network is set (Samsung's, ours, the displacement one...). This
   window is an independent program that talks to the viewer through the three files of src/ajuste.h:

     writes  ~/.local/state/odysseyvk/ajuste          (the numbers and the .onnx the viewer applies)
     reads   ~/.local/state/odysseyvk/estado          (what the viewer is really using)
     reads   ~/.local/state/odysseyvk/preferencias.log(what was touched, when and with which network set)

   It does not link with the viewer or with Vulkan: if this window closes or hangs, the weave does not notice and the 3D
   goes on the same. That is why it also serves to try odd networks (the .onnx the viewer's pill does not offer) without
   touching the viewer's code.

   It is only compiled if there is Qt6 (see CMakeLists.txt, option ODYSSEYVK_UI). Without a screen it can be tested with
   QT_QPA_PLATFORM=offscreen. */
#include "ajuste.h"
#include "camera.h"
#include "util.h"
#include <cstdio>
#include <cstring>

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QScrollBar>
#include <QList>
#include <QScreen>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QTextStream>
#include <QTimer>
#include <QImage>
#include <QPixmap>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

/* ---------------- how a slider translates to a number ---------------- */

static double delDeslizador(const ajuste::Clave &c, int posicion) {
  const double bruto = c.minimo + (c.maximo - c.minimo) * (double)posicion / 1000.0;
  if (c.entero) return std::floor(bruto + 0.5);
  const double paso = c.paso > 0.0 ? c.paso : 0.001;
  return std::floor(bruto / paso + 0.5) * paso;
}

static int alDeslizador(const ajuste::Clave &c, double v) {
  if (c.maximo <= c.minimo) return 0;
  double p = (v - c.minimo) / (c.maximo - c.minimo) * 1000.0;
  if (p < 0.0) p = 0.0;
  if (p > 1000.0) p = 1000.0;
  return (int)std::lround(p);
}

/* ---------------- the networks on the disk ---------------- */

/* A network and what it is called in the list. `nativa` is the one installed on the machine
   (~/.local/share/odysseyvk/models, or the program's own `modelos` folder): they are the ones we have tried here and the
   ones the converter uses by default. The rest —the USB stick, loose folders, whatever ODYSSEYVK_MODELOS says— comes out
   under `Otros`, just in case: we do not know whether they open or how they fit. */
struct Red {
  QString ruta;
  bool nativa = false;
  QString aviso;    /* something worth knowing before pressing `Aplicar al visor` */
};

/* The ones we know do NOT open here, with the measured reason. The table is small on purpose: as soon as one opens, it is
   removed from here. `mde_tiny` was tried on 24/11 and ONNX Runtime rejected it with "Got invalid dimensions for input:
   input" (it asks for an input size other than ours). */
static QString avisoConocido(const QString &nombre) {
  const QString n = nombre.toLower();
  if (n.startsWith("mde_tiny"))
    return QString::fromUtf8("aqui no abrio: pide otras dimensiones de entrada");
  if (n.contains("face_detection") || n.contains("yunet"))
    return QString::fromUtf8("no es de profundidad: es la cara para el rastreo");
  return QString();
}

/* Who made the network: the file's NAME is looked at, not the folder it is in. Samsung's are the ones that come with its
   converter (mde_*, Disp_*); all the rest is native (our .onnx or whichever). The folder says nothing: the USB and the home
   folder have both kinds. */
static QString deQuienEs(const QString &nombreArchivo) {
  return slotRed(nombreArchivo.toStdString()) == 1 ? QString::fromUtf8("Samsung replicate")
                                                   : QString::fromUtf8("Native");
}

static bool esNativa(const QString &ruta, const QStringList &carpetasNativas) {
  const QString dir = QFileInfo(ruta).absolutePath();
  for (const QString &c : carpetasNativas)
    if (QFileInfo(c).absoluteFilePath() == dir) return true;
  return false;
}

/* The folders we count as "our own". */
static QStringList carpetasNativas() {
  const char *home = std::getenv("HOME");
  const std::string h(home ? home : "/home");
  return QStringList()
         << QString::fromStdString(h + "/.local/share/odysseyvk/models")
         << QString::fromStdString(h + "/Documentos/LU agent/odysseyvk-linux/modelos");
}

/* The networks' paths, sorted and with the group marked, for the drop-down list. */
static QList<Red> redesDelDisco(const std::string &modeloEnUso) {
  const QStringList nativas = carpetasNativas();
  QStringList dirs = nativas;
  dirs << "/run/media/rodolfo/067ABD417ABD2DF5/AnalisisOdyssey/modelos";
  if (const char *e = entornoOdyssey("ODYSSEYVK_MODELOS"))
    for (const QString &d : QString(e).split(':', Qt::SkipEmptyParts)) dirs << d;
  if (!modeloEnUso.empty()) {
    const std::string r = modeloEnUso;
    const size_t b = r.find_last_of('/');
    if (b != std::string::npos) dirs << QString::fromStdString(r.substr(0, b));
  }
  QList<Red> salida;
  QStringList vistos;
  for (const QString &d : dirs) {
    QDir dir(d);
    if (!dir.exists()) continue;
    for (const QFileInfo &fi : dir.entryInfoList({"*.onnx"}, QDir::Files, QDir::Name)) {
      const QString ruta = fi.absoluteFilePath();
      if (vistos.contains(ruta)) continue;
      vistos << ruta;
      Red r{};
      r.ruta = ruta;
      r.nativa = esNativa(ruta, nativas);
      r.aviso = avisoConocido(fi.fileName());
      salida.push_back(r);
    }
  }
  std::sort(salida.begin(), salida.end(), [](const Red &a, const Red &b) {
    if (a.nativa != b.nativa) return a.nativa;      /* the native ones first */
    return a.ruta < b.ruta;
  });
  return salida;
}


/* What each number does, in one line, for the mouse's tooltip and for the notices. They are the same words commented in
   weave.h and in the README, summarised. */
static QString paraQueEs(const char *nombre) {
  const std::string k(nombre);
  if (k == "fase") return QString::fromUtf8("corre la trama de lado: con 0 cae donde la puso Samsung; se afina hasta que las franjas desaparecen");
  if (k == "paso") return QString::fromUtf8("ensancha o estrecha la rampa de fase escrita en el panel (1 es la nominal de la lente)");
  if (k == "filtro") return QString::fromUtf8("pendiente del filtro triangular entre vistas: 10 es el de siempre, 0 deja los bordes duros");
  if (k == "crosstalk") return QString::fromUtf8("crosstalk segun la posicion de la pupila (el estatico ya viene en la trama)");
  if (k == "conv") return QString::fromUtf8("convergencia: desplaza una vista sobre la otra, en puntos de panel");
  if (k == "rampa_x") return QString::fromUtf8("rampa extra en x: es la que arregla el paso de la rejilla contra la lente del panel");
  if (k == "rampa_y") return QString::fromUtf8("rampa extra en y: lo mismo, en vertical");
  if (k == "fondo") return QString::fromUtf8("cuanto se estira el relieve DETRAS del plano de apoyo (1 es como siempre)");
  if (k == "frente") return QString::fromUtf8("cuanto se estira el relieve DELANTE del plano de apoyo (1 es como siempre)");
  if (k == "empuje_fondo") return QString::fromUtf8("empuje fijo de la banda del fondo, en puntos de panel (0 es como siempre)");
  if (k == "empuje_frente") return QString::fromUtf8("empuje fijo de la banda del frente, en puntos de panel (0 es como siempre)");
  if (k == "planos") return QString::fromUtf8("0 deja el relieve continuo; 1 lo aplasta a dos laminas planas, como el Nintendo 3DS");
  if (k == "luces_vivas") return QString::fromUtf8("0 deja la imagen como es; 1 mezcla en los ultimos 180 puntos su color mas vivo, para que las luces de EdgeSync salgan mas vivas");
  if (k == "muestras") return QString::fromUtf8("niveles intermedios entre las dos laminas (0 deja rampa continua en el medio)");
  if (k == "temblor") return QString::fromUtf8("temblor del desplazamiento: 0,25 px es lo de siempre; con 0 los cantos pueden parpadear");
  if (k == "canto") return QString::fromUtf8("ancho del puente del canto, en puntos de panel");
  if (k == "fase_temblor") return QString::fromUtf8("temblor de la fase: hace que las franjas bailen un poco y se rompa el batido con la lente");
  if (k == "relieve") return QString::fromUtf8("3D Salida: cuanto relieve en total (50 es el de Samsung, el que no se sale de los topes por ojo)");
  if (k == "apoyo") return QString::fromUtf8("plano de apoyo: que profundidad se queda clavada en la pantalla (55 es como siempre)");
  return QString();
}

static QString numTexto(double v) {
  QString s = QString::number(v, 'g', 6);
  s.replace('.', ',');
  return s;
}

/* ---------------- the transparent balloon that follows the mouse over each bar ---------------- The slider does not say on
   screen which number is being touched: the box on the right updates when the viewer answers, half a second later. This
   balloon stands next to the cursor while dragging or hovering and tells the real value at that moment: which number it is,
   what it is worth, from what to what it moves, and what its default was if it has been changed. */
class Burbuja : public QObject {
 public:
  explicit Burbuja(QObject *parent = nullptr) : QObject(parent) {}
  void ponTexto(QObject *barra, std::function<QString()> texto) { textos_[barra] = std::move(texto); }
  void refrescar(QWidget *barra);   /* when the number changes by keyboard or by signal, not by mouse */
  bool eventFilter(QObject *obj, QEvent *ev) override;

 private:
  void mostrar(const QString &texto);
  void ocultar();
  QWidget *globo_ = nullptr;
  QLabel *nota_ = nullptr;
  std::map<QObject *, std::function<QString()>> textos_;
};

void Burbuja::mostrar(const QString &texto) {
  if (!globo_) {
    globo_ = new QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                                   Qt::WindowTransparentForInput);
    globo_->setAttribute(Qt::WA_TranslucentBackground);      /* the corners, really transparent */
    globo_->setAttribute(Qt::WA_ShowWithoutActivating);      /* it does not steal the window's focus */
    auto *caja = new QVBoxLayout(globo_);
    caja->setContentsMargins(0, 0, 0, 0);
    nota_ = new QLabel(globo_);
    nota_->setTextFormat(Qt::RichText);
    nota_->setStyleSheet(QStringLiteral(
        "QLabel { background: rgba(18,20,24,212); color: #f2f2f2; padding: 7px 9px;"
        " border: 1px solid rgba(255,255,255,70); border-radius: 7px; }"));
    caja->addWidget(nota_);
  }
  nota_->setText(texto);
  globo_->adjustSize();
  QPoint p = QCursor::pos();
  p.rx() += 16;
  p.ry() += 22;
  if (const QScreen *pantalla = QGuiApplication::primaryScreen()) {
    const QRect g = pantalla->availableGeometry();
    if (p.x() + globo_->width() > g.right()) p.rx() = p.x() - globo_->width() - 26;
    if (p.y() + globo_->height() > g.bottom()) p.ry() = p.y() - globo_->height() - 32;
  }
  globo_->move(p);
  if (!globo_->isVisible()) globo_->show();
}

/* A slider's change of number arrives as a signal, not as an event, and the filter above does not see it. This function is
   used by the valueChanged connections and only puts the balloon up if we are really over it (dragging) or if the bar has
   the keyboard: that way the balloon does not come out when the viewer moves the number from its state file. */
void Burbuja::refrescar(QWidget *barra) {
  const auto it = textos_.find(barra);
  if (it == textos_.end()) return;
  const QSlider *desl = qobject_cast<const QSlider *>(barra);
  if (!barra->hasFocus() && !(desl && desl->isSliderDown())) return;
  mostrar(it->second());
}

void Burbuja::ocultar() {
  if (globo_) globo_->hide();
}

bool Burbuja::eventFilter(QObject *obj, QEvent *ev) {
  const auto it = textos_.find(obj);
  if (it == textos_.end()) return QObject::eventFilter(obj, ev);
  switch (ev->type()) {
    case QEvent::Enter:
    case QEvent::MouseMove:
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::Wheel:
    case QEvent::KeyPress:
      mostrar(it->second());
      break;
    case QEvent::Leave: {
      QSlider *desl = qobject_cast<QSlider *>(obj);
      if (!desl || !desl->isSliderDown()) ocultar();   /* dragging outside the bar, the balloon goes on */
      break;
    }
    case QEvent::WindowDeactivate:
      ocultar();
      break;
    default:
      break;
  }
  return QObject::eventFilter(obj, ev);
}

/* ---------------- the window ---------------- */

struct Fila {
  const ajuste::Clave *clave = nullptr;
  QSlider *deslizador = nullptr;
  QDoubleSpinBox *caja = nullptr;
};

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  QApplication::setApplicationName("odysseyvk-ajustes");
  migrarDatosDeViejoNombre();   /* if the data are still in the old name's folder, we copy them */

  /* `--prueba` serves to check the window without a screen (over ssh, or with QT_QPA_PLATFORM=offscreen): it tells what it
     sees on the disk and in the viewer's files and exits without opening anything.
     `--vista` opens the window with the Previsualizacion checkbox already ticked (handy over ssh, and to test the camera's
     side without having to click anything on a screen). */
  bool arrancarConVista = false;
  for (int i = 1; i < argc; i++)
    if (std::strcmp(argv[i], "--vista") == 0) arrancarConVista = true;
  for (int i = 1; i < argc; i++) {
    if (std::strcmp(argv[i], "--prueba") != 0) continue;
    const std::map<std::string, std::string> est = ajuste::leerEstado();
    std::printf("fichero de orden : %s\n", ajuste::rutaAjuste().c_str());
    std::printf("fichero de estado: %s\n", ajuste::rutaEstado().c_str());
    if (est.empty()) {
      std::printf("estado: el visor no ha escrito nada, osea que no hay sesion 3D abierta\n");
    } else {
      std::printf("estado del visor (%d numeros y nombres)\n", (int)est.size());
      for (const auto &kv : est)
        std::printf("  %-16s %s\n", kv.first.c_str(), kv.second.c_str());
    }
    const QList<Red> redes = redesDelDisco(est.count("modelo") ? est.at("modelo") : std::string());
    std::printf("redes que tendria la lista de disponibles: %d (una sola lista, sin separaciones)\n",
                (int)redes.size());
    for (const Red &r : redes)
      std::printf("  %-34s %-17s %s\n", QFileInfo(r.ruta).fileName().toUtf8().constData(),
                  deQuienEs(QFileInfo(r.ruta).fileName()).toUtf8().constData(),
                  r.aviso.isEmpty() ? "" : r.aviso.toUtf8().constData());
    const std::map<std::string, std::string> hub = ajuste::leerEstadoHub();
    if (hub.empty())
      std::printf("vigilante: %s esta vacio, osea que no hay `odysseyvk serve` corriendo\n",
                  ajuste::rutaHub().c_str());
    else {
      std::printf("vigilante (%s)\n", ajuste::rutaHub().c_str());
      for (const auto &kv : hub) std::printf("  %-10s %s\n", kv.first.c_str(), kv.second.c_str());
    }
    const std::vector<Camera::Info> cams = Camera::listar();
    std::printf("camaras que ensenara la hoja de camara: %d\n", (int)cams.size());
    for (const Camera::Info &c : cams) {
      std::printf("  %-13s %-20s %-9s %-8s %d modo(s)", c.path.c_str(), c.nombre.c_str(),
                  c.usb.c_str(), c.esMonitor ? "estereo" : "aparte", (int)c.modos.size());
      if (!c.modos.empty())
        std::printf(" · mejor %dx%d %s @ %d", c.modos.front().width, c.modos.front().height,
                    c.modos.front().fourcc.c_str(), c.modos.front().fps);
      std::printf("  %s\n", c.ocupada ? "· la tiene otro proceso" : "");
    }
    {
      const QFileInfo fi(QString::fromStdString(ajuste::rutaCamaraVista()));
      std::printf("vista de la camara (%s): %s\n", ajuste::rutaCamaraVista().c_str(),
                  fi.exists() ? (fi.absoluteFilePath() + " " + QString::number(fi.size() / 1024) +
                                 " KB, hace " + QString::number(fi.lastModified().secsTo(QDateTime::currentDateTimeUtc())) +
                                 " s").toUtf8().constData()
                              : "todavia no la volco ningun visor");
      if (fi.exists()) {   /* decodes it like the camera sheet, to test it without a screen */
        QFile f(fi.absoluteFilePath());
        QImage cuadro;
        if (f.open(QIODevice::ReadOnly)) cuadro.loadFromData(f.readAll());
        std::printf("  decodificada por Qt: %s\n",
                    cuadro.isNull() ? "NO, el decodificador la rechazo"
                                    : (QString("%1x%2")
                                           .arg(cuadro.width()).arg(cuadro.height()).toUtf8().constData()));
      }
      const std::map<std::string, std::string> conf = ajuste::leerServeConf();
      for (const char *k : {"camara", "mono", "rastreo"}) {
        const auto it = conf.find(k);
        std::printf("  serve.conf %-8s %s\n", k, it == conf.end() ? "(sin poner)" : it->second.c_str());
      }
    }
    const auto fabrica = ajuste::valoresFabrica();
    std::printf("de fabrica (%d numeros, la tabla del programa corregida con %s):\n", (int)fabrica.size(),
                ajuste::rutaServeConf().c_str());
    for (const auto &kv : fabrica) std::printf("  %-16s %g\n", kv.first.c_str(), kv.second);
    const auto perfiles = ajuste::leerPerfiles();
    std::printf("guardados (%s): %d redes\n", ajuste::rutaPerfiles().c_str(), (int)perfiles.size());
    for (const auto &p : perfiles) {
      std::vector<std::string> nombres;
      const int fuera = ajuste::diferencias(p.second, fabrica, &nombres);
      std::printf("  %s — %d fuera de fabrica:", p.first.c_str(), fuera);
      for (const std::string &n : nombres) std::printf(" %s", n.c_str());
      std::printf("\n");
    }
    const std::vector<std::string> sel = ajuste::leerSeleccion();
    std::printf("seleccionadas (%s): %d\n", ajuste::rutaSeleccion().c_str(), (int)sel.size());
    for (const std::string &r : sel) std::printf("  %s\n", r.c_str());
    const std::vector<std::string> hist = ajuste::historial(5);
    std::printf("ultimos %d cambios apuntados en %s\n", (int)hist.size(), ajuste::rutaHistorial().c_str());
    for (const std::string &l : hist) std::printf("  %s\n", l.c_str());
    return 0;
  }

  QWidget ventana;
  ventana.setWindowTitle(QString::fromUtf8("Ajustes del visor 3D (proceso aparte)"));
  /* the window's icon: if `install.sh` was run, the theme's (hicolor) is the same as the desktop launcher's; otherwise, the
     png of the assets folder is looked for. Without this Qt puts its own. */
  {
    QIcon icono = QIcon::fromTheme(QString::fromUtf8("odysseyvk"));
    if (icono.isNull()) {
      const char *h = std::getenv("HOME");
      const std::string casa(h ? h : "/home");
      const QStringList sitios = QStringList()
                                 << QString::fromUtf8("/usr/share/icons/hicolor/256x256/apps/odysseyvk.png")
                                 << QString::fromUtf8("/usr/share/pixmaps/odysseyvk.png")
                                 << QString::fromStdString(casa + "/Documentos/LU agent/odysseyvk-linux/assets/icono-odysseyvk.png")
                                 << QString::fromStdString(casa + "/Documentos/LU agent/odyssey3d-linux/assets/icono-odysseyvk.png");
      for (const QString &s : sitios)
        if (QFileInfo(s).exists()) {
          icono = QIcon(s);
          break;
        }
    }
    if (!icono.isNull()) ventana.setWindowIcon(icono);
  }
  /* since v0.54 the window has sheets: the usual one (weave, networks, saved, log) and that of the camera that does the
     face tracking. Since v0.57 the first one is "General": the app's short part, the legacy mode and the whole camera go
     there. The usual sheet is called "Edicion avanzada" and is turned off whole while the viewer is in legacy mode. */
  auto *cajaVentana = new QVBoxLayout(&ventana);
  auto *pestanas = new QTabWidget(&ventana);
  auto *hojaGeneral = new QWidget(pestanas);
  auto *cajaGeneral = new QVBoxLayout(hojaGeneral);
  pestanas->addTab(hojaGeneral, QString::fromUtf8("General"));
  auto *hojaTrama = new QWidget(pestanas);
  auto *principal = new QVBoxLayout(hojaTrama);
  pestanas->addTab(hojaTrama, QString::fromUtf8("Edicion avanzada"));
  cajaVentana->addWidget(pestanas);

  /* ---- at the top: who we are talking to ---- */
  auto *estado = new QLabel(&ventana);
  estado->setTextInteractionFlags(Qt::TextSelectableByMouse);
  principal->addWidget(estado);

  /* ---- General sheet: the short state, the mode and the open session ---- */
  auto *tituloGeneral = new QLabel(hojaGeneral);
  tituloGeneral->setTextFormat(Qt::RichText);
  tituloGeneral->setTextInteractionFlags(Qt::TextSelectableByMouse);
  tituloGeneral->setWordWrap(true);
  tituloGeneral->setText(QString::fromUtf8(
      "<b>General</b><br>El visor pone la trama estereo encima del video y manda la lente y el escalador"
      " del monitor. Aqui esta lo que se usa siempre; los numeros finos de la trama y las redes de"
      " conversion estan en <b>Edicion avanzada</b>."));
  cajaGeneral->addWidget(tituloGeneral);
  auto *estadoGeneral = new QLabel(hojaGeneral);
  estadoGeneral->setTextInteractionFlags(Qt::TextSelectableByMouse);
  estadoGeneral->setWordWrap(true);
  cajaGeneral->addWidget(estadoGeneral);

  auto *grupoModo = new QGroupBox(QString::fromUtf8("Modo de la app"), hojaGeneral);
  auto *cajaModo = new QVBoxLayout(grupoModo);
  /* the mode's checkbox: the check box does not show HTML, so the letters are made bold with the font itself */
  auto *checkLegado = new QCheckBox(QString::fromUtf8("modo de legado"), grupoModo);
  {
    QFont fuenteModo = checkLegado->font();
    fuenteModo.setBold(true);
    checkLegado->setFont(fuenteModo);
  }
  cajaModo->addWidget(checkLegado);
  auto *notaModo = new QLabel(grupoModo);
  notaModo->setTextFormat(Qt::RichText);
  notaModo->setWordWrap(true);
  notaModo->setText(QString::fromUtf8(
      "Puesto: la trama va derecho, sin redes de conversion, y la pastilla solo lleva el interruptor"
      " ON/OFF con dos deslizadores (<b>3D Salida</b> y <b>Plano de apoyo</b>). El rastreo se saca de las"
      " dos vistas de la camara del monitor; si pierdes la cara de vista se sueltan la trama y la lente"
      " hasta que vuelves a mirarla. Quitado: el visor completo, con las redes y los numeros finos en la"
      " hoja <b>Edicion avanzada</b>, que mientras el legado esta puesto queda apagada."));
  cajaModo->addWidget(notaModo);
  auto *estadoModo = new QLabel(grupoModo);
  estadoModo->setTextFormat(Qt::RichText);
  estadoModo->setWordWrap(true);
  estadoModo->setTextInteractionFlags(Qt::TextSelectableByMouse);
  cajaModo->addWidget(estadoModo);
  auto *notaCambioModo = new QLabel(grupoModo);
  notaCambioModo->setWordWrap(true);
  cajaModo->addWidget(notaCambioModo);
  cajaGeneral->addWidget(grupoModo);

  auto *grupoSesion = new QGroupBox(QString::fromUtf8("La sesion abierta"), hojaGeneral);
  auto *cajaSesion = new QVBoxLayout(grupoSesion);
  auto *filaSesion = new QHBoxLayout();
  auto *boton3D = new QPushButton(QString::fromUtf8("3D"), grupoSesion);
  auto *botonCapa = new QPushButton(QString::fromUtf8("pastilla"), grupoSesion);
  filaSesion->addWidget(boton3D);
  filaSesion->addWidget(botonCapa);
  filaSesion->addStretch(1);
  cajaSesion->addLayout(filaSesion);
  auto *checkRastreo = new QCheckBox(QString::fromUtf8("Facetracking (la trama sigue la cabeza)"),
                                     grupoSesion);
  cajaSesion->addWidget(checkRastreo);
  auto *notaSesion = new QLabel(grupoSesion);
  notaSesion->setWordWrap(true);
  notaSesion->setTextInteractionFlags(Qt::TextSelectableByMouse);
  cajaSesion->addWidget(notaSesion);
  cajaGeneral->addWidget(grupoSesion);

  /* the mode is written in the usual setting (serve.conf) and, if there is an open viewer, the order is sent through the
     channel: it changes it live, without closing the session */
  QObject::connect(checkLegado, &QCheckBox::clicked, &ventana, [&]() {
    const bool querido = checkLegado->isChecked();
    std::string err;
    const bool escrito = ajuste::fijarEnServeConf("legado", querido ? "si" : "no", &err);
    const bool orden = ajuste::escribir(std::map<std::string, double>(), std::string(),
                                        {{"legado", std::string(querido ? "encender" : "apagar")}}, &err);
    notaCambioModo->setText(QString::fromUtf8(
        escrito ? "Ajuste escrito en %1%2"
                : "No se pudo escribir el ajuste: %2")
                .arg(QString::fromStdString(ajuste::rutaServeConf()))
                .arg(escrito ? (orden ? "; la orden ya va camino del visor abierto"
                                      : "; el visor abierto no la acepto")
                             : QString::fromStdString(err)));
  });

  /* the weave and the pill of the session in front: the same keys Ctrl+Shift+1 and Ctrl+Shift+F1 of the viewer, but from
     here, without having to focus its window */
  const auto ordenCanal = [](const char *clave, const char *valor, std::string *err) {
    return ajuste::escribir(std::map<std::string, double>(), std::string(),
                            {{std::string(clave), std::string(valor)}}, err);
  };
  QObject::connect(boton3D, &QPushButton::clicked, &ventana, [&]() {
    std::string err;
    notaSesion->setText(ordenCanal("3d", "alternar", &err)
                            ? QString::fromUtf8("Orden mandada al visor: la trama enciende o apaga.")
                            : QString::fromUtf8("No se pudo mandar la orden: %1")
                                  .arg(QString::fromStdString(err)));
  });
  QObject::connect(botonCapa, &QPushButton::clicked, &ventana, [&]() {
    std::string err;
    notaSesion->setText(ordenCanal("capa", "alternar", &err)
                            ? QString::fromUtf8("Orden mandada al visor: la pastilla aparece o se oculta.")
                            : QString::fromUtf8("No se pudo mandar la orden: %1")
                                  .arg(QString::fromStdString(err)));
  });

  /* the next session's face tracking: the watcher reads it when setting the session up, that is why it is not sent through
     the channel, it is written in the setting */
  QObject::connect(checkRastreo, &QCheckBox::clicked, &ventana, [&]() {
    std::string err;
    const bool ok = ajuste::fijarEnServeConf("rastreo", checkRastreo->isChecked() ? "si" : "no", &err);
    notaSesion->setText(ok ? QString::fromUtf8("Ajuste escrito: la proxima sesion abre con el rastreo %1.")
                                 .arg(checkRastreo->isChecked() ? "puesto" : "apagado")
                           : QString::fromUtf8("No se pudo escribir el ajuste: %1")
                                 .arg(QString::fromStdString(err)));
  });

  /* ---- defaults and set ones: where one starts from and which network we are talking to ---- */
  const std::map<std::string, double> fabrica = ajuste::valoresFabrica();
  std::string redPuesta;   /* the one the viewer has open right now (the state file says so) */
  QStringList extras;      /* the .onnx we chose by hand and that do not live in the folders we scan */

  /* ---- the networks: on the left the ones on the disk (stock), on the right the ones at hand to set, and next to them,
     independent,
         the saved ones ------------------------------
     Before, it was a single drop-down list: it did not let one see which networks there were without dropping it down, it
     did not keep the choice between starts, and it said nothing of what had been changed for each one. Now they are two
     lists side by side with arrows in the middle, and a third one of saved ones that fills itself with the networks whose
     numbers left the defaults. */
  auto *grupoRed = new QGroupBox(QString::fromUtf8("Redes de profundidad (2D a 3D): disponibles, seleccionadas y guardadas"), &ventana);
  auto *cajaRed = new QHBoxLayout(grupoRed);

  const auto cabecita = [](QWidget *p, const QString &rico) {
    auto *l = new QLabel(rico, p);
    l->setTextFormat(Qt::RichText);
    l->setWordWrap(true);
    return l;
  };

  auto *listaDispo = new QListWidget(grupoRed);
  listaDispo->setSelectionMode(QAbstractItemView::ExtendedSelection);
  listaDispo->setMinimumHeight(210);
  auto *listaSel = new QListWidget(grupoRed);
  listaSel->setMinimumHeight(210);
  auto *listaGuard = new QListWidget(grupoRed);
  listaGuard->setMinimumHeight(210);

  auto *colDispo = new QVBoxLayout;
  colDispo->addWidget(cabecita(grupoRed, QString::fromUtf8("<b>DISPONIBLES (stock)</b><br>los .onnx del disco: primero los nativos de la maquina, despues los demas")));
  colDispo->addWidget(listaDispo, 1);

  auto *anadir = new QPushButton(QString::fromUtf8("→   pasar"), grupoRed);
  auto *anadirTodas = new QPushButton(QString::fromUtf8("→→   todas"), grupoRed);
  auto *quitar = new QPushButton(QString::fromUtf8("←   quitar"), grupoRed);
  auto *vaciarSel = new QPushButton(QString::fromUtf8("←←   vaciar"), grupoRed);
  anadir->setToolTip(QString::fromUtf8("Pasa a la derecha las redes marcadas en la izquierda (puedes marcar varias con Ctrl o Mayus). Doble clic en la izquierda hace lo mismo."));
  anadirTodas->setToolTip(QString::fromUtf8("Pasa todas las disponibles."));
  quitar->setToolTip(QString::fromUtf8("Quita de la derecha la seleccionada. No borra el fichero: solo sale de la lista de trabajo."));
  vaciarSel->setToolTip(QString::fromUtf8("Deja la lista de la derecha vacia."));
  auto *colFlechas = new QVBoxLayout;
  colFlechas->addStretch(1);
  colFlechas->addWidget(anadir);
  colFlechas->addWidget(anadirTodas);
  colFlechas->addSpacing(10);
  colFlechas->addWidget(quitar);
  colFlechas->addWidget(vaciarSel);
  colFlechas->addStretch(1);

  auto *aplicarModelo = new QPushButton(QString::fromUtf8("Poner esta red en el visor"), grupoRed);
  auto *buscarModelo = new QPushButton(QString::fromUtf8("Otro archivo…"), grupoRed);
  aplicarModelo->setToolTip(QString::fromUtf8("Le pide al visor que cambie a la red seleccionada en la lista de la derecha, en marcha. Si la red no abre, el visor sigue con la que tenia y lo dice."));
  buscarModelo->setToolTip(QString::fromUtf8("Elegir un .onnx a mano: entra en la lista de la izquierda (como OTRO) y en la de la derecha."));
  auto *colSel = new QVBoxLayout;
  colSel->addWidget(cabecita(grupoRed, QString::fromUtf8("<b>SELECCIONADAS</b><br>las que tienes a mano para poner; la negrita es la puesta. Doble clic = ponerla")));
  colSel->addWidget(listaSel, 1);
  auto *filaPoner = new QHBoxLayout;
  filaPoner->addWidget(aplicarModelo);
  filaPoner->addWidget(buscarModelo);
  colSel->addLayout(filaPoner);

  auto *grupoGuard = new QGroupBox(QString::fromUtf8("Guardados (las redes que se modificaron)"), grupoRed);
  auto *colGuard = new QVBoxLayout(grupoGuard);
  colGuard->addWidget(cabecita(grupoGuard, QString::fromUtf8("Se llenan solos: en cuanto una red tiene numeros fuera de fabrica queda apuntada en <b>%1</b>").arg(QString::fromStdString(ajuste::rutaPerfiles()))));
  colGuard->addWidget(listaGuard, 1);
  auto *revertir = new QPushButton(QString::fromUtf8("Revertir los cambios de esta red"), grupoGuard);
  auto *guardarAhora = new QPushButton(QString::fromUtf8("Guardar lo de ahora para esta red"), grupoGuard);
  auto *exportar = new QPushButton(QString::fromUtf8("Exportar…"), grupoGuard);
  auto *eliminar = new QPushButton(QString::fromUtf8("Eliminar del listado"), grupoGuard);
  revertir->setToolTip(QString::fromUtf8(
      "Devuelve TODOS los numeros del visor a los de fabrica (los que trae el programa, corregidos con"
      " lo que dice serve.conf) y quita el guardado de esa red. Es lo contrario de afinar: si estabas"
      " probando una red y la dejaste rara, este boton la deja como venia."));
  guardarAhora->setToolTip(QString::fromUtf8(
      "Apunta los numeros que tienen los deslizadores ahora mismo para la red seleccionada a la derecha."
      " Con una sesion abierta no hace falta: los guardados se actualizan solos con lo que cuenta el visor."));
  exportar->setToolTip(QString::fromUtf8(
      "Escribe los numeros de esa red en un fichero que tu elijas, en el mismo formato que serve.conf:"
      " lo que se salio de fabrica suelto y lo demas comentado. Sirve para pasar el ajuste a otra maquina"
      " o a otra version, o para tenerlo a mano."));
  eliminar->setToolTip(QString::fromUtf8(
      "Quita el guardado de esa red del fichero de perfiles. No toca los numeros que tiene el visor"
      " puestos ahora: para eso esta Revertir."));
  auto *notaGuard = new QLabel(QString::fromUtf8("De fabrica: %1").arg(QString::fromStdString(ajuste::rutaServeConf())), grupoGuard);
  notaGuard->setWordWrap(true);
  auto *filaPar = new QHBoxLayout;
  filaPar->addWidget(exportar);
  filaPar->addWidget(eliminar);
  colGuard->addWidget(revertir);
  colGuard->addLayout(filaPar);
  colGuard->addWidget(guardarAhora);
  colGuard->addWidget(notaGuard);

  cajaRed->addLayout(colDispo, 6);
  cajaRed->addLayout(colFlechas);
  cajaRed->addLayout(colSel, 5);
  cajaRed->addWidget(grupoGuard, 6);
  principal->addWidget(grupoRed);

  /* ---------------- the three lists ---------------- */
  const auto rutasDeLista = [](QListWidget *l) {
    QStringList r;
    for (int i = 0; i < l->count(); ++i) {
      const QString x = l->item(i)->data(Qt::UserRole).toString();
      if (!x.isEmpty()) r << x;
    }
    return r;
  };
  const auto itemFijo = [](QListWidget *l, const QString &texto) {
    auto *it = new QListWidgetItem(texto, l);
    it->setFlags(Qt::NoItemFlags);   /* title or notice: it cannot be chosen */
  };
  /* the lists fill themselves twice per second, so when remaking them we give back the selection the user had (by path, not
     by row number: rows move) */
  const auto seleccionDe = [](QListWidget *l) {
    return l->currentItem() ? l->item(l->currentRow())->data(Qt::UserRole).toString() : QString();
  };
  const auto devolverSeleccion = [](QListWidget *l, const QString &ruta) {
    if (ruta.isEmpty()) return;
    for (int i = 0; i < l->count(); ++i)
      if (l->item(i)->data(Qt::UserRole).toString() == ruta) { l->setCurrentRow(i); return; }
  };
  const auto guardarListaSel = [&]() {
    std::vector<std::string> v;
    for (const QString &r : rutasDeLista(listaSel)) v.push_back(r.toStdString());
    std::string err;
    if (!ajuste::guardarSeleccion(v, &err))
      notaGuard->setText(QString::fromUtf8(("no se pudo guardar la lista de seleccionadas: " + err).c_str()));
  };
  const auto etiquetaRed = [&](const QString &ruta, bool puesta) {
    const QFileInfo fi(ruta);
    /* the name as it is, and behind it who made it: Native or Samsung replicate. Without separations or headings in the
       list: just a mark at the end of each row. */
    QString texto = fi.fileName() + "  (" + QString::number(fi.size() / 1024) + " KB)  ·  " +
                    deQuienEs(fi.fileName());
    const QString aviso = avisoConocido(fi.fileName());
    if (!aviso.isEmpty()) texto += "   —  " + aviso;
    if (!fi.exists()) texto += "   (ya no esta en el disco)";
    if (puesta) texto = "· PUESTA · " + texto;
    return texto;
  };
  const auto rellenarDispo = [&]() {
    const QStringList yaPuestas = rutasDeLista(listaSel);
    const QString previa = seleccionDe(listaDispo);
    listaDispo->clear();
    const QList<Red> redes = redesDelDisco(redPuesta);
    const auto poneRed = [&](const Red &r) {
      QString texto = etiquetaRed(r.ruta, !redPuesta.empty() && r.ruta.toStdString() == redPuesta);
      if (yaPuestas.contains(r.ruta)) texto = "(esta a la derecha) " + texto;
      auto *it = new QListWidgetItem(texto, listaDispo);
      it->setData(Qt::UserRole, r.ruta);
      it->setToolTip(r.ruta + (r.aviso.isEmpty() ? QString() : QString::fromUtf8("\n") + r.aviso));
    };
    /* a single list, without dividing into "the usual ones" and "the others": the only thing that matters of a network is
       whether it is Samsung's or native, and that is written in the row. */
    for (const Red &r : redes) poneRed(r);
    for (const QString &r : extras) {
      bool esta = false;
      for (const Red &d : redes)
        if (d.ruta == r) { esta = true; break; }
      if (!esta) poneRed(Red{r, false, QString::fromUtf8("elegida a mano")});
    }
    if (redes.isEmpty() && extras.isEmpty())
      itemFijo(listaDispo, QString::fromUtf8("(no hay .onnx en las carpetas de siempre)"));
    devolverSeleccion(listaDispo, previa);
  };
  const auto rellenarSel = [&]() {
    const QString previa = seleccionDe(listaSel);
    QStringList rutas;
    for (const std::string &r : ajuste::leerSeleccion()) rutas << QString::fromStdString(r);
    const QString puesta = QString::fromStdString(redPuesta);
    if (!puesta.isEmpty() && !rutas.contains(puesta)) rutas << puesta;
    listaSel->clear();
    for (const QString &r : rutas) {
      const bool esPuesta = !redPuesta.empty() && r.toStdString() == redPuesta;
      auto *it = new QListWidgetItem(etiquetaRed(r, esPuesta), listaSel);
      it->setData(Qt::UserRole, r);
      it->setToolTip(r);
      if (esPuesta) {
        QFont g = it->font();
        g.setBold(true);
        it->setFont(g);
      }
    }
    if (rutas.isEmpty()) itemFijo(listaSel, QString::fromUtf8("(nada seleccionado: pasa algo de la izquierda con la flecha)"));
    devolverSeleccion(listaSel, previa);
  };
  const auto rellenarGuard = [&]() {
    const QString previa = seleccionDe(listaGuard);
    const auto perfiles = ajuste::leerPerfiles();
    listaGuard->clear();
    for (const auto &p : perfiles) {
      std::vector<std::string> nombres;
      const int fuera = ajuste::diferencias(p.second, fabrica, &nombres);
      if (fuera <= 0) continue;
      QString que;
      int contados = 0;
      for (const std::string &n : nombres) {
        if (contados >= 6) {
          que += QString::fromUtf8(" …");
          break;
        }
        if (contados) que += ", ";
        que += QString::fromStdString(n);
        ++contados;
      }
      QString texto = QFileInfo(QString::fromStdString(p.first)).fileName() + "  —  " +
                      QString::number(fuera) + " fuera de fabrica: " + que;
      if (p.first == redPuesta) texto = "· PUESTA · " + texto;
      auto *it = new QListWidgetItem(texto, listaGuard);
      it->setData(Qt::UserRole, QString::fromStdString(p.first));
      it->setToolTip(QString::fromStdString(p.first));
    }
    if (listaGuard->count() == 0)
      itemFijo(listaGuard, QString::fromUtf8("(ninguna red tiene numeros fuera de fabrica: estas de fabrica)"));
  };
  const auto redElegida = [&]() -> QString {
    if (QListWidgetItem *it = listaSel->currentItem()) {
      const QString r = it->data(Qt::UserRole).toString();
      if (!r.isEmpty()) return r;
    }
    return QString::fromStdString(redPuesta);
  };
  const auto redGuardadaElegida = [&]() -> QString {
    if (QListWidgetItem *it = listaGuard->currentItem()) {
      const QString r = it->data(Qt::UserRole).toString();
      if (!r.isEmpty()) return r;
    }
    return QString::fromStdString(redPuesta);
  };

  /* ---- the overlay FORCED on the monitor's desktop ---- */
  auto *grupoEscritorio = new QGroupBox(QString::fromUtf8("Overlay en el escritorio del monitor (sin video)"), &ventana);
  auto *cajaEscritorio = new QHBoxLayout(grupoEscritorio);
  auto *botonEscritorio = new QPushButton(QString::fromUtf8("Poner el overlay en el escritorio"), grupoEscritorio);
  auto *notaEscritorio = new QLabel(QString::fromUtf8(""), grupoEscritorio);
  notaEscritorio->setWordWrap(true);
  botonEscritorio->setToolTip(QString::fromUtf8(
      "Un clic monta el visor sobre el escritorio: el panel pasa a 3D y se teje el patron de trama de"
      " siempre, sin ningun video detras. Sirve para ver y afinar la trama, las franjas y las rampas con"
      " el escritorio por delante, y para mirar el 3D sin abrir nada. Otro clic lo quita. No capturamos"
      " lo que hay en la pantalla: ahi estaria nuestra propia ventana y la trama se tejeria a si misma."
      " La orden va al vigilante (`odysseyvk serve`); deja el fichero de ajuste solo con ella, los numeros"
      " que estuvieran escritos se llevan (el visor ya los aplico)."));
  cajaEscritorio->addWidget(botonEscritorio);
  cajaEscritorio->addWidget(notaEscritorio, 1);
  principal->addWidget(grupoEscritorio);

  /* which session the watcher has open: `escritorio` (the one forced with this button), `video` or `ninguna`. The hub tells
     it in ~/.local/state/odysseyvk/hub, once per second. */
  QString sesionHub;
  QObject::connect(botonEscritorio, &QPushButton::clicked, &ventana, [&]() {
    const bool quiere = (sesionHub != "escritorio");
    std::string err;
    if (!ajuste::escribir({{"overlay", quiere ? 1.0 : 0.0}}, std::string(), &err)) {
      notaEscritorio->setText(QString::fromUtf8(("no se pudo enviar la orden: " + err).c_str()));
      return;
    }
    notaEscritorio->setText(quiere ? QString::fromUtf8("orden enviada: ponerlo (el panel pasa a 3D,"
                                                       " tarda un segundo)")
                                   : QString::fromUtf8("orden enviada: quitarlo"));
  });

  /* ---- the numbers: a slider and a box per number ---- */
  /* what we have written and the viewer has not yet confirmed (the balloon uses it to say "enviando") */
  std::map<std::string, double> pendiente;

  auto *grupoNum = new QGroupBox(QString::fromUtf8("Numeros de la trama y del conversor (el globo sigue al raton)"), &ventana);
  auto *forma = new QFormLayout(grupoNum);
  forma->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);

  /* The balloon that comes out next to the cursor. Each slider and each box lends it a function that builds the text with
     the value being touched AT THIS MOMENT (not the one the viewer confirmed half a second ago), the range, the step, what
     its default was and what that number is for. */
  auto *burb = new Burbuja(&ventana);
  const auto globo = [&](const ajuste::Clave &c, double valor) {
    QString t = "<b>" + QString::fromUtf8(c.etiqueta) + "</b>";
    t += "  <span style=\"color:#93a1af\">" + QString::fromLatin1(c.nombre) + "</span><br>";
    t += "<span style=\"font-size:14pt\"><b>" + numTexto(valor) + "</b></span>   de " + numTexto(c.minimo) +
         " a " + numTexto(c.maximo) + " · paso " + numTexto(c.paso);
    const auto f = fabrica.find(c.nombre);
    if (f != fabrica.end() && std::fabs(f->second - valor) > 1e-6)
      t += "<br><span style=\"color:#e8b44a\">de fabrica " + numTexto(f->second) + "</span>";
    const QString que = paraQueEs(c.nombre);
    if (!que.isEmpty()) t += "<br><span style=\"color:#c6ced6\">" + que + "</span>";
    if (pendiente.count(c.nombre)) t += "<br><span style=\"color:#7fc8a0\">enviando…</span>";
    return t;
  };

  std::vector<Fila> filas;
  for (const ajuste::Clave &c : ajuste::claves()) {
    auto *desl = new QSlider(Qt::Horizontal, grupoNum);
    desl->setRange(0, 1000);
    desl->setPageStep(50);
    auto *caja = new QDoubleSpinBox(grupoNum);
    caja->setRange(c.minimo, c.maximo);
    caja->setDecimals(c.entero ? 0 : (c.paso >= 0.01 ? 3 : 5));
    caja->setSingleStep(c.entero ? 1.0 : c.paso);
    auto *fila = new QHBoxLayout;
    fila->addWidget(desl, 1);
    fila->addWidget(caja, 0);
    forma->addRow(QString::fromUtf8(c.etiqueta), fila);
    filas.push_back(Fila{&c, desl, caja});
    /* the balloon, over the box too: one types there and it also has to be said which number it is. Careful: the POINTER to
       the key is captured (alive, it is in ajuste.cpp's static table), not the loop's variable, which dies at the end of
       the iteration. */
    const ajuste::Clave *p = &c;
    burb->ponTexto(desl, [&globo, p, desl]() { return globo(*p, delDeslizador(*p, desl->value())); });
    burb->ponTexto(caja, [&globo, p, caja]() { return globo(*p, caja->value()); });
    desl->installEventFilter(burb);
    caja->installEventFilter(burb);
    QObject::connect(desl, &QSlider::valueChanged, &ventana, [burb, desl]() { burb->refrescar(desl); });
    QObject::connect(caja, qOverload<double>(&QDoubleSpinBox::valueChanged), &ventana,
                     [burb, caja]() { burb->refrescar(caja); });
  }
  principal->addWidget(grupoNum);

  /* ---- what was last touched, as the viewer noted it ---- */
  auto *grupoLog = new QGroupBox(QString::fromUtf8("Lo ultimo que se cambio (preferencias.log)"), &ventana);
  auto *cajaLog = new QVBoxLayout(grupoLog);
  auto *log = new QPlainTextEdit(grupoLog);
  log->setReadOnly(true);
  log->setLineWrapMode(QPlainTextEdit::NoWrap);
  QFont mono("monospace");
  mono.setStyleHint(QFont::Monospace);
  log->setFont(mono);
  cajaLog->addWidget(log);
  principal->addWidget(grupoLog, 1);

  /* ================= the camera sheet (v0.54) ========================================= Which camera the face is being
     followed with, and what that camera is seeing. Two fixed names: `3D Studio` is the Odyssey's built-in one (USB
     04e8:20d7, "3D Stereo WebCam": two factory calibrated views, 1280x480 = two 640x480 views side by side) and `fallback`
     is any other webcam, which measures the distance by the width of the face. Turning the tracking on or off is not
     offered: if the camera opens, the camera rules.

     The view is sent by whoever has the camera open, and the monitor's camera cannot be open twice: its UVC control port
     gets stubborn if another process touches it. While there is a 3D session using the camera, the only one that opens it
     is the viewer. With the Previsualizacion checkbox ticked two things happen depending on who is in front:
       - if there is a 3D session and that session wants the camera, this window sends `vista = 1` to the viewer and the
         viewer saves a frame eight times per second instead of one every two;
       - if there is no session, or the session does not use the camera, this window starts `odysseyvk ctl vista` as a
         child: it opens the camera alone, without tracking, and releases it as soon as the viewer wants it.
     With the checkbox unticked nothing new arrives: the last frame there was stays on screen and the text next to it says
     how old it is. */
  /* since v0.57 the face tracking's camera no longer has its own sheet: it lives at the bottom of the General sheet, so the
     variable points to that same sheet and all the rest stays as it was */
  QWidget *hojaCamara = hojaGeneral;
  QVBoxLayout *cajaCamara = cajaGeneral;
  auto *tituloCamara = cabecita(hojaCamara, QString::fromUtf8(
      "<b>Camara del Facetracking</b><br>Facetracking = la trama sigue la cabeza. Con <b>3D Studio</b>"
      " (la camara estereo integrada del monitor, USB 04e8:20d7) la distancia sale de las dos vistas;"
      " con una webcam aparte (via <b>fallback</b>) sale del ancho de la cara. La hoja ensena cual se"
      " esta usando ahora y con cual se abrira la proxima sesion."));
  cajaCamara->addWidget(tituloCamara);

  auto *filaSelCam = new QHBoxLayout();
  filaSelCam->addWidget(new QLabel(QString::fromUtf8("Camaras en la maquina:"), hojaCamara));
  auto *comboCam = new QComboBox(hojaCamara);
  comboCam->setMinimumWidth(520);
  filaSelCam->addWidget(comboCam, 1);
  auto *refrescarCamaras = new QPushButton(QString::fromUtf8("Volver a mirar"), hojaCamara);
  filaSelCam->addWidget(refrescarCamaras);
  cajaCamara->addLayout(filaSelCam);

  auto *selloCamara = new QLabel(hojaCamara);
  selloCamara->setTextFormat(Qt::RichText);
  selloCamara->setTextInteractionFlags(Qt::TextSelectableByMouse);
  selloCamara->setWordWrap(true);
  cajaCamara->addWidget(selloCamara);

  /* the Previsualizacion checkbox (v0.58): ticked = the camera is seen here and STAYS seen live while it is ticked, whether
     or not there is an open 3D session. Who sends the frames depends on who has the camera: the viewer if its session is
     using it, `ctl vista` started by this window if nobody has it. It is a checkbox and not a button: one does not have to
     keep pressing anything to go on seeing it. */
  auto *filaCasilla = new QHBoxLayout();
  auto *casillaVista = new QCheckBox(QString::fromUtf8("Previsualizacion (la camara aqui, en vivo)"), hojaCamara);
  casillaVista->setToolTip(QString::fromUtf8(
      "Marcada: la camara se queda viendo en este recuadro, ocho cuadros por segundo.<br>"
      "Si hay una sesion 3D abierta y esa sesion usa la camara, los cuadros los manda el visor (no se"
      " abre la camara dos veces). Si no hay sesion, o la sesion no usa la camara, esta ventana abre la"
      " camara ella sola con <code>odysseyvk ctl vista</code> y la suelta en cuanto el visor la quiere.<br>"
      "Desmarcada: se apaga la fuente y en el recuadro queda el ultimo cuadro, con la nota de lo viejo"
      " que es."));
  filaCasilla->addWidget(casillaVista);
  auto *fuenteVista = new QLabel(hojaCamara);
  fuenteVista->setTextFormat(Qt::RichText);
  fuenteVista->setWordWrap(true);
  fuenteVista->setTextInteractionFlags(Qt::TextSelectableByMouse);
  fuenteVista->setText(QString::fromUtf8("<i>la casilla esta apagada: no llega nada nuevo</i>"));
  filaCasilla->addWidget(fuenteVista, 1);
  cajaCamara->addLayout(filaCasilla);

  auto *filaVista = new QHBoxLayout();
  auto *vistaCamara = new QLabel(hojaCamara);
  vistaCamara->setFrameShape(QFrame::StyledPanel);
  vistaCamara->setMinimumSize(660, 264);   /* 1280x480 over 2 = 640x240, with some air */
  vistaCamara->setAlignment(Qt::AlignCenter);
  vistaCamara->setText(QString::fromUtf8("(sin vista)"));
  filaVista->addWidget(vistaCamara, 3);
  auto *estadoCamara = new QLabel(hojaCamara);
  estadoCamara->setTextFormat(Qt::RichText);
  estadoCamara->setWordWrap(true);
  estadoCamara->setTextInteractionFlags(Qt::TextSelectableByMouse);
  filaVista->addWidget(estadoCamara, 2);
  cajaCamara->addLayout(filaVista);

  auto *filaVia = new QHBoxLayout();
  filaVia->addWidget(new QLabel(QString::fromUtf8("Como la lee el rastreo:"), hojaCamara));
  auto *comboVia = new QComboBox(hojaCamara);
  comboVia->addItem(QString::fromUtf8("auto (mirar que camara es)"), QString::fromUtf8("auto"));
  comboVia->addItem(QString::fromUtf8("por las dos vistas (estereo del monitor)"), QString::fromUtf8("no"));
  comboVia->addItem(QString::fromUtf8("por el ancho de la cara (mono)"), QString::fromUtf8("si"));
  filaVia->addWidget(comboVia);
  filaVia->addStretch(1);
  cajaCamara->addLayout(filaVia);

  auto *filaUsar = new QHBoxLayout();
  auto *usarCamara = new QPushButton(QString::fromUtf8("Usar esta camara en el rastreo"), hojaCamara);
  filaUsar->addWidget(usarCamara);
  filaUsar->addStretch(1);
  cajaCamara->addLayout(filaUsar);
  auto *notaCamara = new QLabel(hojaCamara);
  notaCamara->setWordWrap(true);
  notaCamara->setTextInteractionFlags(Qt::TextSelectableByMouse);
  cajaCamara->addWidget(notaCamara);
  cajaCamara->addStretch(1);

  /* the system's cameras, with their name and whether they are busy. They are looked at again seldom (every 4 s or on
     pressing the button): `describe` opens each node to read its name and modes, and the monitor's camera must not be
     opened twenty times per second. */
  std::vector<Camera::Info> camaras;
  std::string firmaCamaras;
  const auto mirarCamaras = [&]() {
    camaras = Camera::listar();
    std::string firma;
    for (const Camera::Info &c : camaras)
      firma += c.path + "|" + c.nombre + "|" + (c.ocupada ? "ocupada" : "libre") + ";";
    if (firma == firmaCamaras) return;
    firmaCamaras = firma;
    const QString previa = comboCam->currentData().toString();
    const std::map<std::string, std::string> conf = ajuste::leerServeConf();
    const auto itConf = conf.find("camara");
    const QString puesta = itConf == conf.end() ? QString() : QString::fromStdString(itConf->second);
    comboCam->blockSignals(true);
    comboCam->clear();
    if (camaras.empty()) {
      comboCam->addItem(QString::fromUtf8("(no aparece ninguna /dev/video)"), QString());
    }
    for (const Camera::Info &c : camaras) {
      QString modo;
      if (!c.modos.empty()) {
        char dim[48];
        std::snprintf(dim, sizeof dim, "%dx%d %s @ %d", c.modos.front().width, c.modos.front().height,
                      c.modos.front().fourcc.c_str(), c.modos.front().fps);
        modo = QString::fromUtf8(dim);
      }
      QString texto = QString::fromStdString(c.nombre.empty() ? c.path : c.nombre) + "  ·  " +
                      QString::fromStdString(c.path);
      texto += c.esMonitor ? QString::fromUtf8("  ·  3D Studio (estereo del monitor)")
                           : QString::fromUtf8("  ·  webcam aparte");
      if (!modo.isEmpty()) texto += "  ·  " + modo;
      if (c.ocupada) texto += QString::fromUtf8("  ·  LA TIENE ABIERTA OTRO PROCESO");
      comboCam->addItem(texto, QString::fromStdString(c.path));
    }
    /* the one chosen in serve.conf, if it still exists; otherwise, the one open now */
    QString marcar = puesta;
    if (marcar.isEmpty() || !std::any_of(camaras.begin(), camaras.end(),
                                         [&](const Camera::Info &c) { return c.path == marcar.toStdString(); }))
      marcar.clear();
    if (marcar.isEmpty())
      for (const Camera::Info &c : camaras)
        if (c.esMonitor) { marcar = QString::fromStdString(c.path); break; }
    for (int i = 0; i < comboCam->count(); ++i)
      if (comboCam->itemData(i).toString() == (marcar.isEmpty() ? previa : marcar)) { comboCam->setCurrentIndex(i); break; }
    comboCam->blockSignals(false);
  };
  mirarCamaras();

  /* ---------------- the Previsualizacion checkbox: who sends the frames ---------------- `camara.jpg` may be being written
     by the viewer (eight times per second if we send it `vista = 1`) or by the child `odysseyvk ctl vista` we start. There
     is a single rule: the monitor's camera cannot be open twice, so the child is only started when the viewer is not using
     it, and falls as soon as the viewer asks for it (the child looks at `estado` and leaves by itself, code 3). The ticked
     checkbox means "keep watching": if the child ends (we gave it 60 s) another one is started, and if the viewer takes the
     camera we pass the order to it. */
  QProcess *hijoVista = new QProcess(&ventana);   /* with the window as parent: it goes with it */
  bool vistaMarcada = false;      /* what the user asked for with the checkbox */
  bool vistaMandada = false;      /* the last `vista = ...` the viewer was told */
  bool soltandoHijo = false;      /* while we are closing it, its exit is not a failure */
  int fallosHijo = 0;             /* openings that failed: from the third on it is retried every ten seconds */
  bool sinPrograma = false;       /* if there is no `odysseyvk` at hand, there is nothing to retry */
  QDateTime ultimoLevantado;      /* so as not to start the child every moment */
  QDateTime ultimaVistaMandada;
  QString modoVista;              /* "visor" | "hijo" | "" : who is sending the frames now */
  QString notaVista;              /* the reason, for the text next to the box */

  /* the little program that opens the camera alone: it is looked for next to this window and then in the PATH (installed,
     it is in /usr/local/bin next to `odysseyvk-ajustes`) */
  const auto programaOdyssey = [&]() {
    const QString lado = QCoreApplication::applicationDirPath() + "/odysseyvk";
    if (QFileInfo(lado).isFile()) return lado;
    return QStandardPaths::findExecutable("odysseyvk");
  };

  /* closing the child without leaving the camera held: first a line is written to its input (the child looks at its input
     and leaves by itself, releasing the device properly) and otherwise, a termination signal */
  const auto soltarHijoVista = [&]() {
    if (hijoVista->state() == QProcess::NotRunning) return;
    soltandoHijo = true;
    hijoVista->write("\n");
    hijoVista->closeWriteChannel();
    if (!hijoVista->waitForFinished(1200)) {
      hijoVista->terminate();
      if (!hijoVista->waitForFinished(1200)) hijoVista->kill();
    }
    soltandoHijo = false;
  };

  const auto mandarVistaAlVisor = [&](bool rapida) {
    std::string err;
    std::map<std::string, std::string> ordenes;
    ordenes["vista"] = rapida ? "1" : "0";
    if (!ajuste::escribir(std::map<std::string, double>(), std::string(), ordenes, &err)) {
      notaVista = QString::fromUtf8(("no se pudo mandar la orden de vista al visor: " + err).c_str());
      return false;
    }
    vistaMandada = rapida;
    ultimaVistaMandada = QDateTime::currentDateTime();
    notaVista.clear();
    return true;
  };

  /* the box's painting: it is decoded only if the file changed. The last good image STAYS on screen if frames stop arriving
     afterwards (an old frame is better than an empty box): how old it is is said in the text next to it, not over the
     image. */
  long long cuadroTamano = -1;
  QDateTime cuadroHora;
  long long cuadroViejos = -1;
  const auto pintarVista = [&]() {
    const QFileInfo fi(QString::fromStdString(ajuste::rutaCamaraVista()));
    if (!fi.exists()) {
      cuadroTamano = -1;
      cuadroViejos = -1;
      vistaCamara->setText(QString::fromUtf8("(sin vista: no hay ningun cuadro guardado todavia)"));
      return;
    }
    const QDateTime hora = fi.lastModified();
    cuadroViejos = hora.secsTo(QDateTime::currentDateTimeUtc());
    if (cuadroTamano == (long long)fi.size() && cuadroHora == hora) return;   /* it is the same frame */
    cuadroHora = hora;
    cuadroTamano = (long long)fi.size();
    QFile f(fi.absoluteFilePath());
    QImage cuadro;
    if (f.open(QIODevice::ReadOnly) && cuadro.loadFromData(f.readAll())) {
      vistaCamara->setPixmap(QPixmap::fromImage(
          cuadro.scaled(vistaCamara->size(), Qt::KeepAspectRatio, Qt::FastTransformation)));
    } else {
      vistaCamara->setText(QString::fromUtf8("(el fichero de la vista no se pudo leer)"));
    }
  };

  /* putting things the way the checkbox wants. It is called on each refresh (two per second), which is when we know who is
     alive by how fresh `estado` comes. */
  const auto reconciliarVista = [&](const std::map<std::string, std::string> &est) {
    long long estadoViejo = 999;
    const QFileInfo fiEstado(QString::fromStdString(ajuste::rutaEstado()));
    if (fiEstado.exists()) estadoViejo = fiEstado.lastModified().secsTo(QDateTime::currentDateTimeUtc());
    const bool visorVivo = !est.empty() && estadoViejo <= 3;
    const QString pedida = est.count("camara_pedida") ? QString::fromStdString(est.at("camara_pedida"))
                                                      : QString();
    const bool visorQuiereCamara = visorVivo && pedida == "si";
    if (!vistaMarcada) {
      soltarHijoVista();
      if (vistaMandada) mandarVistaAlVisor(false);
      modoVista.clear();
      return;
    }
    if (visorQuiereCamara) {
      /* the camera is the viewer's: the child out and let it send the frames. If the viewer says its pace is not fast, the
         session has just started and it forgot the order: it is sent again, calmly, once per second at most. */
      soltarHijoVista();
      modoVista = "visor";
      const QString cadencia = est.count("camara_vista") ? QString::fromStdString(est.at("camara_vista"))
                                                         : QString();
      const qint64 desde = ultimaVistaMandada.isValid()
                               ? ultimaVistaMandada.msecsTo(QDateTime::currentDateTime()) : 999999;
      if (cadencia != "rapida" && desde > 1200 && !mandarVistaAlVisor(true)) modoVista.clear();
      return;
    }
    /* nobody else wants the camera: we open it. If the viewer was alive and we had asked it for fast frames, the order is
       taken off it. */
    if (vistaMandada) mandarVistaAlVisor(false);
    if (hijoVista->state() != QProcess::NotRunning) { modoVista = "hijo"; return; }
    const qint64 desdeIntento = ultimoLevantado.isValid()
                                    ? ultimoLevantado.msecsTo(QDateTime::currentDateTime()) : 999999;
    /* if the camera is stubborn it keeps being tried, but calmly: one attempt every second and a half while it is new, and
       then every ten seconds after three failures. Most of the time it is not even tried, because the camera list says
       whether another process has it. */
    if (sinPrograma || desdeIntento < (fallosHijo >= 3 ? 10000 : 1500)) return;
    const QString prog = programaOdyssey();
    if (prog.isEmpty()) {
      notaVista = QString::fromUtf8("no encuentro el programa `odysseyvk` (instalada, esta en"
                                    " /usr/local/bin junto a esta ventana): no se puede abrir la camara"
                                    " para la vista.");
      sinPrograma = true;
      return;
    }
    const QString dev = comboCam->currentData().toString();
    for (const Camera::Info &c : camaras) {
      if (!dev.isEmpty() && c.path != dev.toStdString()) continue;
      if (c.ocupada) {
        notaVista = QString::fromUtf8("la camara %1 la tiene abierta otro proceso: mientras este ocupada"
                                      " no se puede abrir para la vista.").arg(dev.isEmpty() ? QString::fromUtf8("(la que sea)") : dev);
        return;
      }
    }
    QStringList arg;
    arg << "ctl" << "vista" << "--fps" << "8" << "--segundos" << "60";
    if (!dev.isEmpty()) arg << "--dev" << dev;
    ultimoLevantado = QDateTime::currentDateTime();
    hijoVista->setProcessChannelMode(QProcess::MergedChannels);
    hijoVista->start(prog, arg);
    modoVista = "hijo";
  };

  QObject::connect(hijoVista, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), &ventana,
                   [&](int codigo, QProcess::ExitStatus) {
                     modoVista.clear();
                     if (soltandoHijo) return;   /* we close it: there is nothing to tell */
                     const bool agunto = ultimoLevantado.isValid() &&
                                         ultimoLevantado.msecsTo(QDateTime::currentDateTime()) > 3000;
                     if (agunto) fallosHijo = 0;
                     const QString salida = QString::fromUtf8(hijoVista->readAll()).trimmed();
                     if (codigo == 3) {
                       notaVista = QString::fromUtf8("la vista previa se hizo a un lado: la camara la"
                                                     " quiere el visor para su sesion 3D, y ahi los"
                                                     " cuadros los manda el.");
                     } else if (codigo != 0) {
                       ++fallosHijo;
                       notaVista = QString::fromUtf8("no se pudo abrir la camara para la vista (fallo %1)%2")
                                       .arg(fallosHijo)
                                       .arg(salida.isEmpty() ? QString() : (": " + salida.section('\n', -1)));
                       if (fallosHijo >= 3)
                         notaVista += QString::fromUtf8(" · se sigue intentando cada diez segundos");
                     } else {
                       notaVista = QString::fromUtf8("se acabo la apertura que teniamos (60 s): mientras la"
                                                     " casilla siga marcada se abre otra en un momento.");
                     }
                   });

  /* the whole sheet, twice per second, with what is in `estado` and in serve.conf */
  const auto refrescarCamara = [&](const std::map<std::string, std::string> &est,
                                   const std::map<std::string, std::string> &hub) {
    /* first each thing is put in its place according to the checkbox (child out if the viewer wants the camera, `vista = 1`
       order otherwise...), and then it is painted with whatever came out */
    reconciliarVista(est);
    const QString vivo = est.count("facetracking") ? QString::fromStdString(est.at("facetracking")) : QString();
    const QString ahora = est.count("camara") ? QString::fromStdString(est.at("camara")) : QString();
    const QString tipo = est.count("camara_tipo") ? QString::fromStdString(est.at("camara_tipo")) : QString();
    const QString cara = est.count("camara_cara") ? QString::fromStdString(est.at("camara_cara")) : QString();
    const QString nota = est.count("camara_nota") ? QString::fromStdString(est.at("camara_nota")) : QString();
    const std::map<std::string, std::string> conf = ajuste::leerServeConf();
    const auto dame = [&conf](const char *k) -> QString {
      const auto it = conf.find(k);
      return it == conf.end() ? QString() : QString::fromStdString(it->second);
    };
    const QString pedida = dame("camara");
    const QString rastreoPuesto = dame("rastreo");

    /* the stamp: Stereo (3D Studio) or Externa, at the top of the sheet */
    QString sello, color;
    if (vivo == "abierto") {
      if (tipo == "3D Studio") { sello = "FACETRACKING ACTIVO · Stereo (3D Studio, camara integrada del monitor)"; color = "#1f7a3d"; }
      else if (tipo == "externa") { sello = "FACETRACKING ACTIVO · Externa (webcam aparte, via fallback por el ancho de la cara)"; color = "#8a6a12"; }
      else { sello = "FACETRACKING ACTIVO · camara " + ahora; color = "#33507a"; }
    } else if (vivo.isEmpty()) {
      sello = "El visor no esta escribiendo su estado: no hay sesion 3D abierta";
      color = "#6a6a6a";
    } else {
      sello = "FACETRACKING PARADO: la camara no abrio (" + (nota.isEmpty() ? QString::fromUtf8("sin detalle") : nota) + ")";
      color = "#8a2a2a";
    }
    selloCamara->setText(QString::fromUtf8("<span style='background:%1;color:white;padding:4px 8px;'>"
                                           "<b>%2</b></span>").arg(color, sello.toHtmlEscaped()));

    /* which camera each one has: the one set now and the one requested for the next */
    QString detalle = QString::fromUtf8("<b>ahora</b> (lo que dice el visor): %1<br>").arg(
        ahora.isEmpty() ? QString::fromUtf8("-") : ahora.toHtmlEscaped());
    if (!tipo.isEmpty()) detalle += QString::fromUtf8("&nbsp;&nbsp;tipo: %1 · cara a la vista: %2<br>").arg(tipo, cara);
    if (!nota.isEmpty()) detalle += QString::fromUtf8("&nbsp;&nbsp;%1<br>").arg(nota.toHtmlEscaped());
    detalle += QString::fromUtf8("<br><b>para la proxima sesion</b> (%1):<br>").arg(
        QString::fromStdString(ajuste::rutaServeConf()).toHtmlEscaped());
    detalle += QString::fromUtf8("&nbsp;&nbsp;camara = %1<br>").arg(
        pedida.isEmpty() ? QString::fromUtf8("(sin poner: el visor elige la mejor)") : pedida.toHtmlEscaped());
    detalle += QString::fromUtf8("&nbsp;&nbsp;mono = %1 · rastreo = %2<br>").arg(
        dame("mono").isEmpty() ? QString::fromUtf8("auto") : dame("mono"),
        rastreoPuesto.isEmpty() ? QString::fromUtf8("(sin poner)") : rastreoPuesto);
    const auto itSesion = hub.find("sesion");
    if (itSesion != hub.end() && itSesion->second != "ninguna")
      detalle += QString::fromUtf8("<br>Hay sesion abierta (%1): cambiar la camara aqui vale para la"
                                   " proxima, la de ahora no se corta.").arg(
          QString::fromStdString(itSesion->second).toHtmlEscaped());
    /* the view in the box: it is painted before building the text, because the text tells what has just happened (whether
       something new arrives or the box's frame is already old) */
    pintarVista();
    QString fuente;
    if (modoVista == "visor")
      fuente = QString::fromUtf8("los cuadros los manda el visor, ocho veces por segundo");
    else if (modoVista == "hijo")
      fuente = QString::fromUtf8("la camara la abrio esta ventana con <code>odysseyvk ctl vista</code>");
    else if (vistaMarcada)
      fuente = QString::fromUtf8("la casilla esta marcada, pero ahora mismo no hay fuente de cuadros");
    else
      fuente = QString::fromUtf8("la casilla esta apagada: no llega nada nuevo");
    if (cuadroViejos > 10)
      fuente += QString::fromUtf8("<br><b>ojo: lo del recuadro es un cuadro de hace %1 s</b>").arg(cuadroViejos);
    if (!notaVista.isEmpty()) fuente += "<br>" + notaVista.toHtmlEscaped();
    fuenteVista->setText("<i>" + fuente + "</i>");
    detalle += QString::fromUtf8("<br><b>la vista</b>: %1<br>").arg(fuente);
    estadoCamara->setText(detalle);
    /* the way's combo follows what serve.conf says, unless the user is touching it */
    const QString viaConf = dame("mono");
    if (!comboVia->hasFocus()) {
      const QString wanting = viaConf.isEmpty() ? QString::fromUtf8("auto") : viaConf;
      for (int i = 0; i < comboVia->count(); ++i)
        if (comboVia->itemData(i).toString() == wanting) { comboVia->setCurrentIndex(i); break; }
    }
  };

  QObject::connect(refrescarCamaras, &QPushButton::clicked, &ventana, [&]() {
    firmaCamaras.clear();   /* the next pass forces the recount */
    mirarCamaras();
    notaCamara->setText(QString::fromUtf8("contadas de nuevo: %1 camaras en /dev/video*").arg(camaras.size()));
  });
  QObject::connect(usarCamara, &QPushButton::clicked, &ventana, [&]() {
    const QString ruta = comboCam->currentData().toString();
    if (ruta.isEmpty()) {
      notaCamara->setText(QString::fromUtf8("No hay ninguna camara marcada en la lista."));
      return;
    }
    std::string err;
    /* 1) it is written in serve.conf: the choice lives there and survives the service's restart there.
          The previous line stays in serve.conf.auterior. */
    if (!ajuste::fijarEnServeConf("camara", ruta.toStdString(), &err)) {
      notaCamara->setText(QString::fromUtf8(("no se pudo escribir serve.conf: " + err).c_str()));
      return;
    }
    const QString via = comboVia->currentData().toString();
    if (!via.isEmpty() && via != "auto" && !ajuste::fijarEnServeConf("mono", via.toStdString(), &err)) {
      notaCamara->setText(QString::fromUtf8(("serve.conf escrito a medias (mono): " + err).c_str()));
      return;
    }
    /* 2) and it is sent live through the usual channel, so that the watcher takes it without restarting.
          The session in progress goes on with the camera it already has open: it is not closed. */
    std::map<std::string, std::string> ordenes;
    ordenes["camara"] = ruta.toStdString();
    ordenes["mono"] = via.toStdString();
    if (!ajuste::escribir(std::map<std::string, double>(), std::string(), ordenes, &err)) {
      notaCamara->setText(QString::fromUtf8(("guardado en serve.conf pero no mandada la orden viva: " + err).c_str()));
      return;
    }
    notaCamara->setText(QString::fromUtf8("puesta %1 en serve.conf (lo de antes quedó en serve.conf.auterior)"
                                          " y mandada al vigilante: vale para la proxima sesion 3D, la de"
                                          " ahora sigue con su camara.").arg(ruta));
  });

  /* the Previsualizacion checkbox: ticked = keep seeing the camera here. It is a checkbox and not a button: it does not
     have to be pressed or pressed again, while it is ticked the source keeps itself on (the twice-per-second refresh
     revives it if it falls). */
  QObject::connect(casillaVista, &QCheckBox::toggled, &ventana, [&](bool on) {
    vistaMarcada = on;
    if (on) {
      fallosHijo = 0;
      ultimoLevantado = QDateTime();   /* the start does not wait for its second-and-a-half turn */
      notaVista.clear();
    } else {
      notaVista = QString::fromUtf8("casilla apagada: se cerro la fuente de cuadros y en el recuadro"
                                    " queda el ultimo que llego.");
    }
    /* it is done on the spot, without waiting for the refresh, so that the viewer goes back to its two-second pace as soon
       as it is unticked and the camera is free as soon as it is unticked without a session */
    reconciliarVista(ajuste::leerEstado());
    pintarVista();
  });

  /* if the chosen camera is changed with the view on, the view follows the chosen camera */
  QObject::connect(comboCam, qOverload<int>(&QComboBox::currentIndexChanged), &ventana, [&](int) {
    if (!vistaMarcada || modoVista != "hijo") return;
    soltarHijoVista();
    ultimoLevantado = QDateTime();
  });

  /* the box, eight times per second while the checkbox is ticked: the big refresh goes twice per second, which is short to
     follow the face on the camera. This only looks at the file; if it did not change since last time, it decodes nothing. */
  QTimer refrescoVista;
  refrescoVista.setInterval(120);
  QObject::connect(&refrescoVista, &QTimer::timeout, &ventana, [&]() {
    if (vistaMarcada) pintarVista();
  });
  refrescoVista.start();

  /* ---------------- writing to the channel, with some calm ---------------- A single slider sends twenty values per
     second; the viewer reads it once every tenth and preferencias.log would fill with lines. The changes are gathered for
     half a second. */
  QTimer junta;
  junta.setSingleShot(true);
  junta.setInterval(350);
  const auto mandarPendientes = [&pendiente, &aplicarModelo, &notaGuard]() {
    if (pendiente.empty()) return;
    std::string err;
    if (!ajuste::escribir(pendiente, std::string(), &err))
      notaGuard->setText(QString::fromUtf8(("no se pudo escribir el pedido: " + err).c_str()));
    pendiente.clear();
  };
  QObject::connect(&junta, &QTimer::timeout, &ventana, mandarPendientes);

  for (Fila &f : filas) {
    /* Careful with the captures: the loop ends and the signals fire afterwards, so each connection keeps the pointer to the
       slider and to the box, not the loop's variable. */
    const ajuste::Clave *c = f.clave;
    QSlider *desl = f.deslizador;
    QDoubleSpinBox *caja = f.caja;
    QObject::connect(desl, &QSlider::sliderReleased, &ventana, [&, c, desl, caja]() {
      pendiente[c->nombre] = delDeslizador(*c, desl->value());
      junta.start();
    });
    QObject::connect(caja, qOverload<double>(&QDoubleSpinBox::valueChanged), &ventana, [&, c, desl, caja]() {
      pendiente[c->nombre] = caja->value();
      desl->setValue(alDeslizador(*c, caja->value()));
      junta.start();
    });
  }

  /* ---------------- setting a network, and moving networks between the two lists ---------------- */
  const auto pedirRed = [&](const QString &ruta) {
    if (ruta.isEmpty()) {
      notaGuard->setText(QString::fromUtf8("No hay ninguna red marcada en la lista de la derecha."));
      return;
    }
    std::string err;
    if (!ajuste::escribir({}, std::string(ruta.toUtf8().constData()), &err)) {
      notaGuard->setText(QString::fromUtf8(("no se pudo enviar la red: " + err).c_str()));
      return;
    }
    notaGuard->setText(QString::fromUtf8("pedida %1 al visor: si esa red no abre aqui, el visor se queda con la que tenia y lo dice en preferencias.log.").arg(QFileInfo(ruta).fileName()));
  };
  const auto meterEnSel = [&](const QString &r) {
    if (r.isEmpty()) return;
    for (int i = 0; i < listaSel->count(); ++i)
      if (listaSel->item(i)->data(Qt::UserRole).toString() == r) return;
    auto *n = new QListWidgetItem(etiquetaRed(r, !redPuesta.empty() && r.toStdString() == redPuesta), listaSel);
    n->setData(Qt::UserRole, r);
    n->setToolTip(r);
  };
  QObject::connect(aplicarModelo, &QPushButton::clicked, &ventana, [&]() { pedirRed(redElegida()); });
  QObject::connect(listaSel, &QListWidget::itemDoubleClicked, &ventana, [&](QListWidgetItem *it) {
    if (!it) return;
    const QString r = it->data(Qt::UserRole).toString();
    if (!r.isEmpty()) pedirRed(r);
  });
  QObject::connect(listaDispo, &QListWidget::itemDoubleClicked, &ventana, [&](QListWidgetItem *) {
    anadir->click();   /* double click on the left = pass it to the right */
  });
  QObject::connect(anadir, &QPushButton::clicked, &ventana, [&]() {
    QList<QListWidgetItem *> marcadas = listaDispo->selectedItems();
    if (marcadas.isEmpty() && listaDispo->currentItem()) marcadas << listaDispo->currentItem();
    for (QListWidgetItem *it : marcadas) meterEnSel(it->data(Qt::UserRole).toString());
    guardarListaSel();
    rellenarSel();
    rellenarDispo();
  });
  QObject::connect(anadirTodas, &QPushButton::clicked, &ventana, [&]() {
    for (int i = 0; i < listaDispo->count(); ++i) meterEnSel(listaDispo->item(i)->data(Qt::UserRole).toString());
    guardarListaSel();
    rellenarSel();
    rellenarDispo();
  });
  QObject::connect(quitar, &QPushButton::clicked, &ventana, [&]() {
    QList<int> filasBorrar;
    for (QListWidgetItem *it : listaSel->selectedItems()) filasBorrar << listaSel->row(it);
    if (filasBorrar.isEmpty() && listaSel->currentItem()) filasBorrar << listaSel->row(listaSel->currentItem());
    std::sort(filasBorrar.begin(), filasBorrar.end(), std::greater<int>());
    for (int f : filasBorrar) delete listaSel->takeItem(f);
    guardarListaSel();
    rellenarSel();
    rellenarDispo();
  });
  QObject::connect(vaciarSel, &QPushButton::clicked, &ventana, [&]() {
    listaSel->clear();
    guardarListaSel();
    rellenarSel();
    rellenarDispo();
  });
  QObject::connect(buscarModelo, &QPushButton::clicked, &ventana, [&]() {
    const QString ruta = QFileDialog::getOpenFileName(&ventana, QString::fromUtf8("Red .onnx"),
                                                      QDir::homePath() + "/.local/share/odysseyvk/models",
                                                      "*.onnx");
    if (ruta.isEmpty()) return;
    const QString absoluta = QFileInfo(ruta).absoluteFilePath();
    /* the one we chose by hand goes to the left as OTHER (we do not know how it fits here) and to the right */
    if (!extras.contains(absoluta)) extras << absoluta;
    meterEnSel(absoluta);
    guardarListaSel();
    rellenarSel();
    rellenarDispo();
    pedirRed(absoluta);
  });

  /* ---------------- the saved ones: revert, save by hand, export, remove ---------------- */
  QObject::connect(revertir, &QPushButton::clicked, &ventana, [&]() {
    const QString ruta = redGuardadaElegida();
    if (ruta.isEmpty()) {
      notaGuard->setText(QString::fromUtf8("Marca primero una red en la lista de guardados (o abre una sesion 3D)."));
      return;
    }
    std::string err;
    if (!ajuste::escribir(fabrica, std::string(), &err)) {
      notaGuard->setText(QString::fromUtf8(("no se pudo mandar la reversal: " + err).c_str()));
      return;
    }
    ajuste::borrarPerfil(ruta.toStdString(), &err);
    pendiente.clear();
    notaGuard->setText(QString::fromUtf8(
        "Revertida %1: los %2 numeros vuelven a fabrica (%3). El visor los toma en cuanto lea el pedido;"
        " si esta cerrado, esperan a que se abra. Para recuperar lo que tu habias afinado a mano mira"
        " preferencias.log: ahi esta el antes y el despues de cada tecla.").arg(QFileInfo(ruta).fileName()).arg(fabrica.size()).arg(QString::fromStdString(ajuste::rutaServeConf())));
    rellenarGuard();
  });
  QObject::connect(guardarAhora, &QPushButton::clicked, &ventana, [&]() {
    const QString ruta = redElegida();
    if (ruta.isEmpty()) {
      notaGuard->setText(QString::fromUtf8("Marca primero una red en la lista de la derecha (o abre una sesion 3D)."));
      return;
    }
    std::map<std::string, double> valores;
    for (const Fila &f : filas) valores[f.clave->nombre] = f.caja->value();
    std::string err;
    if (!ajuste::guardarPerfil(ruta.toStdString(), valores, &err))
      notaGuard->setText(QString::fromUtf8(("no se pudo guardar: " + err).c_str()));
    else
      notaGuard->setText(QString::fromUtf8("guardados los %1 numeros de %2 en %3").arg(valores.size()).arg(QFileInfo(ruta).fileName()).arg(QString::fromStdString(ajuste::rutaPerfiles())));
    rellenarGuard();
  });
  QObject::connect(exportar, &QPushButton::clicked, &ventana, [&]() {
    const QString ruta = redGuardadaElegida();
    if (ruta.isEmpty()) {
      notaGuard->setText(QString::fromUtf8("Marca primero una red en la lista de guardados."));
      return;
    }
    /* what is saved for that network; if nothing is saved, what the sliders have now */
    std::map<std::string, double> valores;
    const auto perfiles = ajuste::leerPerfiles();
    const auto p = perfiles.find(ruta.toStdString());
    if (p != perfiles.end()) valores = p->second;
    for (const Fila &f : filas) valores[f.clave->nombre] = f.caja->value();
    if (valores.empty()) {
      notaGuard->setText(QString::fromUtf8("Esa red no tiene numeros guardados y el visor no esta contando ninguno."));
      return;
    }
    const QString carpeta = QFileInfo(QString::fromStdString(ajuste::rutaEstado())).absolutePath() + "/exportados";
    QDir().mkpath(carpeta);
    QString destino = QFileDialog::getSaveFileName(&ventana, QString::fromUtf8("Exportar los numeros de esta red"),
                                                   carpeta + "/" + QFileInfo(ruta).fileName() + ".ajuste", "*.ajuste");
    if (destino.isEmpty()) return;
    QFile archivo(destino);
    if (!archivo.open(QIODevice::WriteOnly | QIODevice::Text)) {
      notaGuard->setText(QString::fromUtf8("no se pudo escribir " + destino.toStdString()));
      return;
    }
    std::vector<std::string> fuera;
    ajuste::diferencias(valores, fabrica, &fuera);
    const std::set<std::string> fueraSet(fuera.begin(), fuera.end());
    QTextStream ts(&archivo);
    ts << "# numbers of the network " << ruta << "\n";
    ts << "# exported " << QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm") << " by the settings window\n";
    ts << "# what differs from the defaults goes plain; the rest goes commented out, so that the whole is seen\n";
    ts << "# to make it that network's base: paste these lines in "
         << QString::fromStdString(ajuste::rutaServeConf()) << "\n";
    ts << "# or send them live: odysseyvk ctl ajuste key value\n";
    ts << "modelo = " << ruta << "\n\n";
    for (const ajuste::Clave &c : ajuste::claves()) {
      const auto v = valores.find(c.nombre);
      if (v == valores.end()) continue;
      if (!fueraSet.count(c.nombre)) ts << "# ";
      ts << c.nombre << " = " << QString::number(v->second, 'g', 8) << "\n";
    }
    archivo.close();
    notaGuard->setText(QString::fromUtf8("exportado a %1 (%2 numeros fuera de fabrica)").arg(destino).arg(fuera.size()));
  });
  QObject::connect(eliminar, &QPushButton::clicked, &ventana, [&]() {
    const QString ruta = redGuardadaElegida();
    if (ruta.isEmpty()) {
      notaGuard->setText(QString::fromUtf8("Marca primero una red en la lista de guardados."));
      return;
    }
    std::string err;
    if (!ajuste::borrarPerfil(ruta.toStdString(), &err))
      notaGuard->setText(QString::fromUtf8(("no se pudo eliminar: " + err).c_str()));
    else
      notaGuard->setText(QString::fromUtf8("borrado el guardado de %1; los numeros que tiene el visor puestos no se tocaron").arg(QFileInfo(ruta).fileName()));
    rellenarGuard();
  });


  /* ---------------- reading the state, twice per second ---------------- */
  QTimer refresco;
  refresco.setInterval(500);
  std::string logVisto;
  std::string guardVisto;
  int conteoCamaras = 0;   /* the cameras are counted again every 4 s, not twice per second */
  QObject::connect(&refresco, &QTimer::timeout, &ventana, [&]() {
    const std::map<std::string, std::string> est = ajuste::leerEstado();
    const auto dato = [&est](const char *k) -> QString {
      const auto it = est.find(k);
      return it == est.end() ? QString() : QString::fromStdString(it->second);
    };

    /* what the watcher is doing: it is the only one that knows whether the desktop overlay is on, because the forced
       session is launched by it and not by us */
    const std::map<std::string, std::string> hub = ajuste::leerEstadoHub();
    const auto datoHub = [&hub](const char *k) -> QString {
      const auto it = hub.find(k);
      return it == hub.end() ? QString() : QString::fromStdString(it->second);
    };
    sesionHub = datoHub("sesion").toLower();
    /* the hub writes there once per second: if the file comes old, the service has gone and the content is a memory (it
       deletes it on stopping, but a cut does not) */
    long long hubViejo = 999;
    const QFileInfo fiHub(QString::fromStdString(ajuste::rutaHub()));
    if (fiHub.exists()) hubViejo = fiHub.lastModified().secsTo(QDateTime::currentDateTimeUtc());
    if (hub.empty() || hubViejo > 5) {
      botonEscritorio->setEnabled(false);
      notaEscritorio->setText(hub.empty()
          ? QString::fromUtf8("El vigilante (odysseyvk serve) no escribe en %1: no hay servicio corriendo "
                              "que pueda montar el overlay.").arg(QString::fromStdString(ajuste::rutaHub()))
          : QString::fromUtf8("El vigilante dejo de escribir hace %1 segundos: el servicio se fue, hay que "
                              "arrancarlo otra vez (`systemctl --user restart odysseyvk-serve`).").arg(hubViejo));
    } else {
      botonEscritorio->setEnabled(true);
      const bool puesto = (sesionHub == "escritorio");
      botonEscritorio->setText(puesto ? QString::fromUtf8("Quitar el overlay del escritorio")
                                      : QString::fromUtf8("Poner el overlay en el escritorio"));
      if (puesto)
        notaEscritorio->setText(QString::fromUtf8("PUESTO: el escritorio lleva la trama encima (%1, %2, red %3)."
                                                  " Tambien lo quita Tab o ESC sobre el visor.")
                                    .arg(datoHub("pantalla"), datoHub("modo"), datoHub("red")));
      else if (sesionHub == "video")
        notaEscritorio->setText(QString::fromUtf8(
            "Ahora hay una sesion de VIDEO abierta (%1): el boton espera a que se cierre para no pelearse con ella."
            ).arg(datoHub("ventana")));
      else
        notaEscritorio->setText(QString::fromUtf8("Quitado: la pantalla esta en 2D normal (%1, %2)."
                                                  ).arg(datoHub("pantalla"), datoHub("servicio")));
    }

    QString cab;
    if (est.empty()) {
      cab = QString::fromUtf8("El visor no esta escribiendo su estado: no hay sesion 3D abierta "
                              "(los cambios quedan esperando a que se abra).");
    } else {
      long long viejos = 999;
      const QFileInfo fi(QString::fromStdString(ajuste::rutaEstado()));
      if (fi.exists()) viejos = fi.lastModified().secsTo(QDateTime::currentDateTimeUtc());
      const char *vivo = viejos <= 3 ? "abierto y escribiendo" : "sin escribir hace poco (¿cerrado?)";
      cab = QString::fromUtf8("Visor ") + dato("visor") + " · " + vivo + " · " +
            QString::fromUtf8("trama ") + dato("trama") + " · " + QString::fromUtf8("conversor ") +
            dato("conversor") + "\n" + QString::fromUtf8("Red puesta: ") +
            (dato("modelo").isEmpty() ? QString::fromUtf8("(ninguna)") : dato("modelo")) + " en " +
            dato("tarjeta") + " · ultimo estado " + dato("hora");
      /* the viewer's numbers, but only if the user is not touching them in this window */
      for (const Fila &f : filas) {
        const auto it = est.find(f.clave->nombre);
        if (it == est.end()) continue;
        if (f.caja->hasFocus() || f.deslizador->isSliderDown()) continue;
        const double v = QString::fromStdString(it->second).toDouble();
        if (!qFuzzyCompare(v, f.caja->value())) {
          const bool bloqueada = f.caja->blockSignals(true);
          const bool bloqueada2 = f.deslizador->blockSignals(true);
          f.caja->setValue(v);
          f.deslizador->setValue(alDeslizador(*f.clave, v));
          f.caja->blockSignals(bloqueada);
          f.deslizador->blockSignals(bloqueada2);
        }
      }
      /* the network set and what is saved for it: the viewer is the one that tells the real numbers, so the note is made by
         itself (and erased by itself if the network goes back to its defaults) */
      const std::string modelo = dato("modelo").toStdString();
      if (viejos <= 3 && !modelo.empty()) {
        std::map<std::string, double> vivos;
        for (const Fila &f : filas) {
          const auto it = est.find(f.clave->nombre);
          if (it == est.end()) continue;
          vivos[f.clave->nombre] = QString::fromStdString(it->second).replace(',', '.').toDouble();
        }
        if (vivos.size() == filas.size()) {
          const bool cambioRed = (modelo != redPuesta);
          if (ajuste::diferencias(vivos, fabrica) > 0)
            ajuste::guardarPerfil(modelo, vivos, nullptr);
          else
            ajuste::borrarPerfil(modelo, nullptr);
          if (cambioRed) {
            redPuesta = modelo;
            rellenarSel();
            rellenarDispo();
          }
          /* the saved list is only remade if something really changed: otherwise, the user would lose the selection while
             tuning */
          std::string firma;
          for (const auto &p : ajuste::leerPerfiles()) {
            firma += p.first + "=";
            for (const auto &kv : p.second) firma += kv.first + ":" + std::to_string(kv.second) + ",";
            firma += ";";
          }
          if (firma != guardVisto) {
            guardVisto = firma;
            rellenarGuard();
          }
        }
      }
    }
    estado->setText(cab);
    estadoGeneral->setText(cab);

    /* ---- the General sheet: which mode is on and the session's buttons ---- The real mode is the open viewer's; if there
       is none, the written setting rules. With the legacy mode on, the "Edicion avanzada" sheet is turned off whole: there
       is nothing to touch there any more. */
    const std::map<std::string, std::string> conf = ajuste::leerServeConf();
    const auto confBool = [&conf](const char *k, bool porDefecto) {
      const auto it = conf.find(k);
      if (it == conf.end()) return porDefecto;
      const std::string v = it->second;
      return v == "si" || v == "on" || v == "1" || v == "encendido" || v == "puesto";
    };
    const bool legadoAjustado = confBool("legado", false);
    const bool legadoPuesto = dato("legado").isEmpty() ? legadoAjustado : dato("legado") == "si";
    const bool rastreoAjustado = confBool("rastreo", false);
    if (checkLegado->isChecked() != legadoAjustado) checkLegado->setChecked(legadoAjustado);
    if (checkRastreo->isChecked() != rastreoAjustado) checkRastreo->setChecked(rastreoAjustado);
    pestanas->setTabEnabled(1, !legadoPuesto);
    QString textoModo = QString::fromUtf8(
        legadoPuesto ? "El visor que esta abierto esta en <b>modo de legado</b>: la hoja"
                       " <b>Edicion avanzada</b> esta apagada y la pastilla lleva solo el interruptor,"
                       " <b>3D Salida</b> y <b>Plano de apoyo</b>."
                     : "El visor que esta abierto esta en <b>modo completo</b>, con las redes y los"
                       " numeros finos a la vista.");
    if (est.empty())
      textoModo = QString::fromUtf8(
          "No hay visor abierto: el modo guardado para la proxima sesion es <b>%1</b>.")
          .arg(legadoAjustado ? "modo de legado" : "modo completo");
    else if (legadoPuesto != legadoAjustado)
      textoModo += QString::fromUtf8("<br>Ojo: el visor abierto esta en <b>%1</b> y el ajuste para la"
                                     " proxima sesion dice <b>%2</b>.")
                       .arg(legadoPuesto ? "modo de legado" : "modo completo",
                            legadoAjustado ? "modo de legado" : "modo completo");
    estadoModo->setText(textoModo);
    const bool hayVisor = !est.empty();
    boton3D->setEnabled(hayVisor);
    botonCapa->setEnabled(hayVisor);
    boton3D->setText(dato("trama") == "activa" ? QString::fromUtf8("3D: apagar la trama")
                                               : QString::fromUtf8("3D: encender la trama"));
    botonCapa->setText(dato("capa") == "oculta" ? QString::fromUtf8("pastilla: mostrar")
                                                : QString::fromUtf8("pastilla: ocultar"));
    /* the camera sheet, with the state and the hub we already read on this pass */
    if (++conteoCamaras % 8 == 0) mirarCamaras();
    refrescarCamara(est, hub);
    /* the history, just in case: we only paint it again if it changed */
    std::string actual;
    for (const std::string &l : ajuste::historial(40)) actual += l + "\n";
    if (actual != logVisto) {
      logVisto = actual;
      log->setPlainText(QString::fromStdString(actual));
      log->verticalScrollBar()->setValue(log->verticalScrollBar()->maximum());
    }
  });
  refresco.start();

  /* on starting: the disk's networks on the left (NATIVE first, OTHERS after), on the right those we left selected last
     time (the `seleccion` file), and the saved ones. If the viewer has a network set that is not in the list, it goes in. */
  const std::map<std::string, std::string> arranque = ajuste::leerEstado();
  if (arranque.count("modelo")) redPuesta = arranque.at("modelo");
  rellenarDispo();
  rellenarSel();
  rellenarGuard();
  notaGuard->setText(QString::fromUtf8(
      "De fabrica: los valores del programa corregidos con %1.\nGuardados en %2 · la seleccion en %3.")
        .arg(QString::fromStdString(ajuste::rutaServeConf()), QString::fromStdString(ajuste::rutaPerfiles()),
             QString::fromStdString(ajuste::rutaSeleccion())));

  /* on closing the window, the camera is left free: if we had started `ctl vista` it is closed (and releases the device)
     and if we had asked the viewer for fast frames the request is taken off it. Without this there would be a live opening
     until the child got tired at 60 seconds. */
  QObject::connect(&app, &QCoreApplication::aboutToQuit, [&]() {
    soltarHijoVista();
    if (vistaMandada) mandarVistaAlVisor(false);
  });

  ventana.resize(1240, 900);
  /* `--vista`: ticking the checkbox on the spot is the same as if a hand had ticked it, and the checkbox's connection takes
     care of starting whatever is needed */
  if (arrancarConVista) casillaVista->setChecked(true);

  ventana.show();
  return app.exec();
}
