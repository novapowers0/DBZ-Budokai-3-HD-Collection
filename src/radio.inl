// Radio comparte con Héroe el visor HMV1, sin tocar su estado ni las fichas.
#include "pasarela.h"
#include <condition_variable>
#include <mutex>
#if defined(_WIN32)
#include <mmsystem.h>
#endif
REXCVAR_DEFINE_BOOL(dbz3_radio, false, "DBZ3/Mods", "Radio (BETA): reproductor de música en Dragon HUB")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DECLARE(bool, dbz3_window_focused);
namespace dbz3 { bool GameDimmed(); bool OverlayOpen(); }

namespace dbz3::radio {
namespace {
namespace V = dbz3::heroe_ui;
namespace S = dbz3::ingame::style;
namespace T = dbz3::i18n;
namespace F = dbz3::heroe_ui::v2;
namespace fs = std::filesystem;

// Margen para el pelo de Vegeta y las botas de Goku en los extremos de sus clips.
constexpr V::CamPreview kCam{"radio", 6.0f, 1.82f, .58f, .424f};
struct Escenario { const char* nombre; int entrada, registro; };
constexpr Escenario kEscenarios[] = {{"kaioshin", 54, 9}, {"namek", 60, 7}, {"torneo", 46, 0}};
struct Plaza {
  std::string nombre, clave;
  int id = -1;
};

std::atomic<bool> abierto{false};
std::atomic<uint16_t> mando{0};
std::atomic<bool> mando_pendiente{false};

bool Activa() {
#if defined(_WIN32)
  return REXCVAR_GET(dbz3_radio);
#else
  return false;  // Escuchar usa winmm, no exponer una radio muda en otras plataformas.
#endif
}
void Abrir() { if (Activa()) abierto = true; }
bool Abierta() { return abierto.load(); }

// Registro diferido hasta activar la opción. Una vez registrada, su visibilidad sigue al ajuste.
void Registrar() {
  static const bool registrada = hub::RegisterEntry(
      "radio", {"Radio (beta)", "Radio (beta)", "Radio (bêta)", "Radio (Beta)", "Radio (beta)"},
      {"Escucha la música de Budokai 3 HD con un luchador en el escenario.",
       "Listen to Budokai 3 HD music with a fighter on stage.",
       "Écoute la musique de Budokai 3 HD avec un combattant sur scène.",
       "Höre Budokai 3 HD-Musik mit einem Kämpfer auf der Bühne.",
       "Ascolta la musica di Budokai 3 HD con un luchador sul palco."}, &Abrir, &Abierta, &Activa);
  (void)registrada;
}

rex::input::InputSystem* Input() {
  auto* rt = rex::Runtime::instance();
  return rt ? static_cast<rex::input::InputSystem*>(rt->input_system()) : nullptr;
}

void PedirMando() {
  if (mando_pendiente.exchange(true)) return;
  launcher::DeferUi([] {
    uint16_t b = 0;
    if (auto* in = Input(); in && Abierta()) {
      rex::input::X_INPUT_STATE s{};
      if (in->GetStateForUI(0, &s) == 0) {
        b = uint16_t(s.gamepad.buttons);
        const auto x = int16_t(s.gamepad.thumb_lx);
        if (x > 16000) b |= V::kRight;
        if (x < -16000) b |= V::kLeft;
      }
    }
    mando = b;
    mando_pendiente = false;
  });
}

std::string Duracion(double s) {
  const int n = int(s);
  return std::to_string(n / 60) + ":" + (n % 60 < 10 ? "0" : "") + std::to_string(n % 60);
}
bool GananciaCero(const std::string& s) {
  const char* ini = s.c_str();
  char* fin = nullptr;
  return std::strtod(ini, &fin) == 0.0 && fin != ini && *fin == '\0';
}
const char* Postura(int clip) {
  switch (clip) {
    case 1: return T::T("Reposo", "Rest");
    case 2: return T::T("Escuchando B", "Listening B");
    case 3: return T::T("Reposo B", "Rest B");
    default: return T::T("Escuchando A", "Listening A");
  }
}

using Reloj = std::chrono::steady_clock;
struct Ritmo { double bpm = 0, fase_s = 0; Reloj::time_point inicio; };
struct LecturaRitmo { Ritmo valor; std::atomic<bool> lista = false; };

Ritmo Estimar(const std::vector<int16_t>& pcm, int hz) {
  // Envolvente de ataques por bloques de ~10 ms. Autocorrelación normalizada,
  // seguida de una rejilla de fase. Señal breve, plana o ambigua => tempo TOML.
  Ritmo r;
  if (hz < 8000 || pcm.size() / 2 / hz < 8) return r;
  const size_t paso = size_t(hz / 100), n = std::min(pcm.size() / 2 / paso, size_t(3400));
  const double ticks = double(hz) / paso;
  std::vector<double> e(n);
  double log_anterior = 0, lp[2]{};
  const double k = 1 - std::exp(-754.0 / hz);
  for (size_t j = 0; j < n; ++j) {
    double suma = 0, grave = 0;
    for (size_t i = 2*j*paso; i < 2*(j+1)*paso; i += 2) {
      for (int c = 0; c < 2; ++c) {
        const double s = pcm[i+c];
        lp[c] += k*(s-lp[c]);
        suma += s*s;
        grave += lp[c]*lp[c];
      }
    }
    const double v = std::log1p(std::sqrt((suma*.25 + grave*.75) / (2*paso)) / 250);
    e[j] = j ? std::max(0.0, v-log_anterior) : 0;
    log_anterior = v;
  }
  // Suavizar 50 ms de ataques para tolerar interpretación humana y percusión sincopada.
  const auto ataques = e;
  for (size_t j = 2; j+2 < n; ++j)
    e[j] = (ataques[j-2] + 2*ataques[j-1] + 3*ataques[j] + 2*ataques[j+1] + ataques[j+2])/9;
  double media = 0, energia = 0;
  for (double v : e) media += v;
  media /= n;
  for (double v : e) energia += (v-media)*(v-media);
  if (energia < .02) return r;
  auto corr = [&](int lag) {
    double ab = 0, aa = 0, bb = 0;
    for (size_t i = size_t(lag) + std::min(n/8, size_t(300)); i < n; ++i) {
      const double a = e[i]-media, b = e[i-lag]-media;
      ab += a*b; aa += a*a; bb += b*b;
    }
    return ab / std::sqrt(std::max(1e-12, aa*bb));
  };
  auto puntuacion = [&](int lag) { return corr(lag) + .27*corr(2*lag) - .08*corr(lag/2); };
  double mejor = .19;
  int periodo = 0;
  for (int lag = int(ticks * 60 / 180); lag <= int(ticks * 60 / 65); ++lag) {
    const double p = puntuacion(lag);
    if (p > mejor) mejor = p, periodo = lag;
  }
  if (!periodo) return r;
  const double a = puntuacion(periodo-1), c = puntuacion(periodo+1), d = 2*mejor-a-c;
  const double exacto = periodo + (d > 1e-6 ? std::clamp(.5*(c-a)/d, -.5, .5) : 0);
  r.bpm = 60*ticks/exacto;
  const double nod = exacto * (r.bpm > 120 ? 2 : 1);
  std::vector<double> fases(size_t(std::ceil(nod)), 0);
  for (size_t i = 10; i < n; ++i) {
    const int f = int(std::fmod(double(i), nod));
    for (int j = -2; j <= 2; ++j) fases[(f+j+int(fases.size())) % fases.size()] += (3-std::abs(j))*e[i];
  }
  r.fase_s = std::distance(fases.begin(), std::max_element(fases.begin(), fases.end())) / ticks;
  return r;
}

using Clave = V::Modelo3D::ClaveRadio;
using Mat = V::Modelo3D::MatRadio;
using Pose = std::vector<Clave>;
constexpr double kFundido = .5;
// La vista del HUB se caduca a los 200 ms sin cuadros del hilo del juego (tambien durante un tiron
// de carga); solo se cierra la Radio por eso si el HUB no vuelve en este margen amplio.
constexpr double kEsperaMenuPerdido = 20.0;

Clave Mezclar(const Clave& a, const Clave& b, float t) {
  Clave c;
  float dot = 0;
  for (int j = 0; j < 4; ++j) dot += a.q[j]*b.q[j];
  const float signo = dot < 0 ? -1.f : 1.f;
  float d = 0;
  for (int j = 0; j < 4; ++j) c.q[j] = std::lerp(a.q[j], signo*b.q[j], t), d += c.q[j]*c.q[j];
  const float inv = 1/std::sqrt(d);
  for (auto& x : c.q) x *= inv;
  for (int j = 0; j < 3; ++j) c.t[j] = std::lerp(a.t[j], b.t[j], t);
  return c;
}

Mat Matriz(const Clave& k) {
  const auto [x,y,z,w] = k.q;
  return {1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w), k.t[0],
          2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w), k.t[1],
          2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y), k.t[2]};
}

Mat Producto(const Mat& a, const Mat& b) {
  Mat m;
  for (int i = 0; i < 12; i += 4) {
    for (int j = 0; j < 4; ++j) m[i+j] = a[i]*b[j] + a[i+1]*b[j+4] + a[i+2]*b[j+8];
    m[i+3] += a[i+3];
  }
  return m;
}

struct Ciclo {
  int clip = 0;
  double origen = 0, bpm = 88;
  double Fase(double ahora) const {
    const double dur = clip == 1 ? 7.6 : clip == 3 ? 9.0 : 240 / (bpm > 120 ? bpm*.5 : bpm);
    const double f = (ahora-origen)/dur;
    return f-std::floor(f);
  }
};

void Muestrear(Pose& p, const V::Modelo3D& m, Ciclo ciclo, double ahora, double fase = -1) {
  const auto n = size_t(m.nhuesos), cuadros = size_t(m.radio.cuadros);
  const double f = (fase < 0 ? ciclo.Fase(ahora) : fase)*cuadros;
  const size_t i = std::min(size_t(f), cuadros-1), base = size_t(ciclo.clip)*cuadros;
  const auto* a = m.radio.claves.data() + (base+i)*n;
  const auto* b = m.radio.claves.data() + (base+(i+1)%cuadros)*n;
  p.resize(n);
  for (size_t j = 0; j < n; ++j) p[j] = Mezclar(a[j], b[j], float(f-i));
}

// Los números y la barra salen del mismo atlas que el marcador de combate.
bool Contador(ImDrawList* dl, const S::Area& q, float derecha, float y, const std::string& s) {
  const S::Pic hud = S::Img("cifras_hud");
  if (!hud) return false;
  constexpr float kX[10][2] = {{3, 30}, {46, 62}, {76, 104}, {112, 139}, {148, 175},
                                {2, 29}, {40, 67}, {77, 102}, {112, 140}, {148, 175}};
  for (auto it = s.rbegin(); it != s.rend(); ++it) {
    const int d = *it - '0';
    const float top = d < 5 ? 4 : 40;
    const ImVec4 src = *it == '/' ? ImVec4(124, 76, 139, 94) : ImVec4(kX[d][0], top, kX[d][1], top + 30);
    const float w = (src.z - src.x) * .75f;
    const float h = (src.w - src.y) * .75f;
    S::DrawPic(dl, hud, q.At(derecha - w, y - h), q.At(derecha, y), src, IM_COL32(255, 206, 100, 255));
    derecha -= w + 2;
  }
  return true;
}

void RotuloLuchador(ImDrawList* dl, const S::Area& q, float cx, float y, const Plaza& p) {
  const bool adulto = p.id == 4 && p.nombre == "Gohan (adulto)";
  const char* pieza = p.id == 0 && p.nombre == "Goku" ? "radio_goku" :
                      p.id == 7 && p.nombre == "Vegeta" ? "radio_vegeta" :
                      adulto || (p.id == 4 && p.nombre == "Gohan") ? "radio_gohan" : nullptr;
  if (pieza) if (const auto pic = S::Img(pieza)) {
    constexpr float h = 37, tam = 25;
    const float w = h * pic.w / pic.h;
    const std::string detalle = adulto ? T::T("(adulto)", "(adult)") : "";
    const float extra = adulto ? 8 + F::Ancho(tam, detalle) : 0;
    const float x = cx - (w + extra) * .5f;
    S::DrawPic(dl, pic, q.At(x, y - h*.5f), q.At(x + w, y + h*.5f), {}, IM_COL32(255, 227, 110, 255));
    if (adulto) F::Texto(dl, q, x + w + 8, y, tam, detalle, 0, 2);
    return;
  }
  F::Texto(dl, q, cx, y, 35, p.nombre.empty() ? "—" : p.nombre, 1, 2, false, false, 358);
}

// Los títulos largos se parten por palabras antes de reducir la letra o abreviar.
void TituloPista(ImDrawList* dl, const S::Area& q, float x, float y, float maxw, const std::string& nombre) {
  constexpr float tam = 35;
  float mejor = 0;
  size_t corte = std::string::npos;
  if (F::Ancho(tam, nombre) > maxw) {
    for (size_t i = nombre.find(' '); i != std::string::npos; i = nombre.find(' ', i + 1)) {
      const float w = std::max(F::Ancho(tam, nombre.substr(0, i)), F::Ancho(tam, nombre.substr(i + 1)));
      if (corte == std::string::npos || w < mejor) corte = i, mejor = w;
    }
  }
  if (corte == std::string::npos) F::Texto(dl, q, x, y, tam, nombre, 1, 0, false, false, maxw);
  else {
    F::Texto(dl, q, x, y - 21, tam, nombre.substr(0, corte), 1, 0, false, false, maxw);
    F::Texto(dl, q, x, y + 21, tam, nombre.substr(corte + 1), 1, 0, false, false, maxw);
  }
}

// Reproductor propio de la Radio: un solo dispositivo waveOut (WAVE_MAPPER) y un hilo por pista.
// El ADX lo decodifica la pasarela (OirMusicaPs2 con volumen 0 y observador: sigue registrando el
// RMS de VERIFICA y el pulso) y aqui se reproduce en bucle con volumen en caliente, sin reabrir al
// silenciar/activar; al parar, fallar o cerrar se sueltan cabeceras y asa (sin fugas ni bloqueos).
class BackendRadio {
 public:
  BackendRadio() = default;
  ~BackendRadio() { Cerrar(); }
  BackendRadio(const BackendRadio&) = delete;
  BackendRadio& operator=(const BackendRadio&) = delete;

  // La decodificacion vigente se identifica por token; una respuesta vieja se descarta.
  static std::atomic<uint32_t>& Token() {
    static std::atomic<uint32_t> t{0};
    return t;
  }
  void NuevaPista(uint32_t token) {
    Token().store(token, std::memory_order_release);
    std::lock_guard<std::mutex> lk(mu_);
    token_ = token;
    pcm_.reset();
    hz_ = 0;
  }
  void Entrega(uint32_t token, const std::vector<int16_t>& pcm, int hz) {
    if (token != Token().load(std::memory_order_acquire)) return;
    auto copia = std::make_shared<const std::vector<int16_t>>(pcm);
    std::lock_guard<std::mutex> lk(mu_);
    if (token != token_) return;
    pcm_ = std::move(copia);
    hz_ = hz;
    cv_.notify_all();
  }
  bool Abrir(int pista, float volumen) {
    (void)pista;
    Cerrar();   // defensivo: nunca dos hilos ni dos asas a la vez
    {
      std::lock_guard<std::mutex> lk(mu_);
      volumen_.store(Sano(volumen), std::memory_order_relaxed);
      parar_.store(false, std::memory_order_relaxed);
      fallo_ = false;
      activo_ = true;
      const uint32_t token = token_;
      try {
        hilo_ = std::thread([this, token] { Trabajar(token); });
      } catch (...) {
        activo_ = false;
        fallo_ = true;
        return false;
      }
    }
    return true;
  }
  void Volumen(float volumen) { volumen_.store(Sano(volumen), std::memory_order_relaxed); }
  void Cerrar() {
    {
      std::lock_guard<std::mutex> lk(mu_);
      parar_.store(true, std::memory_order_relaxed);
    }
    cv_.notify_all();
    if (hilo_.joinable()) hilo_.join();
    std::lock_guard<std::mutex> lk(mu_);
    parar_.store(false, std::memory_order_relaxed);
    activo_ = false;
    fallo_ = false;
  }
  bool Vivo() const {
    std::lock_guard<std::mutex> lk(mu_);
    return activo_ && !fallo_;
  }

 private:
  static float Sano(float v) { return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f; }

  void Trabajar(uint32_t token) {
#if defined(_WIN32)
    std::shared_ptr<const std::vector<int16_t>> pcm;
    int hz = 0;
    {
      std::unique_lock<std::mutex> lk(mu_);
      cv_.wait(lk, [&] { return parar_.load(std::memory_order_relaxed) || (token_ == token && pcm_ != nullptr); });
      if (parar_.load(std::memory_order_relaxed)) return;
      pcm = pcm_;
      hz = hz_;
    }
    const size_t total = pcm ? pcm->size() / 2 : 0;
    if (!pcm || hz <= 0 || total == 0) {
      std::lock_guard<std::mutex> lk(mu_);
      activo_ = false;
      fallo_ = true;
      return;
    }
    WAVEFORMATEX fmt{};
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = 2;
    fmt.nSamplesPerSec = DWORD(hz);
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = 4;
    fmt.nAvgBytesPerSec = DWORD(hz) * 4;
    HWAVEOUT wo = nullptr;
    if (waveOutOpen(&wo, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
      std::lock_guard<std::mutex> lk(mu_);
      activo_ = false;
      fallo_ = true;
      return;
    }
    constexpr size_t kBloques = 4, kCuadros = 1024;   // ~85 ms de cola a 48 kHz (winmm se ahoga con menos)
    struct Bloque {
      std::array<int16_t, kCuadros * 2> pcm{};
      WAVEHDR cab{};
      bool preparada = false, enviado = false;
    };
    std::array<Bloque, kBloques> bloques;
    size_t pos = 0;
    auto llenar = [&](Bloque& b) {
      const float v = volumen_.load(std::memory_order_relaxed);
      for (size_t i = 0; i < kCuadros; ++i) {
        const int l = (*pcm)[pos * 2], r = (*pcm)[pos * 2 + 1];
        b.pcm[i * 2] = int16_t(std::clamp(int(float(l) * v), -32768, 32767));
        b.pcm[i * 2 + 1] = int16_t(std::clamp(int(float(r) * v), -32768, 32767));
        if (++pos >= total) pos = 0;
      }
    };
    auto reciclar = [&](Bloque& b) -> bool {
      if (b.preparada) {
        waveOutUnprepareHeader(wo, &b.cab, sizeof(WAVEHDR));
        b.preparada = false;
      }
      b.cab = WAVEHDR{};
      llenar(b);
      b.cab.lpData = reinterpret_cast<LPSTR>(b.pcm.data());
      b.cab.dwBufferLength = DWORD(b.pcm.size() * sizeof(int16_t));
      if (waveOutPrepareHeader(wo, &b.cab, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) return false;
      b.preparada = true;
      if (waveOutWrite(wo, &b.cab, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) return false;
      b.enviado = true;
      return true;
    };
    bool error = false;
    for (auto& b : bloques) {
      if (parar_.load(std::memory_order_relaxed)) break;
      if (!reciclar(b)) { error = true; break; }
    }
    while (!error && !parar_.load(std::memory_order_relaxed)) {
      for (auto& b : bloques) {
        if (parar_.load(std::memory_order_relaxed)) break;
        if (b.enviado && (b.cab.dwFlags & WHDR_DONE) && !reciclar(b)) { error = true; break; }
      }
      if (!error && !parar_.load(std::memory_order_relaxed)) Sleep(8);
    }
    waveOutReset(wo);
    for (auto& b : bloques) if (b.preparada) waveOutUnprepareHeader(wo, &b.cab, sizeof(WAVEHDR));
    waveOutClose(wo);
    {
      std::lock_guard<std::mutex> lk(mu_);
      activo_ = false;
      if (error) fallo_ = true;
    }
#else
    (void)token;
    std::lock_guard<std::mutex> lk(mu_);
    activo_ = false;
    fallo_ = true;
#endif
  }

  mutable std::mutex mu_;
  std::condition_variable cv_;
  std::thread hilo_;
  std::shared_ptr<const std::vector<int16_t>> pcm_;
  int hz_ = 0;
  uint32_t token_ = 0;
  std::atomic<float> volumen_{0.0f};
  std::atomic<bool> parar_{false};
  bool activo_ = false, fallo_ = false;
};

struct Sesion {
  BackendRadio backend_;
  SalidaRadio<BackendRadio> salida_{backend_};
  uint32_t token_audio = 0;
  std::array<Plaza, 3> plazas;
  fs::path config, datos, fondo;
  const Escenario* escenario = &kEscenarios[0];
  std::string clave_fondo;
  V::Tira textura_fondo;
  std::string error, ganancia_menu;
  std::future<std::vector<musica::Pista>> catalogo;
  std::vector<musica::Pista> pistas;
  bool dentro = false, bloqueado = false, suelto = false, cargando = false, dibujado = false;
  uint16_t previo = 0;
  int personaje = 0, pista = 0, sonando = -1;
  float volumen = 0;
  double master_inicial = 0, sin_menu_desde = -1, auto_desde = 0, fundido_desde = -1;
  double tempo_defecto = 88;
  std::map<int, double> tempos_b3;
  std::map<std::string, double> tempos_propios;
  std::shared_ptr<LecturaRitmo> lectura;
  Ciclo ciclo, saliente;
  Pose pose, otra, interrumpida, paso_copa, paso_cruce;
  std::vector<Mat> mundo, piel;
  dbz3::ps2::Malla malla;

  void Configurar() {
    const auto base = V::Juego() / "mod center hd" / "cac" / "radio.toml";
    config = settings::UserDataRoot() / "radio.toml";
    std::error_code ec;
    if (!fs::is_regular_file(config, ec)) config = base;
    const bool eu = settings::Region() == "eu";
    datos = HostDataRoot() / (eu ? "eu" : "us");
    if (!fs::is_regular_file(datos / "data_cmn.afs", ec)) datos = HostDataRoot() / (eu ? "us" : "eu");
    if (!fs::is_regular_file(datos / "data_cmn.afs", ec)) {
      error = T::T("No se encuentra data_cmn.afs de Budokai 3 HD.", "Budokai 3 HD data_cmn.afs was not found.");
      return;
    }
    try {
      const auto bytes = fs::file_size(config);
      if (bytes > 65536) throw std::runtime_error("radio.toml > 64 KiB");
      std::ifstream f(config, std::ios::binary);
      const std::string texto((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
      const auto doc = toml::parse(texto);
      if (const auto nodo = doc["escenario"]; nodo) {
        const auto nombre = nodo.value_or(std::string{});
        const auto it = std::find_if(std::begin(kEscenarios), std::end(kEscenarios), [&](auto& e) { return e.nombre == nombre; });
        if (it != std::end(kEscenarios)) escenario = it;
        else REXLOG_WARN("dbz3 radio: escenario no válido en {}; se usa {}", V::Utf8(config), escenario->nombre);
      }
      auto bpm = [](const auto& nodo) {
        const double v = nodo.value_or(0.0);
        return std::isfinite(v) && v >= 50 && v <= 240 ? v : 0.0;
      };
      if (const double v = bpm(doc["tempo_defecto"]); v) tempo_defecto = v;
      if (const auto* tabla = doc["tempo_b3"].as_table()) for (const auto& [clave, nodo] : *tabla) {
        const auto id = std::string(clave.str());
        if (id.empty() || id.size() > 8 || id.find_first_not_of("0123456789") != std::string::npos) continue;
        if (const double v = bpm(nodo); v) tempos_b3.emplace(std::stoi(id), v);
      }
      if (const auto* tabla = doc["tempo_propio"].as_table()) for (const auto& [clave, nodo] : *tabla)
        if (const double v = bpm(nodo); v) tempos_propios.emplace(clave.str(), v);
      const auto* lista = doc["personaje"].as_array();
      if (!lista || lista->size() != plazas.size()) throw std::runtime_error("se necesitan tres plazas");
      // Si cambia el TOML, la fuente instalada o la versión del modelo no se sirve una malla antigua.
      const auto afs = datos / "data_cmn.afs";
      const std::string fuente = V::Utf8(afs) + "|" + std::to_string(fs::file_size(afs)) + "|" +
                                 std::to_string(static_cast<long long>(fs::last_write_time(afs).time_since_epoch().count()));
      for (size_t i = 0; i < plazas.size(); ++i) {
        const auto* fila = (*lista)[i].as_table();
        if (!fila) throw std::runtime_error("plaza sin tabla");
        const auto id = (*fila)["id"].value_or(int64_t{-1});
        const auto nombre = (*fila)["nombre"].value_or(std::string{});
        if (id < 0 || id >= 44 || nombre.empty() || nombre.size() > 96 || nombre.find_first_of("\r\n\t") != std::string::npos)
          throw std::runtime_error("nombre o ID inválido");
        std::ostringstream fila_serializada;
        fila_serializada << *fila;
        const auto huella = std::hash<std::string>{}(fila_serializada.str() + fuente);
        const char* version = id == 0 || id == 4 || id == 7 ? "radio_v8_" : "radio_v7_";
        plazas[i] = {nombre, version + std::to_string(huella), int(id)};
      }
      clave_fondo = "radio_esc_v1_" + std::to_string(escenario->entrada) + "_" + std::to_string(std::hash<std::string>{}(fuente));
      fondo = V::Vistas() / (clave_fondo + ".png");
      if (!fs::exists(fondo, ec)) {
        V::GenerarCon(clave_fondo, L"--us \"" + datos.wstring() + L"\" --entrada " + std::to_wstring(escenario->entrada) +
                                    L" --destino \"" + fondo.wstring() + L"\"", fondo, "radio_escenario.py");
      }
      REXLOG_INFO("dbz3 radio: escenario elegido={} entrada={} toml={}", escenario->nombre, escenario->entrada, V::Utf8(config));
    } catch (const std::exception& e) {
      error = T::T("No se pudo preparar la radio.", "The radio could not be set up.");
      REXLOG_WARN("dbz3 radio: {}: {}", V::Utf8(config), e.what());
    }
  }

  void Entrar(double ahora) {
    dentro = true;
    previo = 0;
    suelto = dibujado = false;
    sin_menu_desde = -1;
    personaje = pista = 0;
    sonando = -1;
    volumen = 0;
    salida_.Cerrar();   // por si una salida anterior no paso por Salir()
    tempo_defecto = 88;
    tempos_b3.clear();
    tempos_propios.clear();
    ciclo = {0, ahora, tempo_defecto};
    origen_pista = ahora;
    ResetPose(ahora);
    error.clear();
    escenario = &kEscenarios[0];
    clave_fondo.clear();
    fondo.clear();
    plazas = {};
    pistas.clear();
    cargando = true;
    Configurar();
    if (!catalogo.valid()) catalogo = std::async(std::launch::async, &musica::PistasRadio);
    ciclo.bpm = tempo_defecto;
    master_inicial = settings::MasterVolume();
    ganancia_menu = rex::cvar::GetFlagByName("audio_gain");
    rex::cvar::SetFlagByName("audio_gain", "0");
    REXLOG_INFO("dbz3 radio: abierta");
  }

  void Salir() {
    if (sonando >= 0) musica::Parar();   // cancela la decodificacion en vuelo y la musica de pasarela
    sonando = -1;
    ++token_audio;
    backend_.NuevaPista(token_audio);    // invalida respuestas viejas del decodificador
    salida_.Cerrar();                    // para y cierra el dispositivo (sin asas colgadas)
    lectura.reset();
    if (GananciaCero(rex::cvar::GetFlagByName("audio_gain"))) {
      const double master = settings::MasterVolume();
      rex::cvar::SetFlagByName("audio_gain", master == master_inicial ? ganancia_menu : std::to_string(master));
    }
    if (bloqueado) {
      if (auto* in = Input()) in->RemoveUIInputBlocker();
      bloqueado = false;
    }
    for (const auto& p : plazas) if (!p.clave.empty()) V::g_mallas.erase(p.clave);
    textura_fondo = {};
    dentro = false;
    abierto = false;  // el HUB toma el mando una vez restablecidos mezcla y bloqueo
    REXLOG_INFO("dbz3 radio: cerrada (vuelve al HUB)");
  }

  double TempoFijo() const {
    if (!pistas.empty()) {
      const auto& p = pistas[pista];
      if (p.fuente == "b3") {
        if (const auto it = tempos_b3.find(p.entrada); it != tempos_b3.end()) return it->second;
      } else if (const auto it = tempos_propios.find(p.nombre); it != tempos_propios.end()) return it->second;
    }
    return tempo_defecto;
  }

  void Audio(bool tapada, const V::Modelo3D* m, double ahora) {
    if (cargando && catalogo.valid() && catalogo.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
      try { pistas = catalogo.get(); }
      catch (const std::exception& e) { REXLOG_WARN("dbz3 radio: catálogo: {}", e.what()); }
      REXLOG_INFO("dbz3 radio: catálogo pistas={} propias={}", pistas.size(),
                  std::count_if(pistas.begin(), pistas.end(), [](const auto& p) { return p.fuente == "propia"; }));
      cargando = false;
      if (!pistas.empty()) LogPista();
    }
    const bool sin_foco = settings::MuteUnfocused() && !REXCVAR_GET(dbz3_window_focused);
    const float vol = settings::AudioMute() || sin_foco || tapada ? 0.0f : float(settings::MasterVolume()) * .8f;
    // El launcher puede cambiar la ganancia con Radio detrás. Conservar su nuevo valor para la vuelta.
    const std::string actual = rex::cvar::GetFlagByName("audio_gain");
    if (!GananciaCero(actual)) {
      ganancia_menu = actual;
      rex::cvar::SetFlagByName("audio_gain", "0");
    }
    const int destino = pistas.empty() ? -1 : pista;
    const uint32_t ahora_ms = uint32_t(std::max(0.0, ahora) * 1000.0);
    if (destino != sonando) {
      lectura.reset();
      if (destino < 0) {
        musica::Parar();
        ++token_audio;
        backend_.NuevaPista(token_audio);
        salida_.Actualizar(-1, 0.0f, ahora_ms);
      } else {
        const auto& p = pistas[destino];
        // La pista se decodifica una vez por la pasarela (OirMusicaPs2 con volumen 0 y observador:
        // sigue registrando VERIFICA y entregando el PCM para el pulso). El volumen, el silencio y
        // la reapertura los gobierna la salida propia (SalidaRadio/BackendRadio), no pasarela.
        const uint32_t token = ++token_audio;
        backend_.NuevaPista(token);
        lectura = std::make_shared<LecturaRitmo>();
        salida_.Actualizar(destino, vol, ahora_ms);
        BackendRadio* motor = &backend_;
        pasarela::OirMusicaPs2(p.juego, p.afs, p.entrada, 0.0f, 0,
          [l = lectura, token, motor](const std::vector<int16_t>& pcm, int hz) {
            if (token != BackendRadio::Token().load(std::memory_order_acquire)) return;
            l->valor = Estimar(pcm, hz);
            l->valor.inicio = Reloj::now();
            l->lista.store(true, std::memory_order_release);
            motor->Entrega(token, pcm, hz);
          });
      }
      sonando = destino;
    } else {
      // Misma pista: solo volumen en caliente / reintento de un dispositivo perdido (sin reabrir ni
      // reiniciar la pista por silenciar, cambiar de foco o tapar la ventana).
      salida_.Actualizar(destino, vol, ahora_ms);
    }
    volumen = vol;
    // No interrumpir el camino de la mano al aplicar el tempo leído de la pista nueva.
    if (!tapada && lectura && (fundido_desde < 0 || ahora-fundido_desde >= kFundido) &&
        lectura->lista.load(std::memory_order_acquire)) {
      const auto r = lectura->valor;
      lectura.reset();
      Ciclo proximo = ciclo;
      proximo.bpm = r.bpm > 0 ? r.bpm : TempoFijo();
      proximo.origen = ahora - std::chrono::duration<double>(Reloj::now()-r.inicio).count() + r.fase_s;
      if (ciclo.clip % 2 == 0) Fundir(m, proximo, ahora);
      else { ciclo.bpm = proximo.bpm; } // El reposo no cambia de fase al decodificar la pista.
      origen_pista = proximo.origen;
      REXLOG_INFO("dbz3 radio: pulso entrada={} bpm={:.2f} gesto={:.2f} origen={} fase={:.2f}s",
                  pistas[pista].entrada, proximo.bpm, proximo.bpm > 120 ? proximo.bpm*.5 : proximo.bpm,
                  r.bpm ? "pcm" : "toml", r.fase_s);
    }
  }

  void LogPista() const {
    const auto& p = pistas[pista];
    REXLOG_INFO("dbz3 radio: pista {}/{} fuente={} entrada={} título={}", pista + 1, pistas.size(), p.fuente, p.entrada, p.nombre);
  }

  V::Modelo3D* Modelo(double ahora) const {
    if (!error.empty()) return nullptr;
    const auto& clave = plazas[personaje].clave;
    if (auto* m = V::MallaClave(clave, ahora, .25, false)) return m;
    const auto fichero = V::Vistas() / (clave + ".malla");
    std::error_code ec;
    if (!V::Generando2(clave) && !fs::exists(fichero, ec))
      V::GenerarCon(clave, L"--us \"" + datos.wstring() + L"\" --config \"" + config.wstring() + L"\" --plaza " +
                        std::to_wstring(personaje) + L" --destino \"" + fichero.wstring() + L"\"", fichero, "radio_modelo.py");
    return nullptr;
  }

  double origen_pista = 0;
  int ultima_muestra = -1;

  void ResetPose(double ahora) {
    ciclo.clip = 0;
    ciclo.origen = origen_pista;
    pose.clear();
    interrumpida.clear();
    fundido_desde = -1;
    auto_desde = ahora;
    ultima_muestra = -1;
  }

  void Componer(const V::Modelo3D& m, double ahora, double fase = -1) {
    Muestrear(pose, m, ciclo, ahora, fase);
    if (fundido_desde < 0) return;
    const float t = float(std::clamp((ahora-fundido_desde)/kFundido, 0.0, 1.0));
    if (t >= 1) return;
    if (interrumpida.size() == pose.size()) otra = interrumpida;
    else Muestrear(otra, m, saliente, ahora);
    auto suave = [](float x) { return x*x*(3-2*x); };
    const bool copa = (saliente.clip == 2) != (ciclo.clip == 2);
    const bool cruce = ((saliente.clip == 1) != (ciclo.clip == 1)) &&
        m.radio.claves.size() == size_t(m.nhuesos) * m.radio.cuadros * 6;
    if (cruce) {
      auto paso = ciclo.clip == 1 ? ciclo : saliente;
      const auto fase_reposo = paso.Fase(ahora);
      paso.clip = 5;
      Muestrear(paso_cruce, m, paso, ahora, fase_reposo);
    }
    if (copa) {
      auto paso = ciclo.clip == 2 ? ciclo : saliente;
      paso.clip = 4;
      Muestrear(paso_copa, m, paso, ahora);
    }
    // Abrir los brazos antes de bajarlos o de llevar la mano hacia la copa.
    const Pose* camino[4] = {&otra};
    int n = 1;
    if (cruce && saliente.clip == 1) camino[n++] = &paso_cruce;
    if (copa) camino[n++] = &paso_copa;
    if (cruce && ciclo.clip == 1) camino[n++] = &paso_cruce;
    camino[n++] = &pose;
    const float tramo = t*(n-1);
    const int i = std::min(int(tramo), n-2);
    const auto peso = suave(tramo-i);
    const auto& a = *camino[i];
    const auto& b = *camino[i+1];
    for (size_t j = 0; j < pose.size(); ++j) pose[j] = Mezclar(a[j], b[j], peso);
  }

  void Fundir(const V::Modelo3D* m, Ciclo proximo, double ahora) {
    if (m && m->radio.cuadros && dibujado) {
      if (fundido_desde >= 0 && ahora-fundido_desde < kFundido) {
        Componer(*m, ahora);
        interrumpida = pose;
      } else interrumpida.clear();
      saliente = ciclo;
      fundido_desde = ahora;
    }
    ciclo = proximo;
  }

  void AvanzarPose(const V::Modelo3D* m, double ahora, const char* causa) {
    const int clip = (ciclo.clip + 1)%4;
    Fundir(m, {clip, clip % 2 == 0 ? origen_pista : ahora, ciclo.bpm}, ahora);
    REXLOG_INFO("dbz3 radio: postura id={} clip={} causa={} fundido=500ms inactivo={:.2f}s",
                plazas[personaje].id, clip, causa, ahora-auto_desde);
    auto_desde = ahora;
    ultima_muestra = -1;
  }

  const dbz3::ps2::Malla& Malla(const V::Modelo3D& m, double ahora) {
    if (!m.radio.cuadros) return m.malla;
    // Solo el arnés de fotos: mantener las claves extremas para que la captura no dependa de la latencia.
    static const std::string_view fotos = []() -> std::string_view {
      const auto* valor = std::getenv("DBZ3_TEST_RADIO_MUESTRAS");
      return std::getenv("DBZ3_TEST_RADIO") && valor ? valor : "";
    }();
    double fase = -1;
    const auto id = plazas[personaje].id;
    const bool extremos = fotos == "extremos" && ((id == 7 && ciclo.clip == 1) ||
                          ((id == 0 || id == 4) && ciclo.clip == 2));
    if ((extremos || fotos == "1") && dibujado && ahora >= auto_desde + 1.5) {
      const int muestra = int((ahora - auto_desde - 1.5) / 2.2);
      if (muestra < (extremos ? 6 : 3)) {
        constexpr double fases[4][3] = {{0., .375, .5}, {0., .25, .5}, {0., .375, .5}, {0., .25, .5}};
        constexpr double fases_extremos[] = {92./96, 0., 4./96, 44./96, .5, 52./96};
        fase = extremos ? fases_extremos[muestra] : fases[ciclo.clip][muestra];
        if (muestra != ultima_muestra) {
          REXLOG_INFO("dbz3 radio: muestra id={} clip={} foto={} fase={:.3f}", id, ciclo.clip, muestra + 1, fase);
          ultima_muestra = muestra;
        }
      }
    }
    Componer(m, ahora, fase);
    auto cara = ciclo;
    if (fundido_desde >= 0 && ahora-fundido_desde < kFundido*.5) cara = saliente;
    if (fundido_desde >= 0 && ahora-fundido_desde >= kFundido) fundido_desde = -1;
    mundo.resize(pose.size());
    piel.resize(pose.size());
    for (size_t i = 0; i < pose.size(); ++i) {
      const auto padre = m.radio.padres[i];
      const auto l = Matriz(pose[i]);
      mundo[i] = padre ? Producto(mundo[padre-1], l) : l;
      piel[i] = Producto(mundo[i], m.radio.inversas[i]);
    }
    const double fase_cara = fase >= 0 ? fase : cara.Fase(ahora);
    const bool cerrada = cara.clip == 0 && fase_cara >= .30 && fase_cara < .64;
    const auto a = m.radio.cara_abierta, c = m.radio.cara_cerrada;
    const auto matriz = [&](uint32_t b) { return piel[b].data(); };
    if (!c) return V::PosarMalla(m, malla, matriz);
    return cerrada ? V::PosarMalla(m, malla, matriz, a, c)
                   : V::PosarMalla(m, malla, matriz, c, m.malla.tris.size());
  }

  void Pintar(ImGuiIO& io, double ahora, const V::Modelo3D* m) {
    auto* dl = ImGui::GetForegroundDrawList();
    const auto a = S::GameArea(io), q = F::Lienzo(a);
    if (q.s <= 0) return;
    const auto g = S::GuestImage(io);
    const bool tenia_fondo = bool(textura_fondo.pic);
    const auto pic = fondo.empty() ? S::Pic{} : V::PicPng(textura_fondo, fondo, ahora, .35);
    if (pic) {
      // Cubrir sin deformar también al estirar la imagen del juego a otro aspecto.
      const float ratio = g.Size().x / std::max(1.0f, g.Size().y);
      const float w = std::min(pic.w, pic.h * ratio), h = std::min(pic.h, pic.w / std::max(.01f, ratio));
      S::DrawPic(dl, pic, g.p0, g.p1, ImVec4((pic.w - w)*.5f, (pic.h - h)*.5f, (pic.w + w)*.5f, (pic.h + h)*.5f));
      if (!tenia_fondo) REXLOG_INFO("dbz3 radio: escenario visible={} entrada={} geometría", escenario->nombre, escenario->entrada);
    } else {
      // Mientras arranca el visor, usar la panorámica del selector del mismo lugar (AFS, no un PNG incluido).
      if (const auto pan = V::PiezaEsc("heroe_pan_", escenario->registro)) {
        S::DrawPic(dl, pan, g.p0, g.p1, ImVec4(0, 112, pan.w, 124));
        S::DrawPic(dl, pan, g.p0, g.p1, ImVec4(0, 0, pan.w, pan.w * 9.0f / 16.0f));
      } else S::Backdrop(dl, a, "fondo_duelo");
    }
    S::Sides(dl, a);
    if (m) {
      // Sombra suave en el plano del suelo; sin foco ni pedestal artificial.
      for (int i = 0; i < 7; ++i)
        dl->AddEllipseFilled(q.At(475, 731), ImVec2((148 - 11*i)*q.s, (29 - 2*i)*q.s), IM_COL32(12, 24, 21, 17), 0, 52);
    }
    if (m && V::Pintar3D(dl, *m, q.At(53, 144), q.At(897, 795), 0,
                        &Malla(*m, ahora), &kCam, personaje == 0 ? -12.0f : 20.0f)) {
      if (!dibujado) {
        auto_desde = ahora;
        REXLOG_INFO("dbz3 radio: modelo visible id={} animaciones={} triángulos={}", plazas[personaje].id, m->radio.cuadros ? 4 : 0, m->malla.tris.size());
        dibujado = true;
      }
    } else {
      const auto& clave = plazas[personaje].clave;
      const bool fallo = !error.empty() || V::Fallida(clave) || m != nullptr;
      std::string msg = !error.empty() ? error : fallo ? V::AvisoModelo(clave) : T::T("Preparando el escenario…", "Preparing the stage…");
      if (msg.empty()) msg = T::T("No se pudo dibujar este modelo.", "This model could not be drawn.");
      F::Texto(dl, q, 475, 460, 28, msg, 1, 0, false, false, 742);
    }
    S::Banner(dl, q, "Radio");
    F::Texto(dl, q, 405, 112, 24, "BETA", 0, 2);
    constexpr float x0 = 972, x1 = 1538, cx = (x0 + x1) / 2;
    F::Panel(dl, q, x0, 291, x1, 664);
    const char* estado = pistas.empty() ? (cargando ? T::T("Buscando pistas…", "Finding tracks…") :
                                                       T::T("Sin pistas", "No tracks")) :
                         volumen > 0 ? T::T("En antena", "On air") : T::T("Silencio", "Muted");
    const auto nota = S::Img("radio_nota");
    if (nota) S::DrawPic(dl, nota, q.At(1006, 316), q.At(1006 + 37 * nota.w / nota.h, 353));
    F::Texto(dl, q, nota ? 1042 : 1006, 335, 24, estado, 0, 2);
    const auto* p = pistas.empty() ? nullptr : &pistas[pista];
    F::Franja(dl, q, 998, 365, 1512, 471, float(ahora));
    TituloPista(dl, q, cx, 418, 476, p ? p->nombre : "—");
    if (p) {
      const std::string fuente = p->fuente == "propia" ? T::T("Mi música", "My Music") : "Budokai 3 HD";
      F::Texto(dl, q, 1006, 504, 24, fuente + " · " + Duracion(p->segundos), 0, 0, false, false, 358);
      const std::string cuenta = std::to_string(pista + 1) + "/" + std::to_string(pistas.size());
      if (!Contador(dl, q, 1504, 516, cuenta)) F::Texto(dl, q, 1504, 504, 24, cuenta, 2, 2);
    }
    dl->AddLine(q.At(1006, 544), q.At(1504, 544), IM_COL32(255, 191, 91, 135), q.s);
    S::Arrows(dl, q.At(1040, 561), q.At(1470, 603), 32*q.s, float(ahora));
    RotuloLuchador(dl, q, cx, 584, plazas[personaje]);
    F::Texto(dl, q, cx, 629, 24, m ? Postura(ciclo.clip) : "—", 1, 0);
    S::Frame(dl, q.At(x0, 720), q.At(x1, 779), .58f*q.s);
    F::Texto(dl, q, cx, 749, 27, dbz3::escenarios::Nombre(escenario->registro), 1, 0, false, false, 502);
    F::BarraAyuda(dl, q, {{"PAD", T::T("Personaje", "Fighter")}, {"LB", T::T("Anterior", "Previous")},
                          {"RB", T::T("Siguiente", "Next")}, {"X", T::T("Postura", "Pose")}, {"B", T::T("Volver", "Back")}}, 1212, 853);
  }
};
}  // namespace

bool Dibujar(ImGuiIO& io) {
  static Sesion s;
  if (Activa()) Registrar();
  if (!Abierta()) return false;
  const double ahora = ImGui::GetTime();
  const auto vista_hub = hub::Snapshot();
  bool cerrar = !Activa() || !hub::RowActive();
  if (s.dentro) {
    if (vista_hub.menu) {
      // Cuadro fresco del hilo del juego: si el HUB ya no esta en su pantalla activa (3), cerrar.
      s.sin_menu_desde = -1;
      if (vista_hub.state != 3) cerrar = true;
    } else {
      // La vista del HUB tambien se caduca cuando el hilo del juego se atasca cargando un modelo
      // (tiron > 200 ms): no significa que el HUB se haya ido. Solo se cierra si no vuelve en mucho rato.
      if (s.sin_menu_desde < 0) s.sin_menu_desde = ahora;
      if (ahora - s.sin_menu_desde > kEsperaMenuPerdido) cerrar = true;
    }
  } else if (vista_hub.menu) {
    s.sin_menu_desde = -1;
  }
  if (cerrar) {
    if (s.dentro) s.Salir();
    else abierto = false;
    return false;
  }
  if (!s.dentro) s.Entrar(ahora);
  if (!s.bloqueado) if (auto* in = Input()) { in->AddUIInputBlocker(); s.bloqueado = true; }
  PedirMando();
  const bool tapada = GameDimmed() || OverlayOpen();
  const uint16_t b = mando.load();
  const uint16_t nuevo = uint16_t(b & ~s.previo);
  s.previo = b;
  if (!b) s.suelto = true;
  if (tapada) { s.auto_desde = ahora; s.Audio(true, nullptr, ahora); return false; }
  const bool puede = REXCVAR_GET(dbz3_window_focused) || rex::cvar::GetFlagByName("mnk_background_input") == "true";
  const uint16_t p = s.suelto && puede ? nuevo : 0;
  if ((p & V::kB) || (puede && ImGui::IsKeyPressed(ImGuiKey_Escape, false))) { s.Salir(); return true; }
  const int lado = int(bool(p & V::kRight)) - int(bool(p & V::kLeft));
  if (lado) {
    s.personaje = (s.personaje + lado + 3) % 3;
    s.ResetPose(ahora);
    s.dibujado = false;
    REXLOG_INFO("dbz3 radio: personaje plaza={} id={}", s.personaje + 1, s.plazas[s.personaje].id);
  }
  auto* m = s.Modelo(ahora);
  const int paso = int(bool(p & V::kRb)) - int(bool(p & V::kLb));
  if (paso && s.pistas.size() > 1) {
    const int n = int(s.pistas.size());
    s.pista = (s.pista + paso + n) % n;
    s.origen_pista = ahora;
    s.LogPista();
    s.AvanzarPose(m, ahora, "pista");
  } else if (p & V::kX) {
    s.AvanzarPose(m, ahora, "manual");
  } else if (p) s.auto_desde = ahora;
  else if (m && m->radio.cuadros && s.dibujado) {
    constexpr double kPermanencia[] = {26, 32, 29, 36};
    if (ahora-s.auto_desde >= kPermanencia[s.ciclo.clip]) s.AvanzarPose(m, ahora, "auto");
  }
  s.Audio(false, m, ahora);
  s.Pintar(io, ahora, m);
  return true;
}
}  // namespace dbz3::radio
