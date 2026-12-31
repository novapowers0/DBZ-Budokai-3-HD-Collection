// dbz3 - Modo Heroe: pantallas Create / Edit y Select Master al estilo Ultimate Tenkaichi (ver heroe_ui.h).
// Referencia: studies 7\10_heroe_rework_ut.md ("Referencia visual de UT": vista previa a la izquierda, lista a la
// derecha, Part 1-4 con Hue/Saturation/Brightness, Logo Mark, Scouter, botones Confirm/Back/Reset y la linea de ayuda;
// Select Master con retrato, "Training Completion %", modificadores y la regla del 60 %). Estilo: el de los menus de
// Budokai 3 (dbz3::ingame::style, marcos naranjas, letra turquesa), como el resto de pantallas del HUB.
#include "reloj_prueba.h"
#include "heroe_ui.h"
#include "heroe_tandas.h"
#include "heroe_cache.h"
#include "lim3_limits.h"
#include "radio.h"
#include "region.h"
#include "ingame/hub_panel.h"
#include "mods_opcionales.h"
#include <toml++/toml.hpp>

#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#else
#include <cstdlib>
using DWORD = unsigned long;   // Linux: Lanzar va por std::system
#endif

#include <imgui.h>
#include "registro_montaje.h"
#include <functional>
#include <string_view>

#include <rex/cvar.h>
#include <rex/input/input_system.h>   // HEROE-V05: gatillos LT/RT (girar) en el creador nuevo
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/ui/image_decode.h>
#include <rex/ui/immediate_drawer.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <cstdio>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "cac/cac.h"
#include "cac/vestuario.h"
#include "cac/modular20.h"
#include "cac/taller25.h"
#include "cac/encuadre_retrato.h"
#include "cac/profundidad_vista.h"
#include "cac/arcosiano_ui.h"
#include "cac/cac_creador_util.h"
#include "cac/razas_b3_ui.h"
#include "cac/piezas_raza_ui.h"
#include "escenarios.h"
#include "estado_diag.h"
#include "heroe_api.h"
#include "heroe_cac100.h"
#include "heroe_rutas.h"
#include "heroe_v2_casa.h"
#include "heroe_ui_v2.h"   // HEROE-V04: kit del aspecto nuevo (solo con dbz3_heroe_ui_nueva)
#include "heroe_creador_3d.h"   // H2-08: escena 3D nativa detras del creador (dbz3_heroe_creador_3d)
#include "heroe_escena3d.h"
namespace dbz3::vuelo_du::nativo::escena {   // heroe_escena_nativa.inl: la figura del menú, dibujada por el motor del juego
void PedirMenu(std::shared_ptr<const heroe_escena3d::NatEscena> e, std::shared_ptr<const std::vector<uint8_t>> amb, float dx, float dy, bool cabeza);
bool MenuVivo();
bool MenuListo();
}
namespace dbz3::heroe { bool NaveEnMapa(); }   // heroe.cpp (PM-37: nave de Freezer en el mapa de Namek)

namespace dbz3::modos { void AsegurarPanel(); }   // modos.cpp (HEROE-V05)
namespace dbz3::rpg { void PedirReinicio(); }   // rpg.cpp: dialogo Reiniciar ahora / Mas tarde
#include "launcher/i18n.h"
#include "launcher/launcher_state.h"
#include "launcher/settings.h"
#include "modos.h"
#include "ingame/native_ui.h"
#include "mods.h"
#include "ps2_modelo.h"   // ps2::Escena: el pintor 3D con ImGui de los modelos de IW/B2 (toon + borde)

namespace dbz3::heroe { dbz3::modos::Reglas Reglas(int estilo, int extra, int traje); }   // heroe.cpp (HEROE-TEC: Probar)

REXCVAR_DECLARE(uint32_t, user_language);
REXCVAR_DEFINE_BOOL(dbz3_heroe_pulido_hc, true, "DBZ3/Mods", "Hero Mode: optional layout closer to the approved mockups");
REXCVAR_DEFINE_BOOL(dbz3_heroe_creador_3d, true, "DBZ3/Mods",
                    "Hero creator: native 3D stage behind Create/Edit");
REXCVAR_DEFINE_BOOL(dbz3_heroe_premios_visibles, true, "DBZ3/Mods", "Hero: count unseen rewards in the Room and review them in Collection");
REXCVAR_DEFINE_BOOL(dbz3_heroe_tecnicas_directas, true, "DBZ3/Mods", "Hero: open Techniques from the Room and keep the selected capsule when the list refreshes");
REXCVAR_DEFINE_BOOL(dbz3_heroe_aviso_vista, true, "DBZ3/Mods", "Hero: fit the localized preview status inside the Room portrait");
REXCVAR_DEFINE_BOOL(dbz3_heroe_cartas_region, true, "DBZ3/Mods", "Hero: read technique cards from the active region and language");
REXCVAR_DEFINE_BOOL(dbz3_cac100_pantallas, true, "DBZ3/Mods", "Hero: local outfit gallery, color history and safe editing in the B3 creator");
static bool FichaUnica() { return REXCVAR_QUERY(bool, dbz3_heroe_ficha_unica); }
namespace dbz3::hub { void QueueSe(int); }

namespace dbz3::heroe_ui {
void VistaTecnicaPedir(int cap, const char* clave = nullptr);   // R23 HER-07 (al final del archivo)
namespace {
namespace S = dbz3::ingame::style;
namespace D = S::mode;
namespace H = dbz3::heroe;
namespace M = dbz3::modos;
namespace T = dbz3::i18n;
namespace C = dbz3::cac;
namespace fs = std::filesystem;

constexpr uint16_t kUp = 0x0001, kDown = 0x0002, kLeft = 0x0004, kRight = 0x0008, kLb = 0x0100, kRb = 0x0200,
                   kA = 0x1000, kB = 0x2000, kX = 0x4000, kY = 0x8000;

REXCVAR_DEFINE_BOOL(dbz3_lim3_vista_malla, false, "DBZ3/Mods",
                    "LIM3: admitir hasta 400000 triangulos en HMV1 (solo lectura)");
REXCVAR_DEFINE_BOOL(dbz3_lim3_vista_vertices, false, "DBZ3/Mods",
                    "LIM3: reservar de antemano hasta 480000 vertices de la figura 3D");

REXCVAR_DEFINE_BOOL(dbz3_lim_ani2, false, "DBZ3/Dev",
                    "R23 LIM: aceptar animaciones ANI2 en la vista previa del heroe");

// HER01 (1.5.7): boton Importar receta en el creador. Apagado de serie: se enciende en Avanzado (quick_settings).
REXCVAR_DEFINE_BOOL(dbz3_heroe_probar_aislada, false, "DBZ3/Mods",
                    "Hero v2: practice only the selected base attack, without automatic preview");

REXCVAR_DEFINE_BOOL(dbz3_heroe_importar, false, "DBZ3/Mods",
                    "Boton Importar en el creador del Heroe: rehace un personaje desde receta.toml (experimental)");
// HEROE-02 (11/11): tras exportar, la ayuda lista las tecnicas que no viajan (de otro estilo) con su duenyo. Encendido de serie (27/12): apagado sale el aviso en castellano con numeros.
REXCVAR_DEFINE_BOOL(dbz3_heroe_exportar_lista, true, "DBZ3/Mods",
                    "Exportar Heroe: lista las tecnicas de otro estilo que no viajan al personaje exportado (experimental)");
// HEROE-V04 (11/11): aspecto nuevo de las pantallas del Heroe (maquetas HEROE_VISUAL; kit heroe_ui_v2.h).
// Al desactivarlo se conserva el diseño anterior.
REXCVAR_DEFINE_BOOL(dbz3_heroe_ui_nueva, true, "DBZ3/Mods",
                    "Modo Heroe: aspecto nuevo de las pantallas (personaje grande, un panel, ayuda unica) (experimental)");
// Rediseno del Modo Heroe (DISENO.md de heroe_rediseno): Habitacion (maqueta 2) y Evolucion por raza (maqueta 4). Apagados de serie.
REXCVAR_DEFINE_BOOL(dbz3_heroe_habitacion, true, "DBZ3/Mods",
                    "Modo Heroe: pantalla Habitacion (casa del heroe: aspecto, evolucion, maestros, tecnicas y ficha) (experimental)");
REXCVAR_DEFINE_BOOL(dbz3_heroe_evolucion, true, "DBZ3/Mods",
                    "Modo Heroe: Evolucion por raza (arbol de formas segun el camino elegido) (experimental)");
// CAC-15 (R23): via «Libre» del creador: 4 filas «Capa 1-4» tras Accesorio (parte entera de un luchador nativo, sobre el cuerpo).
REXCVAR_DEFINE_BOOL(dbz3_heroe_capas, true, "DBZ3/Mods",
                    "Creador del Heroe: filas Capa 1-4 (pelo, torso, armadura o accesorios enteros de otro luchador sobre el cuerpo) (experimental)");
// CACPIEZAS: piezas de raza (Namek/Freezer/Majin) tras el conjunto nativo. ON desde el 29/11: hojas aprobadas (coordinador,
// decision delegada) y creador + combate PASS en las tres razas.
REXCVAR_DEFINE_BOOL(dbz3_cac_piezas_raza, true, "DBZ3/Mods",
                    "Creador del Heroe: piezas de raza para Namekiano, raza de Freezer y Majin (turbantes, capas, hombreras, crestas, cuernos, cola, chaleco...)");
REXCVAR_DEFINE_BOOL(dbz3_cac_montaje_rapido, true, "DBZ3/Mods", "CaC: optional faster texture palette generation (preview cache always enabled)");
REXCVAR_DEFINE_BOOL(dbz3_cac_profundidad, true, "DBZ3/Mods", "CaC: resolve overlapping faces per pixel in the neutral editor pose");
REXCVAR_DEFINE_BOOL(dbz3_cac_profundidad_anim, true, "DBZ3/Mods", "CaC: resolve overlapping faces per pixel in animated previews too");
REXCVAR_DEFINE_BOOL(dbz3_cac_tope_real13, true, "DBZ3/Mods", "CaC: verify the combat mesh limit before confirming part edits");
REXCVAR_DEFINE_BOOL(dbz3_cac13_reusar_tope, true, "DBZ3/Mods", "CAC-13: reuse the combat mesh already built for this preview");
REXCVAR_DEFINE_BOOL(dbz3_heroe_tecnicas_v2, true, "DBZ3/Mods",   // HEROE-TEC (maqueta 6): heroe_v2_tecnicas.inl + heroe_tecnicas_v2.inl
                    "Modo Heroe: Tecnicas v2 (huecos de golpes/especiales/definitiva/esquiva, aprender con los maestros, probar) (experimental)");

std::string Num(int n) { return std::to_string(n); }
// Rutas con acentos: std::filesystem::path::string() usa la pagina ANSI en Windows; u8string() es UTF-8.
std::string Utf8(const fs::path& p) {
  const auto s = p.u8string();
  return std::string(s.begin(), s.end());
}

// ---------------------------------------------------------------------------------------------------------------------
// Vista previa: tira de N giros (vista_heroe.py) -> textura. Se relee si el fichero cambia (regenerada al guardar).
// ---------------------------------------------------------------------------------------------------------------------
fs::path Juego() { return dbz3::ModsRoot().parent_path(); }
// Las vistas se reconstruyen; no son partidas. Una instalacion protegida no debe impedir ver el heroe.
fs::path Vistas() {
  static const fs::path ruta = [] {
    const std::string revision = "hmv1_r1412_7_" + std::string(dbz3::settings::ResolveRegion(dbz3::HostDataRoot()));
    const fs::path normal = Juego() / "ingame_ui" / "heroe_vista" / revision;
    const fs::path usuario = dbz3::settings::UserDataRoot() / "heroe_vista" / revision;
    for (const auto& p : {normal, usuario}) {
      std::error_code ec;
      fs::create_directories(p, ec);
      std::ofstream prueba(p / "generacion.log", std::ios::app);
      if (!ec && prueba) return p;
    }
    return usuario;   // el fallo de escritura se explica en GenerarCon, sin excepcion en el hilo de dibujo
  }();
  return ruta;
}
fs::path VistaPng(int id, int traje) {
  return Vistas() / (Num(id) + "_" + Num(traje) + ".png");
}
struct Tira {
  std::unique_ptr<rex::ui::ImmediateTexture> tex;
  S::Pic pic;
  fs::file_time_type cuando{};
  double visto = -1e9;
};
std::map<std::string, Tira> g_tiras;
// HEROE-04 (P13): cada edicion de la ficha es una clave nueva (hash de los valores) con su tira o su malla (~20 MB de
// texturas, 101 en una ficha medida); sin podar, las vistas de todas las ediciones seguian vivas en la GPU hasta
// agotar la memoria de subida ("Failed to get a buffer" del SDK). Se sueltan las que nadie ha mirado en 5 s
// (las que se pintan refrescan `visto` cada segundo como mucho).
template <class Mapa>
void Podar(Mapa& mapa, double ahora) {
  for (auto it = mapa.begin(); it != mapa.end();) it = ahora - it->second.visto > 5.0 ? mapa.erase(it) : std::next(it);
}
std::string Vivas();   // contador para el registro: tiras, mallas y texturas de vista previa vivas
std::mutex g_gen_mu;
std::set<std::string> g_generando, g_fallidas;   // con g_gen_mu
enum class ErrorModelo { kPython, kPaquete, kDatos, kEscritura, kGeneracion, kTorsoIncompatible };
std::map<std::string, ErrorModelo> g_error_modelo;   // con g_gen_mu

bool Lanzar(const std::wstring& cmd, DWORD* code, DWORD limite_ms = 180000, const fs::path& registro = {},
            [[maybe_unused]] const RegistroMontaje* exclusivo = nullptr) {
#if defined(_WIN32)
  STARTUPINFOEXW ex{};
  STARTUPINFOW& si = ex.StartupInfo;
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  HANDLE log = INVALID_HANDLE_VALUE;
  std::vector<unsigned char> atributos;
  if (!registro.empty()) {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    log = exclusivo ? exclusivo->SalidaHeredable()
                    : CreateFileW(registro.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                  &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (log == INVALID_HANDLE_VALUE) return false;
    si.dwFlags |= STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = log;
    // Solo hereda el registro: si no, retenia la cache de sombreadores y, al cerrar y reabrir el juego durante un
    // montaje (80 s), la partida nueva se quedaba sin ella.
    SIZE_T tam = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &tam);
    atributos.resize(tam);
    ex.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(atributos.data());
    if (!InitializeProcThreadAttributeList(ex.lpAttributeList, 1, 0, &tam) ||
        !UpdateProcThreadAttribute(ex.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &log, sizeof(log), nullptr,
                                   nullptr)) {
      CloseHandle(log);
      return false;
    }
    si.cb = sizeof(ex);
  }
  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> buf(cmd.begin(), cmd.end());
  buf.push_back(0);
  const bool lanzado = CreateProcessW(nullptr, buf.data(), nullptr, nullptr, log != INVALID_HANDLE_VALUE,
                                    CREATE_NO_WINDOW | (ex.lpAttributeList ? EXTENDED_STARTUPINFO_PRESENT : 0), nullptr,
                                    nullptr, &si, &pi) != FALSE;
  if (ex.lpAttributeList) DeleteProcThreadAttributeList(ex.lpAttributeList);
  if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
  if (!lanzado)
    return false;
  *code = 1;
  if (WaitForSingleObject(pi.hProcess, limite_ms) == WAIT_OBJECT_0) {
    GetExitCodeProcess(pi.hProcess, code);
  } else {
    TerminateProcess(pi.hProcess, 1);
    WaitForSingleObject(pi.hProcess, 5000);
    *code = 1460;   // tiempo agotado
  }
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
#else
  const std::wstring completa = registro.empty() ? cmd : cmd + L" > \"" + registro.wstring() + L"\" 2>&1";
  const int r = std::system(fs::path(completa).string().c_str());   // sin consola que ocultar
  *code = r == 0 ? 0 : 1;
  return r != -1;
#endif
}

std::vector<std::wstring> InterpretesVista() {
  std::error_code ec;
  std::vector<std::wstring> pys;
  if (const char* e = std::getenv("DBZ3_PYTHON"); e && *e) {
    const std::string_view nombre(e);
    pys.push_back(L"\"" + fs::path(std::u8string(nombre.begin(), nombre.end())).wstring() + L"\"");
  }
  const fs::path port = Juego() / "python" / "python.exe";
  if (fs::exists(port, ec)) pys.push_back(L"\"" + port.wstring() + L"\"");
#if defined(_WIN32)
  pys.push_back(L"py -3");
#else
  pys.push_back(L"python3");
#endif
  pys.push_back(L"python");
  if (const char* e = std::getenv("DBZ3_TEST_SIN_PYTHON"); e && *e == '1') pys.clear();   // prueba: PC sin Python
  return pys;
}

#if defined(_WIN32)
// Sólo vistas sin efectos en la partida. Un fallo de transporte o del
// generador deja el mismo pedido disponible para Lanzar().
class ServicioVista {
  struct Mango {
    HANDLE h{};
    Mango() = default;
    Mango(const Mango&) = delete;
    Mango& operator=(const Mango&) = delete;
    ~Mango() { cerrar(); }
    void cerrar() {
      if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h);
      h = nullptr;
    }
  };
  std::mutex mutex_;
  Mango proceso_, entrada_, salida_, grupo_;
  uint64_t turno_ = 0;
  const DWORD prioridad_;

  void Cerrar() {
    entrada_.cerrar();
    if (proceso_.h && WaitForSingleObject(proceso_.h, 150) != WAIT_OBJECT_0) {
      TerminateJobObject(grupo_.h, 1);
      WaitForSingleObject(proceso_.h, 1000);
    }
    grupo_.cerrar();
    proceso_.cerrar();
    salida_.cerrar();
  }

  bool Arrancar(const std::wstring& py, const fs::path& script, const fs::path& registro) {
    if (proceso_.h && WaitForSingleObject(proceso_.h, 0) == WAIT_TIMEOUT) return true;
    Cerrar();
    std::error_code ec;
    if (!fs::is_regular_file(script, ec)) return false;
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    Mango lectura, escritura, log;
    if (!CreatePipe(&lectura.h, &entrada_.h, &sa, 65536) ||
        !SetHandleInformation(entrada_.h, HANDLE_FLAG_INHERIT, 0) ||
        !CreatePipe(&salida_.h, &escritura.h, &sa, 4096) ||
        !SetHandleInformation(salida_.h, HANDLE_FLAG_INHERIT, 0)) return false;
    log.h = CreateFileW(registro.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (log.h == INVALID_HANDLE_VALUE) return false;
    grupo_.h = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!grupo_.h || !SetInformationJobObject(grupo_.h, JobObjectExtendedLimitInformation, &li, sizeof(li)))
      return false;
    // Cerrar también el intérprete hijo de py -3 en caso de timeout. Sólo
    // se heredan las tres tuberías/descriptores de este proceso.
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = lectura.h;
    si.StartupInfo.hStdOutput = escritura.h;
    si.StartupInfo.hStdError = log.h;
    HANDLE handles[] = {lectura.h, escritura.h, log.h};
    SIZE_T tam = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &tam);
    std::vector<unsigned char> memoria(tam);
    si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memoria.data());
    std::wstring cmd = py + L" -B -u -X utf8 \"" + script.wstring() + L"\" " + std::to_wstring(GetCurrentProcessId());
    PROCESS_INFORMATION pi{};
    if (!InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &tam)) return false;
    const bool creado = UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                                 handles, sizeof(handles), nullptr, nullptr) &&
                        CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE,
                                       CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT | prioridad_,
                                       nullptr, nullptr, &si.StartupInfo, &pi);
    DeleteProcThreadAttributeList(si.lpAttributeList);
    if (!creado) return false;
    proceso_.h = pi.hProcess;
    const bool listo = AssignProcessToJobObject(grupo_.h, proceso_.h) && ResumeThread(pi.hThread) != DWORD(-1);
    CloseHandle(pi.hThread);
    if (!listo) TerminateProcess(proceso_.h, 1);
    return listo;
  }

  static std::string Argumentos(const std::wstring& opciones) {
    int n = 0;
    auto argv = CommandLineToArgvW((L"vista " + opciones).c_str(), &n);
    if (!argv) return {};
    std::string out = "[";
    constexpr char hex[] = "0123456789abcdef";
    for (int i = 1; i < n; ++i) {
      if (i > 1) out += ',';
      out += '"';
      for (wchar_t c : std::wstring_view(argv[i])) {
        if (c >= 32 && c < 127 && c != '"' && c != '\\') {
          out += char(c);
        } else {
          out += "\\u";
          for (int s : {12, 8, 4, 0}) out += hex[(c >> s) & 15];
        }
      }
      out += '"';
    }
    LocalFree(argv);
    return out + "]";
  }

  bool Intercambiar(const std::string& args, DWORD limite) {
    const auto id = std::to_string(++turno_);
    const std::string pedido = "{\"id\":" + id + ",\"args\":" + args + "}\n";
    // Una sola petición pendiente, siempre menor que el búfer de entrada.
    DWORD n = 0;
    if (args.empty() || pedido.size() > 32768 ||
        !WriteFile(entrada_.h, pedido.data(), DWORD(pedido.size()), &n, nullptr) || n != pedido.size()) return false;
    const auto fin = GetTickCount64() + limite;
    std::string respuesta;
    while (GetTickCount64() < fin && respuesta.size() < 512) {
      DWORD hay = 0;
      if (!PeekNamedPipe(salida_.h, nullptr, 0, nullptr, &hay, nullptr)) return false;
      if (!hay) {
        if (WaitForSingleObject(proceso_.h, 5) != WAIT_TIMEOUT) return false;
        continue;
      }
      char buf[512];
      if (hay > sizeof(buf) || !ReadFile(salida_.h, buf, hay, &n, nullptr) || !n) return false;
      respuesta.append(buf, n);
      if (respuesta.back() == '\n') {
        respuesta.pop_back();
        if (respuesta.ends_with('\r')) respuesta.pop_back();
        const std::string prefijo = "{\"id\":" + id + ",\"estado\":\"ok\",\"ms\":";
        return respuesta.starts_with(prefijo) && respuesta.ends_with('}') && respuesta.size() > prefijo.size() + 1 &&
               respuesta.find_first_not_of("0123456789", prefijo.size()) == respuesta.size() - 1;
      }
    }
    return false;
  }

 public:
  explicit ServicioVista(DWORD prioridad = 0) : prioridad_(prioridad) {}
  ~ServicioVista() { Cerrar(); }

  bool Pedir(const std::wstring& py, const fs::path& script, const fs::path& log,
             const std::wstring& opciones, DWORD limite = 180000) {
    std::lock_guard lk(mutex_);
    if (Arrancar(py, script, log) && Intercambiar(Argumentos(opciones), limite)) return true;
    Cerrar();
    return false;
  }
};

// Las miniaturas y las animaciones llevan su propio servicio: el guerrero grande nunca espera detrás de ellas.
std::shared_ptr<ServicioVista> ServicioDeVistas(bool fondo = false) {
  static const auto servicio = std::make_shared<ServicioVista>();
  if (!fondo) return servicio;
  static const auto segundo = std::make_shared<ServicioVista>(BELOW_NORMAL_PRIORITY_CLASS);
  return segundo;
}
#endif

void PrecalentarVistas() {
#if defined(_WIN32)
  const auto script = Juego() / "mod center hd" / "cac" / "vista_heroe_daemon.py";
  const auto log = Vistas() / "vista_heroe_daemon.log";
  std::thread([servicio = ServicioDeVistas(), script, log, pys = InterpretesVista()] {
    for (const auto& py : pys)
      if (servicio->Pedir(py, script, log, L"", 30000)) break;
  }).detach();
#endif
}

bool EjecutarGenerador(const std::wstring& py, const fs::path& script, const std::wstring& opciones,
                       const fs::path& hecho, const fs::path& registro, DWORD* code, DWORD limite) {
#if defined(_WIN32)
  if (script.filename() == "vista_heroe.py" && opciones.find(L" --clave ") != std::wstring::npos) {
    std::error_code ec;
    const std::wstring trabajo = registro.filename().wstring();
    const bool fondo = trabajo.starts_with(L"mini_") || trabajo.starts_with(L"anim_");
    if (ServicioDeVistas(fondo)->Pedir(py, script.parent_path() / "vista_heroe_daemon.py",
                                       registro.parent_path() / (fondo ? "vista_heroe_daemon_mini.log" : "vista_heroe_daemon.log"),
                                       opciones, limite) &&
        fs::is_regular_file(hecho, ec)) {
      *code = 0;
      return true;
    }
  }
#else
  (void)hecho;
#endif
  const std::wstring cmd = py + L" -X utf8 \"" + script.wstring() + L"\" " + opciones;
  return Lanzar(cmd, code, limite, registro);
}

// python + vista_heroe.py --solo id_traje en un hilo (sin consola). Interpretes: DBZ3_PYTHON, python/ junto al exe
// (el del Kit de Modding), py -3, python (como mod_pipeline.cpp; el alias de la Store da 9009 y se salta).
// args: argumentos de vista_heroe.py tras --juego; hecho: fichero que debe existir al acabar.
void GenerarCon(const std::string& clave, const std::wstring& args, const fs::path& hecho,
                const char* script_py = "vista_heroe.py", const std::string& ficha = {});
void Generar(int id, int traje) {
  if (H::CuerpoPropio(id)) return;   // G06a: MallaFicha genera el cuerpo UT con sus materiales (C4: y el de piezas XV2)
  const std::string clave = Num(id) + "_" + Num(traje);
  GenerarCon(clave, L"--solo " + fs::path(clave).wstring(), VistaPng(id, traje));
}
std::atomic<bool> g_montaje_fallo{false};   // el ultimo montaje del heroe (combate_*) fallo: aviso al jugador
std::mutex g_ut_mu, g_ut_turno;   // C4: ver GenerarCon
std::string g_ultimo_ut, g_ultimo_rt;   // F4: el retrato CAC2 (rt_) lleva su propio "ultimo pedido": antes pisaba al de la malla (ut_) y la saltaba
void GenerarCon(const std::string& clave, const std::wstring& args, const fs::path& hecho, const char* script_py, const std::string& ficha) {
  {
    std::lock_guard<std::mutex> lk(g_gen_mu);
    if (g_generando.count(clave) || g_fallidas.count(clave)) return;
    g_generando.insert(clave);
  }
  // C4: las vistas previas de la ficha (ut_*) se hacen de una en una y manda la ULTIMA pedida: al cambiar de pieza varias veces
  // seguidas, las intermedias se saltan (antes: un Python por cambio, 15-25 s cada uno y todos a la vez). El resultado queda
  // en cache por combinacion (el nombre del fichero lleva el hash de la ficha).
  const bool es_retrato = clave.rfind("rt_", 0) == 0;
  const bool es_ficha = es_retrato || clave.rfind("ut_", 0) == 0 || (FichaUnica() && clave.rfind("f_", 0) == 0);
  if (es_ficha) {
    std::lock_guard<std::mutex> lk(g_ut_mu);
    (es_retrato ? g_ultimo_rt : g_ultimo_ut) = clave;
  }
  const bool paleta_rapida = REXCVAR_GET(dbz3_cac_montaje_rapido) && std::string_view(script_py) == "vista_heroe.py";
  std::thread([clave, args, hecho, script_py, es_ficha, es_retrato, ficha, paleta_rapida] {
    std::unique_lock<std::mutex> turno(g_ut_turno, std::defer_lock);
    if (es_ficha) {
      turno.lock();   // una a la vez
      bool vigente;
      {
        std::lock_guard<std::mutex> lk(g_ut_mu);
        vigente = (es_retrato ? g_ultimo_rt : g_ultimo_ut) == clave;
      }
      std::error_code ec0;
      if (!vigente || fs::exists(hecho, ec0)) {   // otra pedida despues, o ya hecha: se salta (sin marcarla como fallida)
        std::lock_guard<std::mutex> lk(g_gen_mu);
        g_generando.erase(clave);
        return;
      }
    }
    const fs::path script = std::string_view(script_py) == "cartas_region.py"
        ? Juego() / "res" / "heroe" / script_py : Juego() / "mod center hd" / "cac" / script_py;
    std::error_code ec;
    bool ok = false;
    ErrorModelo error = ErrorModelo::kPython;
    const fs::path registro = Vistas() / (clave + ".log");
    auto leer_registro = [](const fs::path& ruta) {
      std::ifstream entrada(ruta, std::ios::binary | std::ios::ate);
      const auto longitud = entrada ? std::streamoff(entrada.tellg()) : 0;
      entrada.seekg(std::max(std::streamoff(0), longitud - 16384));
      return std::string((std::istreambuf_iterator<char>(entrada)), std::istreambuf_iterator<char>());
    };
    std::string diagnostico;
    std::ofstream prueba(registro, std::ios::app);
    prueba.close();
    bool escribible = !prueba.fail();
    const fs::path entrada = Vistas() / (clave + ".ficha.txt");
    if (escribible && !ficha.empty()) {
      std::ofstream f(entrada, std::ios::binary | std::ios::trunc);
      f.write(ficha.data(), std::streamsize(ficha.size()));
      f.close();
      escribible = !f.fail();
    }
    if (!escribible) {
      error = ErrorModelo::kEscritura;
    } else if (!fs::exists(script, ec)) {
      error = ErrorModelo::kPaquete;
      REXLOG_WARN("dbz3 heroe: vista previa {}: falta {} (se queda el retrato)", clave, script.string());
    } else {
      const auto pys = InterpretesVista();
      const auto t0 = std::chrono::steady_clock::now();
      std::wstring region100;
      if (std::string_view(script_py) == "vista_heroe.py") {
        const auto raiz = dbz3::HostDataRoot();
        const auto datos = raiz / dbz3::settings::ResolveRegion(raiz);
        region100 = L" --us \"" + datos.wstring() + L"\"";
      }
      const std::wstring opciones =
            L"--juego \"" + Juego().wstring() + L"\" " + args + region100 +
            (!ficha.empty() ? L" --ficha-archivo \"" + entrada.wstring() + L"\"" : L"") +
            (paleta_rapida ? L" --paleta-rapida" : L"") +
            (std::string(script_py) == "vista_heroe.py" ? L" --salida \"" + Vistas().wstring() + L"\" --progreso \"" +
                                                              (Vistas() / (clave + ".progreso")).wstring() + L"\"" : L"");
      // Montaje de combate y exportaciones incluyen historias y rótulos.
      const DWORD limite = clave.starts_with("combate_") || clave.starts_with("exportar_") ||
                           clave.starts_with("importar_") ? 1200000 : 180000;
      for (const std::wstring& py : pys) {
        DWORD code = 1;
        if (!EjecutarGenerador(py, script, opciones, hecho, registro, &code, limite)) continue;
        if (code == 9009) continue;   // alias de la Microsoft Store
        ok = code == 0 && fs::exists(hecho, ec);
        std::string detalle = leer_registro(registro);
        if (!ok && detalle.empty() && (clave.rfind("combate_", 0) == 0 || clave.rfind("exportar_", 0) == 0 ||
                                       clave.rfind("importar_", 0) == 0))
          detalle = leer_registro(Vistas() / "montaje.log");
        if (!detalle.empty()) diagnostico = detalle;
        if (!ok) {
          error = ErrorModelo::kGeneracion;
          if (detalle.find("ModuleNotFoundError") != std::string::npos || detalle.find("ImportError") != std::string::npos ||
              detalle.find("SyntaxError") != std::string::npos) {
            error = ErrorModelo::kPython;
            continue;   // un Python del sistema incompleto no debe impedir probar el siguiente interprete
          }
          if (detalle.find("NoGameData") != std::string::npos) error = ErrorModelo::kDatos;
          if (detalle.find("xbdecompress fallo") != std::string::npos || detalle.find("xbcompress fallo") != std::string::npos)
            error = ErrorModelo::kPaquete;
          if (detalle.find("PermissionError") != std::string::npos) error = ErrorModelo::kEscritura;
          if (detalle.find("Original 3 (Placa pectoral) y pieza B3 de torso a la vez") != std::string::npos)
            error = ErrorModelo::kTorsoIncompatible;
          REXLOG_WARN("dbz3 heroe: generacion {} codigo {}: {} (registro {})", clave, code, detalle.substr(0, 1600), registro.string());
        }
        if (!ok && clave.rfind("combate_", 0) == 0)
          REXLOG_ERROR("dbz3 heroe: el montaje del heroe fallo (codigo {}): detalle en {}", code, (Vistas() / "montaje.log").string());
        break;
      }
      const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
      if (ok) REXLOG_INFO("dbz3 heroe: vista previa {} generada ({} ms): {}", clave, ms, hecho.string());
      if (ok) {   // CAC-11 (solo registro): vista_heroe.py deja "cac11" en <clave>.json si mezcla propia + B3
        std::ifstream mj(Vistas() / (clave + ".json"), std::ios::binary);
        const std::string t((std::istreambuf_iterator<char>(mj)), std::istreambuf_iterator<char>());
        if (size_t i = t.find("\"cac11\": \""); i != std::string::npos) {
          i += 10;
          REXLOG_INFO("dbz3 heroe: CAC-11: montaje mixto: {}", t.substr(i, t.find('"', i) - i));
        }
      }
      else REXLOG_WARN("dbz3 heroe: vista previa {} no se pudo generar (sin Python o sin data_cmn.afs): se queda la "
                       "anterior o el retrato", clave);
    }
    if (!ficha.empty()) fs::remove(entrada, ec);  // entrada temporal de esta petición, no ficha guardada
    if (clave.rfind("combate_", 0) == 0) g_montaje_fallo = !ok;   // el aviso en pantalla (MontajeFallido)
    std::lock_guard<std::mutex> lk(g_gen_mu);
    g_generando.erase(clave);
    if (!ok) {
      g_fallidas.insert(clave);
      g_error_modelo[clave] = error;
      REXLOG_WARN("dbz3 heroe: modelo no disponible {} motivo {} registro {}", clave, int(error), registro.string());
    }
    if (!ok && escribible) {
      std::ofstream salida(registro, std::ios::app);
      salida << "\nheroe: clave=" << clave << " motivo=" << int(error) << " script=" << script.string()
             << "\n" << diagnostico << "\n";
    }
  }).detach();
}

bool Fallida(const std::string& clave) {
  std::lock_guard<std::mutex> lk(g_gen_mu);
  return g_fallidas.count(clave) != 0;
}
bool Generando2(const std::string& clave) {
  std::lock_guard<std::mutex> lk(g_gen_mu);
  return g_generando.count(clave) != 0 || g_fallidas.count(clave) != 0;
}
bool HayGenerando() {   // K: alguna vista previa en marcha (el menu sigue vivo: se compone en otro hilo)
  std::lock_guard<std::mutex> lk(g_gen_mu);
  return !g_generando.empty();
}
bool HayMiniatura() {
  std::lock_guard<std::mutex> lk(g_gen_mu);
  for (const auto& c : g_generando)
    if (c.starts_with("mini_")) return true;
  return false;
}
std::string AvisoModelo(const std::string& clave) {
  std::lock_guard<std::mutex> lk(g_gen_mu);
  const auto it = g_error_modelo.find(clave);
  if (it == g_error_modelo.end()) return {};
  switch (it->second) {
    case ErrorModelo::kPython:
      return T::T("Faltan componentes. Vuelve a extraer el paquete completo del juego.",
                  "Some components are missing. Extract the full game package again.");
    case ErrorModelo::kPaquete:
      return T::T("Faltan herramientas del Héroe. Extrae el paquete completo del juego en esta carpeta.",
                  "Hero tools are missing. Extract the full game package into this folder.");
    case ErrorModelo::kDatos:
      return T::T("Faltan los datos de B3 HD. Elige su carpeta extraída en el launcher; una ISO no sirve para crear modelos.",
                  "B3 HD data is missing. Select its extracted folder in the launcher; an ISO cannot build models.");
    case ErrorModelo::kTorsoIncompatible:
      return T::T("Elige la placa pectoral o el torso de B3: no se pueden usar juntos.",
                  "Choose the chest plate or the B3 torso: they cannot be used together.");
    case ErrorModelo::kEscritura:
      return T::T("No se puede escribir. Mueve el juego a una carpeta con permisos y vuelve a abrir el Héroe.",
                  "Cannot write files. Move the game to a writable folder and reopen Hero mode.");
    default:
      if (clave.starts_with("combate_"))
        return T::T("No se pudo preparar el combate. Pulsa A en la ficha del Héroe para reintentar.",
                    "Could not prepare the battle. Press A on the Hero sheet to retry.");
      return T::T("No se pudo crear el modelo. Consulta el registro del Héroe y vuelve a abrir esta pantalla para reintentar.",
                  "Could not build the model. Check the hero log and reopen this screen to retry.");
  }
}

void ReintentarVistas() {
  std::lock_guard<std::mutex> lk(g_gen_mu);
  // Solo al entrar por voluntad del jugador: nunca un bucle de Python por cada fotograma fallido.
  for (auto it = g_fallidas.begin(); it != g_fallidas.end();) {
    if (it->rfind("combate_", 0) == 0 || it->rfind("exportar_", 0) == 0) { ++it; continue; }
    g_error_modelo.erase(*it);
    it = g_fallidas.erase(it);
  }
}

// Hilo de dibujo. Mira el fichero como mucho una vez por segundo.
S::Pic Vista(int id, int traje, double ahora) {
  Podar(g_tiras, ahora);
  Tira& t = g_tiras[Num(id) + "_" + Num(traje)];
  if (ahora - t.visto < 1.0) return t.pic;
  t.visto = ahora;
  const fs::path f = VistaPng(id, traje);
  std::error_code ec;
  const auto cuando = fs::last_write_time(f, ec);
  if (ec) {
    if (!t.pic) Generar(id, traje);
    return t.pic;
  }
  if (t.pic && cuando == t.cuando) return t.pic;
  auto* drawer = dbz3::launcher::PreviewDrawer();
  if (!drawer) return t.pic;
  std::ifstream in(f, std::ios::binary);
  const std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  int w = 0, h = 0;
  const std::vector<uint8_t> px = rex::ui::DecodeImageRGBA(data.data(), data.size(), w, h);
  if (px.empty()) return t.pic;
  if (f.filename().string().rfind("f_", 0) == 0) {
    bool visible = false;
    for (size_t i = 3; i < px.size() && !visible; i += 4) visible = px[i] > 8;
    if (!visible) return {};
  }
  t.tex = drawer->CreateTexture(uint32_t(w), uint32_t(h), rex::ui::ImmediateTextureFilter::kLinear, false, px.data());
  t.pic = t.tex ? S::Pic{reinterpret_cast<ImTextureID>(t.tex.get()), float(w), float(h)} : S::Pic{};
  t.cuando = cuando;
  REXLOG_INFO("dbz3 heroe: vista previa {}_{} cargada ({}x{}); vivas: {}", id, traje, w, h, Vivas());
  return t.pic;
}

// ---------------------------------------------------------------------------------------------------------------------
// Vista previa 3D: la malla posada del cuerpo (vista_heroe.py, fichero .malla junto a la tira) pintada EN VIVO con
// ps2::Escena (toon de 3 tonos y borde negro, como los modelos de IW en los minijuegos), girando de verdad.
// ---------------------------------------------------------------------------------------------------------------------
struct Modelo3D {
  // Datos de la misma malla HMV1. Una ficha nueva invalida el resultado anterior.
  struct VistaFija {
    std::shared_ptr<const std::vector<dbz3::pasarela::Imagen>> originales;
    std::array<float, 13> pedida{}, lista{};
    std::array<dbz3::ps2::Tex, 3> planos;
    int turno = 0;
    // Figura animada: un hilo aparte pinta el cuadro siguiente y se enseña el último acabado.
    std::future<dbz3::pasarela::Imagen> tarea;
    std::array<float, 2> medida{}, solicitada{};  // formato visible y formato enviado al dibujante
  };
  mutable VistaFija fija;
  ZonaRetrato retrato;
  dbz3::ps2::Malla malla;
  std::vector<dbz3::ps2::Tex> tx;
  std::vector<std::vector<std::pair<float, int>>> rampa;   // 25/10: tramos de la rampa de B3 (Escena::Toon::rampa)
  float alto = 0;
  float ancho = 0;
  std::shared_ptr<const std::vector<uint8_t>> amb;   // el modelo de combate de esta misma vista, para el motor del juego
  std::array<int, 6> clips{-1, -1, -1, -1, -1, -1};   // de cada pose: banco * 1000 + clip
  fs::file_time_type cuando{};
  double visto = -1e9;
  // POST3/HEROE-VISTAS: animaciones reales de B3 (bloque "ANI1" de vista_heroe.py bloque_anims): hueso de cada vertice
  // (t * 3 + c) y, por clip, cuadros x nhuesos matrices 3x4 que llevan el vertice de la malla al del cuadro.
  struct Anim {
    int tipo = 0, cuadros = 0;
    float fps = 60;
    bool bucle = false;
    std::vector<float> m;
  };
  int nhuesos = 0;
  std::vector<uint8_t> hueso;
  // ANI2 de vista previa: conserva el camino ANI1 y almacena huesos de 16 bits aparte.
  std::vector<uint16_t> hueso16;
  std::vector<Anim> anims;
  // Solo Radio: las claves locales conservan la longitud de los miembros al fundir dos poses.
  struct ClaveRadio { std::array<float, 4> q; std::array<float, 3> t; };
  using MatRadio = std::array<float, 12>;
  struct CoreoRadio {
    uint32_t cuadros = 0;
    uint32_t cara_abierta = 0, cara_cerrada = 0;  // Primer triángulo de cada placa (ambas al final).
    std::vector<uint32_t> padres;
    std::vector<MatRadio> inversas;
    std::vector<ClaveRadio> claves;
  };
  CoreoRadio radio;
  uint32_t Hueso(size_t i) const { return hueso16.empty() ? hueso[i] : hueso16[i]; }
  std::vector<uint32_t> manto;   // caras de tela ancladas a XBUL_MANT
  std::vector<uint8_t> tira;   // CAC-07: tira (draw del bin) de cada triangulo, bloque "DRW1" (255 = no se oculta)
  explicit operator bool() const { return alto > 0 && !malla.tris.empty(); }
};
std::map<std::string, Modelo3D> g_mallas;
std::string Vivas() {
  size_t tiras = 0, mallas = 0, tex = 0;
  for (const auto& [k, t] : g_tiras) tiras += t.tex != nullptr, tex += t.tex != nullptr;
  for (const auto& [k, m] : g_mallas) mallas += !m.tx.empty(), tex += m.tx.size();
  return std::to_string(tiras) + " tiras, " + std::to_string(mallas) + " mallas, " + std::to_string(tex) + " texturas";
}

bool LeerMalla(const fs::path& f, Modelo3D& m) {
  const auto d = dbz3::heroe::cache::Leer(f, 320u << 20);
  auto meta = f;
  std::error_code ec;
  const bool con_ficha = fs::exists(meta.replace_extension(".json"), ec);
  if (ec || !dbz3::heroe::cache::Verificar(f, d, con_ficha)) return false;
  size_t o = 0;
  auto u32 = [&](uint32_t& v) {
    if (o + 4 > d.size()) return false;
    std::memcpy(&v, d.data() + o, 4);
    o += 4;
    return true;
  };
  auto f32 = [&](float& v) {
    if (o + 4 > d.size()) return false;
    std::memcpy(&v, d.data() + o, 4);
    o += 4;
    return true;
  };
  if (d.size() < 16 || std::memcmp(d.data(), "HMV1", 4) != 0) return false;
  o = 4;
  uint32_t ntex = 0, ntri = 0;
  float alto = 0;
  const bool expandida = REXCVAR_GET(dbz3_lim3_vista_malla);
  if (!u32(ntex) || !u32(ntri) || !f32(alto) || !std::isfinite(alto) || alto <= 0 || !ntri || !ntex || ntex > 256 || !lim3::PreviewMeshFits(expandida, ntri, d.size() - o))
    return false;
  std::vector<dbz3::pasarela::Imagen> imgs(ntex);
  for (auto& im : imgs) {
    uint32_t w = 0, h = 0;
    if (!u32(w) || !u32(h) || w > 4096 || h > 4096 || o + size_t(w) * h * 4 > d.size()) return false;
    im.w = int(w), im.h = int(h);
    im.rgba.assign(d.begin() + std::ptrdiff_t(o), d.begin() + std::ptrdiff_t(o + size_t(w) * h * 4));
    o += size_t(w) * h * 4;
  }
  dbz3::ps2::Malla malla;
  if (expandida && !lim3::PreviewMeshFits(true, ntri, d.size() - o)) return false;
  malla.tris.resize(ntri);
  m.manto.clear();
  for (auto& t : malla.tris) {
    for (int c = 0; c < 3; ++c) {
      float v[8];
      for (float& x : v)
        if (!f32(x) || !std::isfinite(x)) return false;
      t.p[c] = {v[0], v[1], v[2]};
      t.n[c] = {v[3], v[4], v[5]};
      t.uv[c] = ImVec2(v[6], v[7]);
    }
    uint32_t tex = 0, fl = 0;
    if (!u32(tex) || !u32(fl) || tex >= ntex) return false;
    t.tex = int(tex);
    t.trans = (fl & 1) != 0;
    if (fl & 2) m.manto.push_back(uint32_t(&t - malla.tris.data()));
  }
  m.malla = std::move(malla);
  m.rampa.clear();   // 25/10: "RMP1" tras los triangulos: tramos de la rampa toon de B3 por textura (vista_heroe.py)
  uint32_t n_orig = 0;
  if (o + 8 <= d.size() && std::memcmp(d.data() + o, "RMP1", 4) == 0 && (o += 4, u32(n_orig)) && n_orig <= ntex) {
    m.rampa.resize(n_orig);
    bool bien = true;
    for (auto& fila : m.rampa) {
      uint32_t n = 0;
      if (!u32(n) || n > 8) { bien = false; break; }
      for (uint32_t k = 0; k < n && bien; ++k) {
        float l0 = 0;
        uint32_t ti = 0;
        if (!f32(l0) || !u32(ti) || ti >= ntex) bien = false;
        else fila.emplace_back(l0, int(ti));
      }
      if (!bien) break;
    }
    if (!bien) m.rampa.clear();
  }
  m.anims.clear(), m.hueso.clear(), m.nhuesos = 0;
  m.hueso16.clear();
  m.radio = {};
  uint32_t nh = 0, nv = 0, nc = 0;
  if (o + 16 <= d.size() && (std::memcmp(d.data() + o, "RAD2", 4) == 0 ||
                            std::memcmp(d.data() + o, "RAD3", 4) == 0 ||
                            std::memcmp(d.data() + o, "RAD4", 4) == 0)) {
    const bool con_cara = d[o + 3] != '2';
    const size_t curvas = d[o + 3] == '4' ? 6 : 5;
    uint32_t cuadros = 0;
    o += 4;
    if (!u32(nh) || !u32(nv) || !u32(cuadros) || !nh || nh > 255 || nv != ntri * 3 || cuadros < 3 || cuadros > 240)
      return false;
    if (con_cara) {
      auto& a = m.radio.cara_abierta;
      auto& c = m.radio.cara_cerrada;
      if (!u32(a) || !u32(c) || ((a || c) && !(0 < a && a < c && c < ntri))) return false;
    }
    const size_t mapa = (size_t(nv) + 3) & ~size_t(3);
    if (d.size() - o != mapa + size_t(nh) * (4 + 48 + size_t(cuadros) * curvas * 28)) return false;
    m.hueso.assign(d.begin() + o, d.begin() + o + nv);
    if (std::any_of(m.hueso.begin(), m.hueso.end(), [nh](uint8_t b) { return b >= nh; })) return false;
    o += mapa;
    m.radio.padres.resize(nh);
    for (uint32_t i = 0; i < nh; ++i)
      if (!u32(m.radio.padres[i]) || m.radio.padres[i] > i) return false;
    m.radio.inversas.resize(nh);
    for (auto& mat : m.radio.inversas)
      for (float& x : mat) if (!f32(x) || !std::isfinite(x)) return false;
    m.radio.claves.resize(size_t(nh) * cuadros * curvas);
    for (auto& k : m.radio.claves) {
      float d2 = 0;
      for (float& x : k.q) {
        if (!f32(x) || !std::isfinite(x)) return false;
        d2 += x * x;
      }
      if (std::abs(d2 - 1) > .002f) return false;
      for (float& x : k.t) if (!f32(x) || !std::isfinite(x)) return false;
    }
    m.radio.cuadros = cuadros;
    m.nhuesos = int(nh);
  } else if (o + 8 <= d.size() && std::memcmp(d.data() + o, "ANI2", 4) == 0) {
    // ANI2: u32 payload_bytes, u32 nh, u32 nv, u32 nc, nv*u16 LE (align 4),
    // then nc headers <tipo,n,fps,bucle> + matrices 3x4 densely packed as f32 LE.
    // Disabled or unrecognized content leaves the static model and still reads DRW1.
    static const bool activo = REXCVAR_GET(dbz3_lim_ani2);
    constexpr size_t max_ani2 = 64u * 1024u * 1024u;
    uint32_t bytes = 0;
    o += 4;
    if (!u32(bytes) || bytes > d.size() - o) bytes = 0, o = d.size();   // repaso dsREV: bloque roto = modelo estatico, no malla fallida
    const size_t fin = o + bytes;
    if (activo && bytes >= 12 && bytes <= max_ani2) {
      u32(nh); u32(nv); u32(nc);
      const size_t mapa = (size_t(nv) * 2 + 3) & ~size_t(3);
      if (nh > 0 && nh <= 512 && nv == ntri * 3 && nc <= 32 && mapa <= fin - o) {
        std::vector<uint16_t> hv;
        hv.reserve(nv);
        bool bien = true;
        for (size_t i = 0; i < nv; ++i) {
          const uint16_t b = uint16_t(d[o + i * 2]) | (uint16_t(d[o + i * 2 + 1]) << 8);
          if (b >= nh) { bien = false; break; }
          hv.push_back(b);
        }
        o += mapa;
        std::vector<Modelo3D::Anim> anims;
        for (uint32_t k = 0; k < nc && bien; ++k) {
          uint32_t tipo = 0, n = 0, bucle = 0;
          float fps = 0;
          if (fin - o < 16) { bien = false; break; }
          u32(tipo); u32(n); f32(fps); u32(bucle);
          if (tipo >= 32 || !n || n > 1200 || !std::isfinite(fps) || fps <= 0 || fps > 240 || bucle > 1 ||
              size_t(n) * nh * 48 > fin - o || std::any_of(anims.begin(), anims.end(), [&](const auto& a) {
                return uint32_t(a.tipo) == tipo;
              })) { bien = false; break; }
          Modelo3D::Anim a;
          a.tipo = int(tipo), a.cuadros = int(n), a.fps = fps, a.bucle = bucle != 0;
          a.m.resize(size_t(n) * nh * 12);
          std::memcpy(a.m.data(), d.data() + o, a.m.size() * sizeof(float));
          if (!std::all_of(a.m.begin(), a.m.end(), [](float x) { return std::isfinite(x); })) {
            bien = false; break;
          }
          o += a.m.size() * sizeof(float);
          anims.push_back(std::move(a));
        }
        if (bien && o == fin) {
          m.anims = std::move(anims), m.hueso16 = std::move(hv), m.nhuesos = int(nh);
          REXLOG_INFO("dbz3 lim: vista ANI2 clips={} huesos={} bytes={}", nc, nh, bytes);
        }
      }
    }
    o = fin;
  } else if (o + 16 <= d.size() && std::memcmp(d.data() + o, "ANI1", 4) == 0 && (o += 4, u32(nh)) && u32(nv) && nh <= 255 &&
      nv == ntri * 3 && o + nv <= d.size()) {
    std::vector<uint8_t> hv(d.begin() + std::ptrdiff_t(o), d.begin() + std::ptrdiff_t(o + nv));
    o += (nv + 3) & ~3u;
    bool bien = u32(nc) && nc <= 16 && std::all_of(hv.begin(), hv.end(), [&](uint8_t b) { return b < nh; });
    std::vector<Modelo3D::Anim> anims;
    for (uint32_t k = 0; k < nc && bien; ++k) {
      uint32_t tipo = 0, n = 0, bucle = 0;
      float fps = 0;
      if (!u32(tipo) || !u32(n) || !f32(fps) || !u32(bucle) || n == 0 || n > 600 || fps <= 0 ||
          o + size_t(n) * nh * 48 > d.size()) {
        bien = false;
        break;
      }
      Modelo3D::Anim a;
      a.tipo = int(tipo), a.cuadros = int(n), a.fps = fps, a.bucle = bucle != 0;
      a.m.resize(size_t(n) * nh * 12);
      std::memcpy(a.m.data(), d.data() + o, a.m.size() * 4);
      o += a.m.size() * 4;
      anims.push_back(std::move(a));
    }
    if (bien) m.anims = std::move(anims), m.hueso = std::move(hv), m.nhuesos = int(nh);
  }
  m.tira.clear();
  uint32_t nd = 0;
  if (o + 8 <= d.size() && std::memcmp(d.data() + o, "DRW1", 4) == 0 && (o += 4, u32(nd)) && nd == ntri &&
      o + nd <= d.size())
  {
    m.tira.assign(d.begin() + std::ptrdiff_t(o), d.begin() + std::ptrdiff_t(o + nd));
    // DRW1 conserva los dibujos reales. EDT1 identifica los mechones y piezas
    // de la ficha incluso si la armadura renumera los dibujos del anfitrión.
    o += (size_t(nd) + 3) & ~size_t(3);
    if (o + 8 <= d.size() && std::memcmp(d.data()+o, "EDT1", 4) == 0) {
      o += 4;
      if (!u32(nd) || nd != ntri || nd > d.size()-o) return false;
      m.tira.assign(d.begin() + std::ptrdiff_t(o), d.begin() + std::ptrdiff_t(o + nd));
    }
  }
  m.tx.clear();
  for (const auto& im : imgs) m.tx.push_back(dbz3::ps2::Crear(im, false));
  m.fija = {};
  if (REXCVAR_GET(dbz3_cac_profundidad) && f.filename().generic_u8string().starts_with(u8"f_") &&
      d.size() <= (16u << 20) && !m.rampa.empty()) {
    bool opaca = true;
    for (const auto& im : imgs)
      for (size_t j = 3; opaca && j < im.rgba.size(); j += 4) opaca = im.rgba[j] == 255;
    if (opaca) m.fija.originales = std::make_shared<const std::vector<dbz3::pasarela::Imagen>>(std::move(imgs));
  }
  m.alto = alto;
  m.retrato = ZonaRetrato::Medir(m.malla, alto);
  // Caja real en planta: la usa el encuadre para no recortar hombros ni brazos al girar.
  float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
  for (const auto& t : m.malla.tris)
    for (const auto& p : t.p) x0 = std::min(x0, p.x), x1 = std::max(x1, p.x), z0 = std::min(z0, p.z),
                            z1 = std::max(z1, p.z);
  m.ancho = std::max(x1 - x0, z1 - z0);
  return true;
}

// Hilo de dibujo; mira el fichero como mucho una vez por segundo (se relee si se regenera al guardar).
// CAC-16: los mechones quitados de una capa (capaN_quitar=...) no rehacen la vista previa: la app los oculta (MallaConOcultas).
bool TopeRealCac13(const C::Heroe& h) {
  return REXCVAR_GET(dbz3_cac_tope_real13) && !H::CuerpoPropio(H::Cuerpo()) &&
         ((C::mod20::Habilitado() && !h.mod20.empty()) || h.pelo != 0 || h.pelo_fid_cac2 >= 0 || h.logo || h.scouter || h.ropa || h.b3_accesorio >= 0 ||
          std::any_of(std::begin(h.b3_piezas), std::end(h.b3_piezas), [](int i) { return i >= 0; }) ||
          std::any_of(std::begin(h.orig), std::end(h.orig), [](int i) { return i >= 0; }) ||
          std::any_of(std::begin(h.capas), std::end(h.capas), [](const auto& c) { return c.fid >= 0; }));
}
bool Pantallas100() { return REXCVAR_GET(dbz3_cac100_pantallas) && REXCVAR_GET(dbz3_heroe_ui_nueva); }
bool VistaExacta100() { return FichaUnica() || Pantallas100() || REXCVAR_QUERY(bool, dbz3_cac100_piezas); }
std::string ArgsVista(int id, int traje, const C::Heroe* prueba = nullptr) {
  std::string s = prueba ? H::ArgsFicha(*prueba, id, traje, true) : H::ArgsFicha(id, traje);
  for (size_t k; (k = s.find("_quitar=")) != std::string::npos;) {
    const size_t ini = s.rfind(';', k), fin = s.find(';', k);
    s.erase(ini, (fin == std::string::npos ? s.size() : fin) - ini);
  }
  if (id == H::Cuerpo()) {
    if (s.find(";dbz3_cac100_piezas=1") != std::string::npos || (FichaUnica() && !H::CuerpoXv2(id)))
      s += ";donante=" + Num(H::DonanteCombate());
    if (TopeRealCac13(prueba ? *prueba : C::Slot(C::SlotActivo()))) {
      s += ";tope13=1";
      if (REXCVAR_GET(dbz3_cac13_reusar_tope)) s += ";reusar_tope13=1";
    }
    if (H::PosturaCac18()) {
      s += ";postura18_estilo=" + Num(H::DonanteCombate());
      if (const char* fijo = std::getenv("DBZ3_TEST_CAC18_CUADRO")) s += ";postura18_cuadro=" + Num(std::atoi(fijo));
    }
  }
  if (s.find(";vest=") != std::string::npos) s += ";vr=" + Num(dbz3::vestuario::Revision());   // prenda corregida: la malla guardada ya no vale
  return s + ";tc=5";   // R23: invalida también las mallas antiguas con el recorte de cabeza defectuoso.
}
double NumJson(const std::string& t, const char* k, double def);
std::string LeerTexto(const fs::path& f);
void LeerMotor(const std::string& clave, Modelo3D& m) {
  auto d = LeerTexto(Vistas() / (clave + ".amb"));
  if (d.size() < 64 || d.size() > (32u << 20) || d.compare(0, 4, "#AMB") != 0) { m.amb.reset(); return; }
  m.amb = std::make_shared<const std::vector<uint8_t>>(d.begin(), d.end());
  const std::string t = LeerTexto(Vistas() / (clave + ".json"));
  for (int i = 0; i < 6; ++i) m.clips[i] = int(NumJson(t, ("clip" + std::to_string(i)).c_str(), -1));
}
Modelo3D* MallaClave(const std::string& clave, double ahora, double cada = 1.0, bool reparar = true) {
  Podar(g_mallas, ahora);
  Modelo3D& m = g_mallas[clave];
  if (ahora - m.visto >= cada && !Generando2(clave) &&
      !(FichaUnica() && (Generando2("ut_" + clave) || Generando2("anim_" + clave)))) {
    m.visto = ahora;
    const fs::path f = Vistas() / (clave + ".malla");
    std::error_code ec;
    const auto cuando = fs::last_write_time(f, ec);
    if (!ec && (!m || cuando != m.cuando)) {
      if (LeerMalla(f, m)) {
        m.cuando = cuando;
        LeerMotor(clave, m);
        REXLOG_INFO("dbz3 heroe: vista previa 3D {} cargada ({} triangulos, {} texturas, alto {:.2f}); vivas: {}", clave,
                    m.malla.tris.size(), m.tx.size(), m.alto, Vivas());
      } else {
        // Rota (corte de luz, disco lleno...): se aparta a heroe_vista/_respaldo (no se borra) y se regenera; antes se
        // quedaba en el retrato avisando cada segundo. Las de ficha (f_*) las vuelve a pedir MallaFicha al no estar.
        const fs::path resp = Vistas() / "_respaldo";
        fs::create_directories(resp, ec);
        const fs::path dst = resp / (clave + "_" + std::to_string(std::time(nullptr)) + ".malla");
        fs::rename(f, dst, ec);
        REXLOG_WARN("dbz3 heroe: vista previa 3D {}: {} no se puede leer; apartada a {} ({}) y se regenera", clave,
                    f.string(), dst.string(), ec ? ec.message() : "ok");
        m = Modelo3D{};
        if (reparar && !ec && clave.rfind("f_", 0) != 0)
          GenerarCon(clave, L"--solo " + fs::path(clave).wstring(), Vistas() / (clave + ".malla"));
      }
    }
  }
  return m ? &m : nullptr;
}
Modelo3D* Malla3D(int id, int traje, double ahora) { return MallaClave(Num(id) + "_" + Num(traje), ahora); }

// Vista de la FICHA (studies 8 fase 2, H2): colores de Parte 1-4 y del pelo, peinado UT, logo y scouter, aplicados
// por vista_heroe.py --ficha a la malla del cuerpo. Clave = f_<hash de los valores>: cada combinacion su fichero.
// (los valores: H::ArgsFicha / H::FichaNativa, heroe.cpp: el mismo texto que ficha.txt del traje de combate)
std::string ClaveFicha(const std::string& args) {
  uint32_t x = 2166136261u;
  const std::string_view version = dbz3::pulido100::Activo() ? "hmv1-capa-p7" : "hmv1-capa-b7";
  for (unsigned char c : version) x = (x ^ c) * 16777619u;
  for (unsigned char c : args) x = (x ^ c) * 16777619u;
  char b[16];
  std::snprintf(b, sizeof(b), "f_%08x", x);
  return b;
}
// CAC-13: lo que vista_heroe.py deja en <clave>.json (ventanas del montaje y tope) y <clave>.progreso (barra). Solo hilo de dibujo.
struct TopeInfo { int ventanas = 0, tope = 3261, ms = 0; bool excedido = false, cache = false; };
double NumJson(const std::string& t, const char* k, double def) {
  const size_t p = t.find(std::string("\"") + k + "\"");
  if (p == std::string::npos) return def;
  const size_t c = t.find(':', p);
  return c == std::string::npos ? def : std::atof(t.c_str() + c + 1);
}
std::string LeerTexto(const fs::path& f) {
  std::ifstream e(f, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(e)), std::istreambuf_iterator<char>());
}
const TopeInfo* TopeClave(const std::string& clave) {
  struct Registro { fs::file_time_type fecha; TopeInfo info; };
  static std::map<fs::path, Registro> memo;
  std::error_code ec;
  const fs::path f = Vistas() / (clave + ".json");
  const auto fecha = fs::last_write_time(f, ec);
  if (ec) { memo.erase(f); return nullptr; }
  if (const auto it = memo.find(f); it != memo.end() && it->second.fecha == fecha)
    return &it->second.info;
  const std::string t = LeerTexto(f);
  if (t.empty()) return nullptr;
  TopeInfo i;
  i.ventanas = int(NumJson(t, "ventanas", 0));
  i.tope = int(NumJson(t, "tope", 3261));
  i.ms = int(NumJson(t, "ms", 0));
  i.excedido = t.find("\"excedido\": true") != std::string::npos;
  i.cache = t.find("\"anims_cache\": true") != std::string::npos;
  if (t.find("\"tope_reusado\": true") != std::string::npos)
    REXLOG_INFO("dbz3 heroe: CAC-13: bin de combate reutilizado para el tope");
  if (i.cache) REXLOG_INFO("dbz3 heroe: CAC-13: cache anims {} ({} ms)", clave, i.ms);
  if (i.excedido)
    REXLOG_WARN("dbz3 heroe: CAC-13: tope de ventanas {}/{} (la mezcla no cabe: alguna pieza volveria a Base)", i.ventanas, i.tope);
  return &(memo[f] = Registro{fecha, i}).info;
}
// Progreso {n,total,texto} de la vista en marcha; false si no hay fichero. Registra cada cambio.
bool ProgresoClave(const std::string& clave, int* n, int* total, std::string* texto) {
  std::error_code ec;
  const fs::path f = Vistas() / (clave + ".progreso");
  if (!fs::exists(f, ec)) return false;
  const std::string t = LeerTexto(f);
  if (t.empty()) return false;
  *n = int(NumJson(t, "n", 0));
  *total = std::max(1, int(NumJson(t, "total", 1)));
  const size_t p = t.find("\"texto\"");
  const size_t a = p == std::string::npos ? p : t.find('"', t.find(':', p) + 1);
  const size_t b = a == std::string::npos ? a : t.find('"', a + 1);
  *texto = b == std::string::npos ? std::string() : t.substr(a + 1, b - a - 1);
  static std::string ultimo;
  const std::string marca = clave + std::to_string(*n);
  if (marca != ultimo) {
    ultimo = marca;
    REXLOG_INFO("dbz3 heroe: CAC-13: progreso {}/{} {}", *n, *total, *texto);
  }
  return true;
}
bool EnMarcha(const std::string& clave) {
  std::lock_guard<std::mutex> lk(g_gen_mu);
  return g_generando.count(clave) != 0;
}
std::string g_ficha_clave;
double g_ficha_cambio = 0;
// Compartir el transporte con formas, retrato y montaje: una receta larga no cabe en CreateProcess.
void GenerarVistaFicha(const std::string& trabajo, const std::string& clave, const std::string& args, const fs::path& destino) {
  auto opciones = L"--clave " + fs::path(clave).wstring();
  // La galería necesita la imagen incluso cuando la prenda ya se ve en la malla grande.
  if (destino.extension() == ".png" && args.find(";vest=") != std::string::npos) opciones += L" --miniatura";
  if (FichaUnica()) GenerarCon(trabajo, opciones, destino, "vista_heroe.py", args);
  else GenerarCon(trabajo, L"--ficha \"" + fs::u8path(args).wstring() + L"\" " + opciones, destino);
}
// Malla de la ficha si ya esta; si no, la pide (0,2 s despues del ultimo cambio, para no lanzar una por pulsacion).
Modelo3D* MallaFicha(int id, int traje, const C::Heroe& h, double ahora, bool exacta = false) {
  // ASTRA-12: sólo el banco. Ensayar una malla adicional antes de dar
  // de alta la receta; no guardar el traje ni regenerar la caché nativa.
  if (const char* n = std::getenv("DBZ3_TEST_MODELO_PREVIA"); n && *n >= '0' && *n <= '9' && !n[1] &&
      rex::cvar::Query<bool>("dbz3_modelo_sin_limites"))
    return MallaClave(Num(id) + "_" + n, ahora, 1.0, false);
  (void)h;
  if (H::CuerpoPropio(id)) return nullptr;   // G06a: tira 384/12 (la malla completa no cabe en el batch de ImGui)
  if (C::mod20::Habilitado() && !h.mod20.empty() && !C::mod20::Para(id,traje).Admite(h.mod20))
    return nullptr;
  if (H::FichaNativa() && !H::PosturaCac18() && id != 34) return nullptr;
  const std::string args = ArgsVista(id, traje), clave = ClaveFicha(args);
  static std::string vest;
  static bool prenda = false;
  if (clave != g_ficha_clave) {
    prenda = h.vestuario != vest;
    vest = h.vestuario;
    g_ficha_clave = clave;
    g_ficha_cambio = ahora;
    // La primera ficha puede estar en preparación desde AbrirCrear o en caché.
    // En el ensayo interesa la clave que pide el dibujo, incluso si ya está disponible.
    if (std::getenv("DBZ3_TEST_HEROE_PANTALLA"))
      REXLOG_INFO("dbz3 heroe: vista de la ficha {}: {}", clave, args);
  }
  static std::string ultima;   // mientras se genera la nueva, la ultima de la ficha (sin parpadeo al cuerpo nativo)
  static int u_id = -1, u_traje = -1;
  Modelo3D* m = MallaClave(clave, ahora, prenda ? 0.03 : 0.05);
  if (m) ultima = clave, u_id = id, u_traje = traje;
  if (!m && ahora - g_ficha_cambio > (prenda ? 0.08 : 0.2)) {
    // UT: VistaUT ya esta generando la misma ficha (PNG + .malla); no lanzar dos procesos.
    if (!Generando2(clave) && !Generando2("ut_" + clave) && !EnMarcha("mini_" + clave)) {
      if (!std::getenv("DBZ3_TEST_HEROE_PANTALLA"))
        REXLOG_INFO("dbz3 heroe: vista de la ficha {}: {}", clave, args);
      GenerarVistaFicha(clave, clave, args, Vistas() / (clave + ".malla"));
    }
  }
  if (!m && !exacta && !VistaExacta100() && !ultima.empty() && u_id == id && u_traje == traje) {
    auto it = g_mallas.find(ultima);
    if (it != g_mallas.end() && it->second) {
      it->second.visto = ahora;   // se pinta mientras se genera la nueva: que Podar no la suelte
      return &it->second;
    }
  }
  return m;
}

bool CuerpoUT() { return H::CuerpoPropio(H::Cuerpo()); }   // UT o XV2: cuerpo propio (vista = tira de vista_heroe.py)
bool Xv2() { return H::CuerpoXv2(H::Cuerpo()); }

S::Pic VistaUT(int id, int traje, double ahora) {   // G06a: turntable del cuerpo completo, no una silueta sustituta
  // K: el donante (moveset elegido) decide el esqueleto y los accesorios del heroe (espada de Trunks...): tambien en la vista previa
  const std::string args = ArgsVista(id, traje) + (Xv2() ? ";donante=" + Num(H::DonanteCombate()) : std::string()), clave = ClaveFicha(args);
  Podar(g_tiras, ahora);
  Tira& t = g_tiras["ut_" + clave];
  if (ahora - t.visto < 1.0) return t.pic;
  t.visto = ahora;
  const fs::path f = Vistas() / (clave + ".png");
  std::error_code ec;
  const auto cuando = fs::last_write_time(f, ec);
  if (ec) {
    if (!t.pic && !Generando2("ut_" + clave))
      GenerarVistaFicha("ut_" + clave, clave, args, f);
    return t.pic;
  }
  if (t.pic && cuando == t.cuando) return t.pic;
  auto* drawer = dbz3::launcher::PreviewDrawer();
  if (!drawer) return t.pic;
  std::ifstream in(f, std::ios::binary);
  const std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  int w = 0, h = 0;
  const auto px = rex::ui::DecodeImageRGBA(data.data(), data.size(), w, h);
  if (px.empty()) return t.pic;
  if (f.filename().string().rfind("f_", 0) == 0) {
    bool visible = false;
    for (size_t i = 3; i < px.size() && !visible; i += 4) visible = px[i] > 8;
    if (!visible) return {};
  }
  t.tex = drawer->CreateTexture(uint32_t(w), uint32_t(h), rex::ui::ImmediateTextureFilter::kLinear, false, px.data());
  t.cuando = cuando;
  t.pic = t.tex ? S::Pic{reinterpret_cast<ImTextureID>(t.tex.get()), float(w), float(h)} : S::Pic{};
  REXLOG_INFO("dbz3 heroe: vista UT {} cargada ({}x{}); vivas: {}", clave, w, h, Vivas());
  return t.pic;
}

// Camara de la vista previa (H06): presets medidos sobre la caja real de la malla. 0 cuerpo, 1 tres cuartos (defecto),
// 2 busto, 3 retrato. El zoom se guarda aparte para no perderlo al cambiar de preset.
struct CamPreview {
  const char* nombre;
  float pitch, dist, fov, target;
  float centro_x = 0, centro_z = 0;
};
constexpr CamPreview kCams[4] = {
    {"cuerpo", 4.0f, 2.12f, 0.55f, 0.50f},
    {"tres cuartos", 8.0f, 2.12f, 0.55f, 0.52f},
    {"busto", 6.0f, 1.40f, 0.50f, 0.72f},
    {"retrato", 6.0f, 1.00f, 0.22f, 0.90f},
};
int g_cam_preset = 1;
float g_cam_zoom = 1.0f;
float g_cam_yaw = 25.0f;   // grados; LB/RB y el giro automatico mueven el modelo, no la camara
// Pinta el modelo en la caja p0..p1 (px de pantalla), girado `giro` radianes. La camara orbita el centro de la caja:
// antes estaba fija a la altura del pecho (pitch 0), no se podia ver la coronilla y el cuerpo flotaba.
REXCVAR_DEFINE_BOOL(dbz3_heroe_motor, true, "DBZ3/Mods", "Hero creator: the fighter is drawn by the game engine, as in battle");
bool MotorElegido() { return REXCVAR_GET(dbz3_heroe_motor) && !dbz3::g_guest_eu; }
bool MotorMenu() { return MotorElegido() && dbz3::vuelo_du::nativo::escena::MenuVivo(); }
bool g_motor_aqui = false;   // la pantalla que se está pintando deja ver la escena del motor
int g_motor_escenario = 54;  // archivo de su escenario
int g_motor_forma = 0;       // y la forma que enseña: de ella salen su rampa de luz, su tela y su guardia
const C::Heroe* g_motor_ficha = nullptr;   // otra ficha que no es la activa (lista de guerreros)
bool g_motor_vacio = false;  // sólo el escenario: la figura, detrás de la cámara
bool MotorListo() { return MotorMenu() && dbz3::vuelo_du::nativo::escena::MenuListo(); }
// Mientras viva, la pantalla que se pinta enseña la escena del motor: en cuanto MotorListo(), sin fondo opaco encima.
struct MotorAqui {
  // Sin decir otro, el escenario de la casa elegida: la isla de Kame House o la ciudad de Capsule Corp.
  explicit MotorAqui(bool si = true, int escenario = H::CasaActual() == H::CasaHabitacion::kKame ? 56 : 66) { g_motor_aqui = si, g_motor_escenario = escenario; }
  ~MotorAqui() { g_motor_aqui = g_motor_vacio = false, g_motor_forma = 0, g_motor_ficha = nullptr; }
};
// El mismo encuadre que el dibujante propio, para el motor del juego: su imagen ocupa toda la pantalla y la figura cae en su marco.
// Cierto si ya la está pintando él.
bool PintarMotor(const Modelo3D& m, const dbz3::ps2::Camara& cam, const dbz3::ps2::V3& ojo, float ty, float giro, bool cabeza, int tipo) {
  if (!m.amb || !MotorMenu()) return false;
  const S::Area q = v2::Lienzo(S::GameArea(ImGui::GetIO()));
  const ImVec2 a = q.At(0, 0), b = q.At(1600, 900);
  const float hx = (b.x - a.x) * .5f, hy = (b.y - a.y) * .5f;
  if (hx <= 0 || hy <= 0 || cam.h.y <= 0) return false;
  auto e = std::make_shared<heroe_escena3d::NatEscena>();
  e->version = -1, e->escenario = g_motor_escenario, e->clave = "figura del menú";
  e->ojo[0] = e->ojo[1] = {ojo.x, ojo.y, ojo.z};
  e->mira[0] = e->mira[1] = {0, ty, 0};
  e->fov = 2 * std::atan(std::tan(cam.fov * .5f) * hy / cam.h.y) * 180 / 3.14159265f;
  heroe_escena3d::NatFig f;
  // La tela y las cadenas salen de la ficha del cuerpo y su traje; la guardia, del estilo de combate (banco -2-id: el de ese luchador).
  const auto* h = g_motor_ficha;
  const int cuerpo = h ? h->cuerpo : H::Cuerpo(), don = h ? h->estilo : H::DonanteCombate();
  const bool nativo = cuerpo >= 0 && cuerpo < 44 && don < 44;
  f.id = nativo ? cuerpo : don, f.traje = !nativo ? 0 : h ? h->traje : H::Traje(), f.giro = giro, f.forma = nativo ? g_motor_forma : 0;
  // Pose neutra: Goku de pie con los brazos abajo (banco 292, clip 132, un bucle exacto). Guardia: la de su estilo de combate.
  const int clip = tipo < 0 ? 292132 : tipo > 0 && tipo < 6 ? m.clips[tipo] : -1;
  f.banco = clip < 0 ? (nativo ? -2 - don : -1) : clip / 1000, f.anim = clip < 0 ? 0 : clip % 1000;
  if (g_motor_vacio) f.pos = {3 * ojo.x, 0, 3 * ojo.z};
  e->fig.push_back(f);
  dbz3::vuelo_du::nativo::escena::PedirMenu(std::move(e), m.amb, (cam.c.x - (a.x + b.x) * .5f) / hx, ((a.y + b.y) * .5f - cam.c.y) / hy, cabeza);
  return MotorListo();
}
bool Pintar3D(ImDrawList* dl, const Modelo3D& m, ImVec2 p0, ImVec2 p1, float giro,
              const dbz3::ps2::Malla* malla = nullptr, const CamPreview* camara = nullptr, float yaw_propio = 0, bool vista100 = false,
              bool fija = false, int tipo_motor = -2) {
  if (!camara) if (const char* e = std::getenv("DBZ3_TEST_HEROE_CAM")) g_cam_preset = std::clamp(std::atoi(e), 0, 3);
  const CamPreview& cp = camara ? *camara : kCams[std::clamp(g_cam_preset, 0, 3)];
  dbz3::ps2::Camara cam;
  cam.ok = true;
  cam.fov = cp.fov;
  cam.c = ImVec2((p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f);
  cam.h = ImVec2((p1.x - p0.x) * 0.5f, (p1.y - p0.y) * 0.5f);
  const float alto = std::max(m.alto, 0.01f);
  // El plano cercano del proyector es 1.0: no acercar la camara por debajo de 1.05 unidades.
  const float dist = std::max(cp.dist * alto * (camara ? 1.0f : g_cam_zoom), 1.05f);
  const float ty = cp.target * alto;
  const float yaw = (camara ? yaw_propio : g_cam_yaw) * 3.14159265f / 180.0f, pitch = cp.pitch * 3.14159265f / 180.0f;
  const dbz3::ps2::V3 ojo{std::sin(yaw) * std::cos(pitch) * dist, ty + std::sin(pitch) * dist,
                          std::cos(yaw) * std::cos(pitch) * dist};
  const dbz3::ps2::V3 obj{0, ty, 0};
  auto sub = [](const dbz3::ps2::V3& a, const dbz3::ps2::V3& b) { return dbz3::ps2::V3{a.x - b.x, a.y - b.y, a.z - b.z}; };
  auto dot = [](const dbz3::ps2::V3& a, const dbz3::ps2::V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
  auto norm = [&](const dbz3::ps2::V3& a) {
    const float l = std::sqrt(dot(a, a));
    return l > 1e-6f ? dbz3::ps2::V3{a.x / l, a.y / l, a.z / l} : dbz3::ps2::V3{0, 0, -1};
  };
  auto cross = [](const dbz3::ps2::V3& a, const dbz3::ps2::V3& b) {
    return dbz3::ps2::V3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
  };
  dbz3::ps2::V3 origen{0, 0, 0};
  if (cp.centro_x != 0 || cp.centro_z != 0) {
    const float cs = std::cos(giro), sn = std::sin(giro);
    origen.x = -alto * (cp.centro_x * cs + cp.centro_z * sn);
    origen.z = -alto * (cp.centro_z * cs - cp.centro_x * sn);
  }
  if (tipo_motor > -2 && PintarMotor(m, cam, ojo, ty, giro, cp.target > .55f, tipo_motor)) return true;
  const dbz3::ps2::V3 fwd = norm(sub(obj, ojo));
  const dbz3::ps2::V3 der = norm(cross(fwd, dbz3::ps2::V3{0, 1, 0}));
  const dbz3::ps2::V3 arr = cross(der, fwd);
  cam.m[0] = der.x, cam.m[1] = arr.x, cam.m[2] = -fwd.x, cam.m[3] = 0;
  cam.m[4] = der.y, cam.m[5] = arr.y, cam.m[6] = -fwd.y, cam.m[7] = 0;
  cam.m[8] = der.z, cam.m[9] = arr.z, cam.m[10] = -fwd.z, cam.m[11] = 0;
  cam.m[12] = -dot(der, ojo), cam.m[13] = -dot(arr, ojo), cam.m[14] = dot(fwd, ojo), cam.m[15] = 1;
  dbz3::ps2::Escena::Toon toon;
  toon.borde = 2.0f / std::max(1.0f, cam.h.y / std::tan(cam.fov * 0.5f) / dist);
  toon.borde_tex = true;
  const dbz3::ps2::Malla* dibujo = malla ? malla : &m.malla;
  toon.sin_traseras = dibujo->tris.size() > 3000;   // no contar las placas faciales de Radio que no se dibujan
  if (!m.rampa.empty() && !std::getenv("DBZ3_FIG_TOON_B2")) {   // 25/10: la rampa toon de B3 y su borde fino
    toon.rampa = &m.rampa;
    if (!vista100) toon.borde *= 0.6f;
    else if (dbz3::pulido100::Activo()) toon.borde *= std::clamp(cam.h.y / 360.f, 0.35f, 1.f);
  }
  // Con SDK antiguo se convierten los rangos a listas independientes en
  // RenderPost. Todas las caras conservan la misma luz, rampa y contorno.
  dbz3::heroe::tandas::Preparar(dl);
  if (REXCVAR_GET(dbz3_lim3_vista_vertices)) {
    const int previstos = int(std::min<size_t>(480000, dibujo->tris.size() * 6));
    dl->VtxBuffer.reserve(dl->VtxBuffer.Size + previstos);
    dl->IdxBuffer.reserve(dl->IdxBuffer.Size + previstos);
    dl->_VtxWritePtr = dl->VtxBuffer.end();
    dl->_IdxWritePtr = dl->IdxBuffer.end();
  }
  static dbz3::ps2::Escena escena;
  escena.Empezar();
  // El visor de triángulos también admite materiales con transparencia.
  // En reposo basta resolver la profundidad una vez al cambiar la pieza o el ángulo.
  if (fija && dibujo == &m.malla && m.fija.originales && REXCVAR_GET(dbz3_cac_profundidad)) {
    auto& v = m.fija;
    const std::array<float, 13> clave{cam.h.x,cam.h.y,cam.fov,dist,ty,yaw,pitch,giro,
        origen.x,origen.z,toon.borde,float(toon.rampa!=nullptr),float(toon.sin_traseras)};
    if (v.lista != clave && v.pedida == clave && cam.h.x > 0 && cam.h.y > 0) {
      auto t0 = std::chrono::steady_clock::now();
      auto local = cam;
      local.za = 1.f;
      local.zb = 65535.f;
      escena.Poner(local, *dibujo, m.tx, origen, giro, 1.0f, toon);
      static dbz3::cac::ProfundidadVista z;
      dbz3::pasarela::Imagen im;
      const float escala = std::min(1.f, 480.f / std::max(cam.h.x, cam.h.y));
      const int w = int(std::round(2.f * cam.h.x * escala)), h = int(std::round(2.f * cam.h.y * escala));
      if (z.pintar(escena.TriangulosProyectados(), m.tx, *v.originales, im, p0.x, p0.y,
                   2.f*cam.h.x, 2.f*cam.h.y, w, h)) {
        auto tex = dbz3::ps2::Crear(im, false, false);
        if (tex) {
          v.turno = (v.turno + 1) % 3;
          v.planos[v.turno] = std::move(tex);
          v.lista = clave;
          v.medida = {};
          const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now()-t0).count();
          REXLOG_INFO("dbz3 heroe: profundidad de editor {}x{} en {:.2f} ms, {} caras", w,h,ms,dibujo->tris.size());
        }
      }
      if (v.lista != clave) {
        REXLOG_INFO("dbz3 heroe: esta malla conserva el visor por triangulos");
        v.originales.reset();
      }
      escena.Empezar();
    }
    v.pedida = clave;
    if (v.lista == clave && v.planos[v.turno]) {
      dl->AddImage(v.planos[v.turno].id(), p0, p1);
      return true;
    }
  }
  if (m.fija.originales && cam.h.x > 0 && cam.h.y > 0 && REXCVAR_GET(dbz3_cac_profundidad_anim) &&
      REXCVAR_GET(dbz3_cac_profundidad)) {
    auto& v = m.fija;
    const std::array<float, 2> formato{cam.h.x, cam.h.y};
    const auto recoger = [&] {
      dbz3::pasarela::Imagen im;
      try {
        im = v.tarea.get();
      } catch (const std::exception& e) {
        REXLOG_WARN("dbz3 heroe: fallo en la vista animada: {}", e.what());
        v.originales.reset();
        return;
      }
      if (v.solicitada != formato) return;
      auto tex = im ? dbz3::ps2::Crear(im, false, false) : dbz3::ps2::Tex{};
      if (!tex) {
        REXLOG_INFO("dbz3 heroe: esta malla conserva el visor por triangulos");
        v.originales.reset();
        return;
      }
      v.turno = (v.turno + 1) % 3;
      v.planos[v.turno] = std::move(tex);
      v.lista.fill(0);
      v.medida = v.solicitada;
    };
    if (v.tarea.valid() && v.tarea.wait_for(std::chrono::seconds(0)) == std::future_status::ready) recoger();
    if (v.originales && !v.tarea.valid()) {
      auto local = cam;
      local.za = 1.f;
      local.zb = 65535.f;
      escena.Poner(local, *dibujo, m.tx, origen, giro, 1.0f, toon);
      struct Id { ImTextureID t; ImTextureID id() const { return t; } };
      std::vector<Id> ids;
      for (const auto& t : m.tx) ids.push_back({t.id()});
      // Limitar a 960 px el lado más largo de la superficie animada.
      const float escala = std::min(1.f, 480.f / std::max(cam.h.x, cam.h.y));
      v.solicitada = formato;
      try {
        v.tarea = std::async(std::launch::async, [tris = escena.TriangulosProyectados(), ids = std::move(ids),
                                                imgs = v.originales, p0, ancho = 2.f * cam.h.x, alto = 2.f * cam.h.y,
                                                w = int(std::round(2.f * cam.h.x * escala)),
                                                h = int(std::round(2.f * cam.h.y * escala))] {
        thread_local dbz3::cac::ProfundidadVista z;
        const auto t0 = std::chrono::steady_clock::now();
        dbz3::pasarela::Imagen im;
        if (!z.pintar(tris, ids, *imgs, im, p0.x, p0.y, ancho, alto, w, h)) im = {};
        static std::atomic<int> cuantos = 0;
        if (cuantos++ % 600 == 0)
          REXLOG_INFO("dbz3 heroe: profundidad animada {}x{} en {:.2f} ms, {} trozos", w, h,
              std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), tris.size());
        return im;
        });
      } catch (const std::exception& e) {
        REXLOG_WARN("dbz3 heroe: no se pudo iniciar el visor animado: {}", e.what());
        v.originales.reset();
      }
      escena.Empezar();
    }
    // Primer cuadro de una pieza nueva o de otro encuadre: se espera, para no enseñar antes el cruce de capas.
    if (v.originales && v.medida != formato && v.tarea.valid()) {
      v.tarea.wait();
      recoger();
    }
    if (v.originales && v.medida == formato) {
      dl->AddImage(v.planos[v.turno].id(), p0, p1);
      return true;
    }
  }
  escena.Poner(cam, *dibujo, m.tx, origen, giro, 1.0f, toon);
  const size_t trozos_cortados = escena.Cuantos();
  static size_t dicho = 0;
  if (dicho != m.malla.tris.size()) {
    dicho = m.malla.tris.size();
    REXLOG_INFO("dbz3 heroe: vista previa pintada: {} triangulos de malla, {} trozos ({} con la rampa cortada; lista en {}), {}",
                dicho, escena.Cuantos(), trozos_cortados, dl->_VtxCurrentIdx,
                toon.ligero ? "ligero (un tramo por triangulo)" : "rampa cortada");
  }
  dl->PushClipRect(p0, p1, true);
  const auto flags_relleno = dl->Flags;
  dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;
  escena.Pintar(dl);
  dl->Flags = flags_relleno;
  dl->PopClipRect();
  if (std::getenv("DBZ3_TEST_VISTA_VERTICES"))
    REXLOG_INFO("dbz3 vista R18: frame={} modelo={} trozos={} vertices={} indice={} tandas={} borde={}",
                ImGui::GetFrameCount(), m.malla.tris.size(), escena.Cuantos(), dl->VtxBuffer.Size,
                dl->_VtxCurrentIdx, escena.Tandas(), toon.borde);
  return true;
}

template<class Matriz>
const dbz3::ps2::Malla& PosarMalla(const Modelo3D& m, dbz3::ps2::Malla& tmp, Matriz matriz,
                                 size_t omitir_desde = 0, size_t omitir_hasta = 0) {
  const auto& src = m.malla.tris;
  tmp.tris.resize(src.size() - (omitir_hasta - omitir_desde));
  for (size_t i = 0; i < tmp.tris.size(); ++i) {
    const size_t j = i < omitir_desde ? i : i + (omitir_hasta - omitir_desde);
    tmp.tris[i] = src[j];
    for (int k = 0; k < 3; ++k) {
      const float* r = matriz(m.Hueso(j * 3 + size_t(k)));
      auto& p = tmp.tris[i].p[k];
      auto& n = tmp.tris[i].n[k];
      const dbz3::ps2::V3 q = p, v = n;
      p = {r[0] * q.x + r[1] * q.y + r[2] * q.z + r[3], r[4] * q.x + r[5] * q.y + r[6] * q.z + r[7],
           r[8] * q.x + r[9] * q.y + r[10] * q.z + r[11]};
      n = {r[0] * v.x + r[1] * v.y + r[2] * v.z, r[4] * v.x + r[5] * v.y + r[6] * v.z, r[8] * v.x + r[9] * v.y + r[10] * v.z};
    }
  }
  return tmp;
}

// Los clips sin bucle esperan 1 s en su último cuadro y vuelven a empezar.
const dbz3::ps2::Malla& MallaCuadro(const Modelo3D& m, int tipo, double t, bool mantener_final = false) {
  const auto a = std::find_if(m.anims.begin(), m.anims.end(), [&](const Modelo3D::Anim& x) { return x.tipo == tipo; });
  const size_t nv = m.hueso16.empty() ? m.hueso.size() : m.hueso16.size();
  if (a == m.anims.end() || nv != m.malla.tris.size() * 3) return m.malla;
  const double c = std::max(t, 0.0) * a->fps;
  const int f = a->bucle ? int(std::fmod(c, a->cuadros)) : mantener_final ? int(std::min(c, double(a->cuadros - 1)))
                            : std::min(int(std::fmod(c, a->cuadros + int(a->fps))), a->cuadros - 1);
  const float* M = a->m.data() + size_t(f) * size_t(m.nhuesos) * 12;
  static dbz3::ps2::Malla tmp;
  PosarMalla(m, tmp, [M](uint32_t b) { return M + size_t(b) * 12; });
  // La simulación del juego no está en el banco ANI1. La fila superior sigue
  // sus anclas. El bajo tiene inercia, con una onda continua por costura UV.
  for (uint32_t i : m.manto) {
    auto& tri = tmp.tris[i];
    for (int k = 0; k < 3; ++k) {
      const auto uv = tri.uv[k];
      const float v = std::clamp(uv.y, 0.f, 1.f);
      const float fase = float(std::fmod(t, 6.283185307)) * 3.f - 3.2f*v + 1.6f*uv.x;
      const float amp = m.alto * .021f * v*v;
      const float seno = std::sin(fase), coseno = std::cos(fase);
      tri.p[k].x += amp * .31f * coseno;
      tri.p[k].y += amp * .18f * (1.f + seno);
      tri.p[k].z -= amp * (1.f + seno);
      auto& n = tri.n[k];
      n.y += n.z * .04f * v * (2.f*(1.f+seno) - 3.2f*v*coseno);
      n.x += n.z * .054f * v*v*coseno;
      const float d = std::max(1e-6f, std::sqrt(n.x*n.x + n.y*n.y + n.z*n.z));
      n = {n.x/d, n.y/d, n.z/d};
    }
  }
  return tmp;
}

// ---------------------------------------------------------------------------------------------------------------------
// Piezas de dibujo comunes
// ---------------------------------------------------------------------------------------------------------------------
void Fondo(ImDrawList* dl, const S::Area& a, float x0, float y0, float x1, float y1, int alfa = 225) {
  dl->AddRectFilled(a.At(x0 + 10, y0 + 10), a.At(x1 - 10, y1 - 10), IM_COL32(10, 22, 52, alfa), 10 * a.s);
}
void Marco(ImDrawList* dl, const S::Area& a, float x0, float y0, float x1, float y1, int alfa = 225) {
  Fondo(dl, a, x0, y0, x1, y1, alfa);
  S::Frame(dl, a.At(x0, y0), a.At(x1, y1), a.s);
}
void Texto(ImDrawList* dl, const S::Area& a, float x, float y, float tam, const std::string& s, bool sel, bool off,
           float max_w = 0) {
  S::MenuTextB3(dl, a.At(x, y), tam * a.s, s.c_str(), sel, off, max_w * a.s);
}
void Cara(ImDrawList* dl, const S::Area& a, int id, float x, float y, float h, int alfa = 255) {
  S::Pic p = S::Img(("caras_cab/" + Num(id)).c_str());
  if (!p) p = S::Img(("retratos/" + Num(id)).c_str());
  if (p) {
    const float w = h * p.w / std::max(p.h, 1.0f);
    S::DrawPic(dl, p, a.At(x - w * 0.5f, y - h * 0.5f), a.At(x + w * 0.5f, y + h * 0.5f), ImVec4(0, 0, 0, 0),
               IM_COL32(255, 255, 255, alfa));
  }
}
// Color de la muestra: h tono, s y v de -100..100 alrededor de la mitad [H] (los rangos de UT no estan medidos).
ImU32 ColorHsv(const C::Hsv& c, int alfa = 255) {
  if (c.h == 0 && c.s == 0 && c.v == 0) return IM_COL32(120, 120, 128, alfa);   // "Original": el color del traje
  float r, g, b;
  ImGui::ColorConvertHSVtoRGB(float(c.h % 360) / 360.0f, std::clamp(0.55f + c.s / 222.0f, 0.0f, 1.0f),
                              std::clamp(0.6f + c.v / 250.0f, 0.0f, 1.0f), r, g, b);
  return IM_COL32(int(r * 255), int(g * 255), int(b * 255), alfa);
}
void Muestra(ImDrawList* dl, const S::Area& a, float x0, float y0, float x1, float y1, ImU32 col) {
  dl->AddRectFilled(a.At(x0, y0), a.At(x1, y1), col, 4 * a.s);
  dl->AddRect(a.At(x0, y0), a.At(x1, y1), IM_COL32(20, 10, 0, 255), 4 * a.s, 0, 2.5f * a.s);
  dl->AddRect(a.At(x0 - 2, y0 - 2), a.At(x1 + 2, y1 + 2), IM_COL32(255, 190, 70, 255), 5 * a.s, 0, 1.5f * a.s);
}

// ---------------------------------------------------------------------------------------------------------------------
// Create / Edit
// ---------------------------------------------------------------------------------------------------------------------
bool g_edit = false;
int g_fila = 0, g_boton = 0, g_panel = -1, g_canal = 0;
C::Hsv g_panel_antes;
C::Hsv g_panel_texcol;   // editar en el panel; confirmar de una vez para no cambiar la clave durante la edición
C::Heroe g_antes;
int g_traje_antes = 0;
float g_giro = 0;          // giro de la vista previa (en tiras: 0..N)
double g_giro_mano = -1e9;  // ultima vez que se giro a mano (el giro automatico espera 3 s)
double g_t_ant = 0;

const char* const kLogos[][2] = {{"Ninguno", "None"},           {"Tortuga (Kame)", "Turtle"},
                                 {"Rey Kaio", "King Kai"},       {"Capsule Corp.", "Capsule Corp."},
                                 {"Patrulla Roja", "Red Ribbon"}, {"Majin", "Majin"},
                                 {"Kaio-shin", "Supreme Kai"},   {"Patrulla Galáctica", "Galactic Patrol"}};
constexpr int kNumLogos = int(std::size(kLogos));
// donantes nativos sin XV2 (= PELOS_NATIVOS de mod center hd/cac/vista_heroe.py)
// "" = sin donante nativo perfecto: 1.5.5 solo ofrece los que comparten la cabeza de Goku (el resto flotaba o se deformaba, 24/10)
// 25/10: con la calva completa (vista_heroe._calva: craneo y cuello de Krilin) Bardock, Trunks y Goten ya no dejan ver la cara
// por la nuca ni huecos en el cuello: entran
// 25/10: + Yamcha (corto y largo) y Krilin con pelo (traje alternativo)
const char* const kPelosNativos[] = {"", "Goku", "Vegeta", "Bardock", "Gohan (Cell)", "Goku niño", "Trunks", "Goten",
                                     "Yamcha", "Yamcha (largo)", "Krilin"};   // 25/10: Krilin (10) vuelve: con la escala por los ojos encaja (medido 0,92-0,95)
// 25/10: tipos de rostro (= vista_heroe.py ROSTROS; Heroe::cara): la cara de un personaje de B3 en todas sus expresiones,
// o un rostro propio (ojos reales de B3 con otro gesto). Las cejas siguen al color del pelo; en Super Saiyan manda el juego
constexpr std::pair<int, const char*> kPelosCac2[] = {{75, "ANDROID No.17"}, {80, "ANDROID No.18"}};
bool PeloComunCac2() { return REXCVAR_GET(dbz3_heroe_ui_nueva) && H::PeloCac2(); }
bool DonantesPeloCac2() { return H::Cuerpo() == 0 && H::Traje() == 0; }
const char* const kRostros[][2] = {{"Del cuerpo", "Body's own"},          {"Goku", "Goku"},
                                   {"Vegeta", "Vegeta"},                   {"Gohan", "Gohan"},
                                   {"Gohan joven", "Young Gohan"},         {"Trunks", "Trunks"},
                                   {"Bardock", "Bardock"},                 {"Yamcha", "Yamcha"},
                                   {"Ten Shin Han", "Tien Shinhan"},       {"Tipo A: confiado", "Type A: confident"},
                                   {"Tipo B: desafiante", "Type B: defiant"}, {"Tipo C: sereno", "Type C: calm"},
                                   {"Tipo D: feroz", "Type D: fierce"},     {"Tipo E: burlón", "Type E: smug"}};
constexpr int kNumRostros = int(std::size(kRostros));
constexpr int kNumPelos = 11;   // pelos UT del catalogo (mod center hd/cac/piezas_cac.toml: hair_000_01..hair_008_01 + base)

struct DonanteB3 {
  int fid = -1;
  std::string nombre;
  std::string aprobada_en;   // CAC-05: los "cuerpo_traje" (ademas de 0_0) donde un juez aprobo la pieza (texto del array)
  bool aprobada = false;
};
constexpr const char* kB3ZonaEs[5] = {"Torso", "Piernas", "Guantes", "Botas", "Accesorio"};   // CAC-07a: + accesorio
constexpr const char* kB3ZonaEn[5] = {"Torso", "Legs", "Gloves", "Boots", "Accessory"};

std::string JsonCadena(const std::string& obj, const char* clave) {
  const std::string marca = std::string("\"") + clave + "\"";
  size_t p = obj.find(marca);
  if (p == std::string::npos || (p = obj.find(':', p + marca.size())) == std::string::npos) return {};
  while (++p < obj.size() && std::isspace(static_cast<unsigned char>(obj[p]))) {}
  if (p >= obj.size() || obj[p] != '"') return {};
  std::string out;
  for (++p; p < obj.size(); ++p) {
    if (obj[p] == '"') return out;
    if (obj[p] == '\\' && p + 1 < obj.size()) {
      const char c = obj[++p];
      out += c == 'n' ? '\n' : c == 'r' ? '\r' : c == 't' ? '\t' : c;
    } else {
      out += obj[p];
    }
  }
  return {};
}
bool JsonVerdadero(const std::string& obj, const char* clave) {   // DS144: el valor exacto de "ok", no un ": true" posterior
  const std::string marca = std::string("\"") + clave + "\"";
  size_t p = obj.find(marca);
  if (p == std::string::npos || (p = obj.find(':', p + marca.size())) == std::string::npos) return false;
  while (++p < obj.size() && std::isspace(static_cast<unsigned char>(obj[p]))) {}
  return obj.compare(p, 4, "true") == 0;
}
const std::array<std::vector<DonanteB3>, 5>& CatalogoDonantesB3() {
  static const auto todos = [] {
    std::array<std::vector<DonanteB3>, 5> out;
    const fs::path path = Juego() / "mod center hd" / "cac" / "piezas_b3_base.json";
    std::ifstream f(path, std::ios::binary);
    if (!f) {
      REXLOG_WARN("dbz3 heroe: falta el catalogo de piezas B3 {} (se conserva Base)", path.string());
      return out;
    }
    const std::string json((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    constexpr const char* zonas[] = {"torso", "piernas", "guantes", "botas", "accesorios"};
    for (int z = 0; z < 5; ++z) {
      const std::string key = std::string("\"") + zonas[z] + "\"";
      size_t p = json.find(key);
      if (p == std::string::npos || (p = json.find('[', p + key.size())) == std::string::npos) continue;
      int depth = 0;
      bool quoted = false, escaped = false;
      size_t end = p;
      for (; end < json.size(); ++end) {
        const char c = json[end];
        if (quoted) {
          if (escaped) escaped = false;
          else if (c == '\\') escaped = true;
          else if (c == '"') quoted = false;
          continue;
        }
        if (c == '"') quoted = true;
        else if (c == '[') ++depth;
        else if (c == ']' && --depth == 0) break;
      }
      if (end >= json.size()) continue;
      const std::string arr = json.substr(p + 1, end - p - 1);
      size_t q = 0;
      while ((q = arr.find('{', q)) != std::string::npos) {
        const size_t start = q++;
        int obj_depth = 1;
        quoted = escaped = false;
        for (; q < arr.size() && obj_depth; ++q) {
          const char c = arr[q];
          if (quoted) {
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') quoted = false;
          } else if (c == '"') quoted = true;
          else if (c == '{') ++obj_depth;
          else if (c == '}') --obj_depth;
        }
        if (obj_depth) break;
        const std::string obj = arr.substr(start, q - start);
        // El catálogo de capas es libre; las piezas guiadas conservan su filtro de aprobación.
        const bool aprobada = z == 4 ? obj.find("\"aprobada_en\"") != std::string::npos
                                    : JsonCadena(obj, "validacion_visual") == "perfecto" && JsonVerdadero(obj, "ok");
        const std::string fid_txt = obj.substr(obj.find("\"fid\"") == std::string::npos ? obj.size() : obj.find("\"fid\""));
        const size_t colon = fid_txt.find(':');
        if (colon == std::string::npos) continue;
        try {
          const int fid = std::stoi(fid_txt.substr(colon + 1));
          const std::string name = JsonCadena(obj, "nombre");
          std::string en;   // CAC-05: "aprobada_en": ["7_0", ...] (sin el campo: solo Goku traje 1, como antes)
          if (size_t a = obj.find("\"aprobada_en\""); a != std::string::npos)
            if (size_t i = obj.find('[', a), j = obj.find(']', a); i != std::string::npos && j != std::string::npos && i < j)
              en = obj.substr(i, j - i + 1);
          if (fid >= 0 && !name.empty()) out[size_t(z)].push_back({fid, name, en, aprobada});
        } catch (...) {
        }
      }
    }
    return out;
  }();
  return todos;
}

std::vector<DonanteB3> LeerDonantesB3(const std::string& zona) {
  constexpr const char* zonas[] = {"torso", "piernas", "guantes", "botas", "accesorios"};
  for (int z = 0; z < 5; ++z) {
    if (zona != zonas[z]) continue;
    std::vector<DonanteB3> out;
    for (const DonanteB3& p : CatalogoDonantesB3()[size_t(z)])
      if (p.aprobada) out.push_back(p);
    return out;
  }
  return {};
}

// 1.5.5: torso/piernas/guantes/botas B3 ocultos hasta adaptarlos al cuerpo (salian negros, despegados o deformes: hojas 24/10)
// 25/10: injerto nuevo (huesos sin estirar, textura exclusiva, rampa cocida, bordes soldados) y catalogo revisado: visibles
constexpr bool kPiezasB3Listas = true;
bool PiezasB3UI() {
  // Las piezas propias del Arcosiano dependen del cuerpo elegido; tener XV2
  // habilitado para otros cuerpos no debe ocultar estos seis selectores.
  const bool raza_b3 = dbz3::razas_b3::Familia(H::Cuerpo()) != 0;
  return kPiezasB3Listas && !g_edit && !Xv2() && !CuerpoUT() && (raza_b3 || !H::Xv2PiezasActivas());
}
bool ArcosianoUI() { return PiezasB3UI() && (H::Cuerpo() == 27 || H::Cuerpo() == 38); }
int RazaB3UI() { return PiezasB3UI() ? dbz3::razas_b3::Familia(H::Cuerpo()) : 0; }
int FamPropia() { return dbz3::piezas_raza::FamiliaPropia(RazaB3UI(), H::Cuerpo()); }   // CACPIEZAS: Buu gordo sin Espalda
// RazaB3UI sólo existe en Traje. En Rostro se edita la misma pieza de
// cabeza: el montador de estas razas no consume los peinados humanos.
int PeinadoRaza() {
  if (!g_edit || !REXCVAR_GET(dbz3_cac_piezas_raza) || dbz3::razas_b3::Experimental()) return 0;
  const int id = H::Cuerpo();
  return dbz3::piezas_raza::FamiliaPropia(dbz3::razas_b3::Familia(id), id);
}
int NumPropiasRaza() { return RazaB3UI() && REXCVAR_GET(dbz3_cac_piezas_raza) ? dbz3::piezas_raza::Numero(FamPropia()) : 0; }
namespace MO = dbz3::cac::mod20;
const MO::Catalogo& Banco20() { return MO::Para(H::Cuerpo(),H::Traje()); }
const char* AvisoBanco20(const char* falta) { return MO::RegionUS() ? falta : MO::AvisoRegion(); }
bool Activo20() { return MO::Habilitado() && !C::Slot(C::SlotActivo()).mod20.empty(); }
bool ConTaller25();
bool ColoresTaller25();
bool Colores20() {
  if (ConTaller25()) return ColoresTaller25();
  if (!Activo20()) return true;
  const auto& c = Banco20();
  for (int i=1; i<=4; ++i)
    if (c.Tinte(C::Slot(C::SlotActivo()).mod20,i)) return true;
  return false;
}
int NumPiezasB3() {
  if (g_edit) return 0;
  if (Activo20()) return 7;
  const int modelo = MO::Previsto(H::Cuerpo(),H::Traje()) && C::Slot(C::SlotActivo()).cac100.empty();
  if (!PiezasB3UI()) return modelo;
  if (RazaB3UI()) return modelo + dbz3::razas_b3::Numero(RazaB3UI()) + NumPropiasRaza();
  return modelo + 5 + (REXCVAR_GET(dbz3_heroe_capas) ? C::kNumCapas : 0);
}
int Grupo20(int f) {
  if (!MO::Habilitado()) return -1;
  if (!Activo20() && !Banco20()) {
    return !g_edit && MO::Previsto(H::Cuerpo(),H::Traje()) && C::Slot(C::SlotActivo()).cac100.empty()
               && f==4+NumPiezasB3() ? MO::Modelo : -1;
  }
  return MO::Fila(Banco20(),C::Slot(C::SlotActivo()),g_edit,f,4+NumPiezasB3());
}
int ZonaB3Fila(int fila) {
  // La fila del modelo no es una capa adicional ni un índice de pieza B3.
  return fila >= 5 && fila < 5 + NumPiezasB3() && Grupo20(fila)<0 ? fila - 5 : -1;
}
// CAC-07: la fila "Quitar pieza" va tras las piezas (Create de los cuerpos de B3); Logo y Scouter bajan una
int FilaQuitar() { return !g_edit && !Xv2() && !CuerpoUT() ? 1 : 0; }
// CAC-16: «Mechon» tras «Quitar pieza»: recorre los mechones de las capas (los ids 64.. de la vista) y A quita o devuelve el elegido
int FilaMechon() { return FilaQuitar() && !RazaB3UI() && PiezasB3UI() && REXCVAR_GET(dbz3_heroe_capas) ? 1 : 0; }
// CAC-17: «Textura» y «Entrada» tras «Mechon»: el color de cada entrada de paleta de cada textura del traje (ficha texcol)
int FilaTc() { return FilaQuitar() && (!RazaB3UI() || H::Materiales17()) && PiezasB3UI() ? 2 : 0; }
int InicioTc() { return 5 + NumPiezasB3() + FilaQuitar() + FilaMechon(); }
bool EsFilaTex(int f) { return FilaTc() && f == InicioTc(); }
bool EsFilaEnt(int f) { return FilaTc() && f == InicioTc() + 1; }
int FilaLogo() { return 5 + NumPiezasB3() + FilaQuitar() + FilaMechon() + FilaTc(); }
bool EsFilaQuitar(int f) { return FilaQuitar() && f == 5 + NumPiezasB3(); }
bool EsFilaMechon(int f) { return FilaMechon() && f == 6 + NumPiezasB3(); }
// PIEZAS33: cada pieza vale solo en los "cuerpo_traje" de su "aprobada_en" (mismo sexo y talla, sin restos ni huecos
// medidos; Goku ya no los admite todos); el montaje aplica la misma regla.
std::vector<DonanteB3> OpcionesB3(int zona) {
  constexpr const char* zonas[] = {"torso", "piernas", "guantes", "botas", "accesorios"};
  const std::string clave = "\"" + std::to_string(H::Cuerpo()) + "_" + std::to_string(H::Traje()) + "\"";
  std::vector<DonanteB3> out;
  for (const DonanteB3& p : LeerDonantesB3(zonas[std::clamp(zona, 0, 4)]))
    if (p.aprobada_en.find(clave) != std::string::npos) out.push_back(p);
  return out;
}
int& PiezaB3(C::Heroe& h, int zona) { return zona < 4 ? h.b3_piezas[zona] : h.b3_accesorio; }   // CAC-07a
// CAC-15 «Libre»: cada Capa = (luchador, parte) con izquierda/derecha; el luchador sale del catalogo de piezas (todos los
// modelos de cuerpo de B3) mas las formas Super Saiyan (sus pelos). La parte: 0 pelo, 1 torso, 2 armadura, 3 accesorios
// (= CAPA_PARTES de vista_heroe.py; la ficha lleva capaN=FID:PARTE).
constexpr const char* kCapaParteEs[4] = {"pelo", "torso", "armadura", "accesorios"};
constexpr const char* kCapaParteEn[4] = {"hair", "torso", "armor", "accessories"};
// Entradas exclusivamente de pelo. La ficha conserva el FID del AFS, nunca un índice del menú.
constexpr std::pair<int, const char*> kCapasPeloR23[] = {{307, "Gotenks (SSJ3)"}};
bool CapasPeloR23UI() { return H::Cuerpo() == 0 && H::Traje() == 0; }
const std::vector<DonanteB3>& LuchadoresCapa() {
  static const std::vector<DonanteB3> lst = [] {
    std::vector<DonanteB3> v;
    std::set<int> vistos;
    const std::pair<int, const char*> extra[] = {{266, "Goku (SSJ)"},    {267, "Goku (SSJ2)"},  {268, "Goku (SSJ3)"},
                                                 {417, "Vegeta (SSJ)"}, {419, "Vegeta (SSJ2)"}, {391, "Trunks (SSJ)"},
                                                 {236, "Gohan (SSJ)"},  {237, "Gohan (SSJ2)"},  {299, "Goten (SSJ)"}};
    for (const auto& [fid, nombre] : extra) {
      DonanteB3 d;
      d.fid = fid, d.nombre = nombre;
      if (vistos.insert(fid).second) v.push_back(d);
    }
    for (const auto& zona : CatalogoDonantesB3())
      for (const DonanteB3& d : zona)
        if (vistos.insert(d.fid).second) v.push_back(d);
    return v;
  }();
  return lst;
}
std::string NombreCapa(const C::Capa& c) {
  if (c.fid < 0) return T::T("Ninguna", "None");
  std::string n = std::to_string(c.fid);
  for (const DonanteB3& d : LuchadoresCapa())
    if (d.fid == c.fid) n = d.nombre;
  const int p = std::clamp(c.parte, 0, 3);
  if (p == 0)
    for (const auto& [fid, nombre] : kCapasPeloR23)
      if (fid == c.fid) n = nombre;
  return n + " · " + T::T(kCapaParteEs[p], kCapaParteEn[p]);
}
void MoverCapa(C::Heroe& h, int i, int dir) {
  const auto& lst = LuchadoresCapa();
  const int fin = 1 + int(lst.size()) * 4;
  const int n = fin + (CapasPeloR23UI() ? int(std::size(kCapasPeloR23)) : 0);
  C::Capa& c = h.capas[i];
  int cur = 0;
  for (size_t k = 0; k < lst.size(); ++k)
    if (lst[k].fid == c.fid) cur = 1 + int(k) * 4 + std::clamp(c.parte, 0, 3);
  if (CapasPeloR23UI() && c.parte == 0)
    for (size_t k = 0; k < std::size(kCapasPeloR23); ++k)
      if (kCapasPeloR23[k].first == c.fid) cur = fin + int(k);
  // 29/11 (veredicto CACPIEZAS): pelo 394 de Trunks del futuro rechazado (coleta despegada, nuca con piel): se salta
  constexpr int kPelosRechazados[] = {394};
  // PIEZAS33: capa de torso, armadura o accesorios, solo de cuerpos compatibles
  const auto torsos = OpcionesB3(0), accesorios = OpcionesB3(4);
  auto rechazado = [&](int k) {
    if (k <= 0 || k >= fin) return false;
    if (const int parte = (k - 1) % 4; parte != 0) {
      const auto& vale = parte == 3 ? accesorios : torsos;
      return std::none_of(vale.begin(), vale.end(),
                          [&](const DonanteB3& d) { return d.fid == lst[size_t((k - 1) / 4)].fid; });
    } else if (H::Cuerpo() == 33) return true;   // PIEZAS33: sobre Cell un pelo ajeno se lleva parte de la cabeza
    return std::find(std::begin(kPelosRechazados), std::end(kPelosRechazados), lst[size_t((k - 1) / 4)].fid) !=
           std::end(kPelosRechazados);
  };
  cur = (cur + dir + n) % n;
  for (int guard = 0; rechazado(cur) && guard < n; ++guard) cur = (cur + (dir < 0 ? -1 : 1) + n) % n;
  c = cur == 0 ? C::Capa{} : cur >= fin ? C::Capa{kCapasPeloR23[size_t(cur - fin)].first, 0}
                                       : C::Capa{lst[size_t((cur - 1) / 4)].fid, (cur - 1) % 4};
  if (c.fid >= 0) {
    auto zona = [](int parte) { return parte == 2 ? 1 : parte; };
    for (auto& anterior : h.capas)
      if (&anterior != &c && zona(anterior.parte) == zona(c.parte)) anterior = {};
    if (c.parte == 0) { h.pelo = 0; h.pelo_fid_cac2 = -1; }
    else if (c.parte == 3) h.b3_accesorio = -1;
    else { h.b3_piezas[0] = -1; h.ropa = 0; }
  }
  REXLOG_INFO("dbz3 heroe: Capa {} = {}", i + 1, NombreCapa(c));
}
std::string NombrePiezaB3(int zona, int fid) {
  if (fid < 0) return T::T("Base", "Base");
  for (const DonanteB3& p : OpcionesB3(zona))
    if (p.fid == fid) return p.nombre;
  return T::T("Base", "Base");
}
void MoverPiezaB3(C::Heroe& h, int zona, int dir) {
  if (zona >= 5 && !RazaB3UI()) return MoverCapa(h, zona - 5, dir);   // CAC-15: filas Capa 1-4
  if (const int raza = RazaB3UI(); raza && zona >= dbz3::razas_b3::Numero(raza)) {   // CACPIEZAS
    const int k = zona - dbz3::razas_b3::Numero(raza);
    const int fp = FamPropia();
    dbz3::piezas_raza::Cambiar(fp, h.orig, k, dir);
    REXLOG_INFO("dbz3 heroe: pieza propia {} = {} (orig {} {} {} {})", dbz3::piezas_raza::ZonaDe(fp, k).en,
                dbz3::piezas_raza::Nombre(fp, h.orig, k, true), h.orig[0], h.orig[1], h.orig[2], h.orig[3]);
    return;
  }
  if (const int raza = RazaB3UI()) {
    dbz3::razas_b3::Cambiar(raza, h.b3_piezas, zona, dir);
    REXLOG_INFO("dbz3 heroe: pieza B3 nativa {} = {}", dbz3::razas_b3::Etiqueta(raza, zona, false),
                dbz3::razas_b3::Nombre(raza, h.b3_piezas, zona));
    return;
  }
  const auto opts = OpcionesB3(zona);
  const int actual = PiezaB3(h, zona);
  int cur = 0;
  for (size_t i = 0; i < opts.size(); ++i)
    if (opts[i].fid == actual) cur = int(i) + 1;
  const int n = int(opts.size()) + 1;
  cur = (cur + dir + n) % n;
  PiezaB3(h, zona) = cur == 0 ? -1 : opts[size_t(cur - 1)].fid;
  if (cur) for (auto& c : h.capas)
    if ((zona == 0 && (c.parte == 1 || c.parte == 2)) || (zona == 4 && c.parte == 3)) c = {};
  REXLOG_INFO("dbz3 heroe: pieza B3 {} = {}", kB3ZonaEn[zona], NombrePiezaB3(zona, PiezaB3(h, zona)));
}

// Scouter nativo (1/11): draw propio con el material del modelo 281 (vista_heroe.py SCOUTER_NATIVO_ACTIVO). Es la ultima
// fila de Create; los botones y la navegacion comparten este recuento. Si se apaga alli, volver a 7 en Create.
REXCVAR_DEFINE_BOOL(dbz3_cac2_formas, true, "DBZ3/Mods", "CaC: browse mounted native forms with the controller");
bool FilaFormaActiva() { return REXCVAR_GET(dbz3_heroe_ui_nueva) && REXCVAR_GET(dbz3_cac2_formas) && !CuerpoUT(); }
int g_forma_cac2 = 0;
std::array<int, 8> g_caps_cac2{};  // -1: sin modelo/capsula anunciados; 0 = forma sin capsula
std::string g_estado_forma_cac2;
REXCVAR_DEFINE_BOOL(dbz3_cac2_reset_color, true, "DBZ3/Mods", "CaC: restore cosmetic colors without changing parts");
bool ResetColoresCac2() {
  return REXCVAR_GET(dbz3_heroe_ui_nueva) && REXCVAR_GET(dbz3_cac2_reset_color) && !CuerpoUT();
}
bool FilaFotoActiva() { return REXCVAR_GET(dbz3_heroe_ui_nueva) && H::FotoCac2(); }
bool FilaPosturaActiva() { return REXCVAR_GET(dbz3_heroe_ui_nueva) && H::PosturaCac18(); }
// CAC_XP_POSES: pose de pie elegible (animaciones nativas de B3 de la vista: guardia, relajada = malla quieta, victoria, carga de ki).
// Parte de la ficha (pose_espera) y se aplica donde se ve al heroe fuera de combate: creador y resultado del Heroe.
REXCVAR_DEFINE_BOOL(dbz3_cac_pose_espera, false, "DBZ3/Mods", "CaC: choose the standing pose (native B3 animations) of the hero outside combat");
REXCVAR_DEFINE_BOOL(dbz3_heroe_xp_figura, true, "DBZ3/Mods", "Hero: show the created character in 3D on the result screen instead of the fixed host art");
bool FilaPoseActiva() { return REXCVAR_GET(dbz3_heroe_ui_nueva) && REXCVAR_GET(dbz3_cac_pose_espera) && !CuerpoUT(); }
constexpr int kTiposPose[4] = {0, -1, 4, 3};   // tipo de kAnimsVista de cada pose (-1: sin animacion, la pose quieta de la malla)
bool g_pose_sync = false;
std::string NombrePose(int p) {
  switch (p) {
    case 1: return T::T("Relajada", "Relaxed");
    case 2: return T::T("Victoria", "Victory");
    case 3: return T::T("Carga de ki", "Ki charge");
    default: return T::T("Guardia", "Guard stance");
  }
}
REXCVAR_DEFINE_BOOL(dbz3_cac_deshacer_aleatorio, true, "DBZ3/Mods", "CaC: randomize with compatible native B3 HD parts");
bool FilaAleatorioActiva() {
  return REXCVAR_GET(dbz3_cac_deshacer_aleatorio) && REXCVAR_GET(dbz3_heroe_ui_nueva) && PiezasB3UI() &&
         (!RazaB3UI() || !dbz3::razas_b3::Experimental());
}
int Filas() { return 3 + int(FilaFotoActiva()) + int(FilaPosturaActiva()) + int(FilaPoseActiva()) + int(FilaFormaActiva()) + int(FilaAleatorioActiva()) + (Xv2() ? 14 : CuerpoUT() ? (g_edit ? 3 : 6) : 7 + NumPiezasB3() + FilaQuitar() + FilaMechon() + FilaTc()); }
// 8/11: la fila «Scouter» de Create esta OCULTA (era la 8.a) hasta que salga el cristal (TANDA3_SCOUTER.md); el codigo y la ficha se conservan.   // la ultima: la de los botones
REXCVAR_DEFINE_BOOL(dbz3_cac2_pestanas, true, "DBZ3/Mods", "CaC: category tabs in Create/Edit");
bool PestanasCac2() { return REXCVAR_GET(dbz3_heroe_ui_nueva) && (Pantallas100() || REXCVAR_GET(dbz3_cac2_pestanas)) && !CuerpoUT(); }
bool Editor100() { return Pantallas100() && !CuerpoUT(); }
namespace Z = dbz3::heroe::cac100;
namespace T25 = dbz3::cac::taller25;
// Una confirmación vale solo para la vista exacta que se pidió. El modelo
// se genera fuera del hilo de dibujo y puede tardar varios segundos.
struct EsperaModelo25 {
  double limite = 0, comprobar = 0;
  bool Activa() const { return limite > 0; }
};
struct Sesion100 {
  T25::Indice indice25;
  C::Hsv borrador25{};
  std::string tintes25_antes;
  EsperaModelo25 confirmar_tinte;
  std::string zona25_estado;
  Z::Sesion inicio{};
  std::string aspecto, aviso;
  std::vector<Z::Entrada> plantillas;
  std::vector<C::Hsv> recientes;
  int salida = -1, reciente = 0;
} g_z;
bool TieneOpciones100(int f);
bool Plantilla100(int f);
bool EsGaleria100(int f);
void Nombrar100(int f, std::string& et, std::string& val);
int g_tab_cac2 = 0;
constexpr const char* kTabsCac2[][2] = {{"Traje", "Costume"}, {"Colores", "Colors"}, {"Rostro", "Face"}, {"Recetas", "Recipes"}};
int FilaBotones() { return Filas() - 1; }
bool Fila25(int f) {
  return Editor100() && !g_edit && g_tab_cac2==0 && g_z.indice25.presente && f==FilaBotones()+1;
}
const T25::Modelo* Identidad25(const C::Heroe& h) {
  if (!g_z.indice25.presente || !MO::VinculoTaller(h.taller20) || h.mod20.empty()) return nullptr;
  const auto* m=g_z.indice25.Buscar(std::string_view(h.taller20).substr(0,64));
  return m && m->cuerpo==H::Cuerpo() && m->receta==h.taller20.substr(65) ? m : nullptr;
}
C::Heroe& Ficha() { return C::SlotEditable(C::SlotActivo()); }
constexpr int kPrimeraFilaTinte25=400;
constexpr int kFilaTalla=300;   // identificador propio, como los tintes: no mueve las filas de la ficha
bool FilaCola31(int f) {
  return !g_edit && Grupo20(f)==MO::Cola && Ficha().mod20.starts_with("1:saiyan:");
}
bool ConCola31(const C::Heroe& h) {
  return h.cola31<0 ? h.mod20.find(":castana:")!=std::string::npos : h.cola31==1;
}
bool FilaTalla(int f) { return f==kFilaTalla && Editor100() && !g_edit && g_tab_cac2==0; }
std::string NombreTalla(int t) { return t==1 ? "S" : t==2 ? "L" : "M"; }
bool ConTaller25() {
  return Editor100() && !MO::Taller(Ficha()).empty();
}
const std::vector<std::string>& ZonasTinte25() {
  static const std::vector<std::string> ninguna;
  const auto* m=ConTaller25() ? Identidad25(Ficha()) : nullptr;
  return m ? m->zonas : ninguna;
}
bool ColoresTaller25() { return !ZonasTinte25().empty(); }
std::string_view ZonaTinte25(int fila) {
  if (fila<kPrimeraFilaTinte25 || g_tab_cac2!=1) return {};
  const int i=fila-kPrimeraFilaTinte25;
  const auto& zonas=ZonasTinte25();
  return i>=0 && i<int(zonas.size()) ? zonas[i] : std::string_view{};
}
std::string NombreTinte25(std::string_view zona) {
  static constexpr const char* nombres[][3]={
      {"adorno","Adorno","Trim"},{"adornos","Adornos","Trim"},{"armadura","Armadura","Armor"},
      {"botas","Botas","Boots"},{"brazales","Brazales","Bracers"},{"capa","Capa","Cape"},{"casco","Casco","Helmet"},
      {"faja","Faja","Sash"},{"guantes","Guantes","Gloves"},{"mangas","Mangas","Sleeves"},
      {"mechas","Mechas","Hair streaks"},{"ojos","Iris","Irises"},{"panos","Paños","Cloth panels"},
      {"pantalon","Pantalón","Trousers"},{"panuelo","Pañuelo","Scarf"},
      {"pelo","Pelo","Hair"},{"piel","Piel","Skin"},{"placas","Placas","Plates"},{"torso","Torso","Top"}};
  for (const auto& n : nombres) if (zona==n[0]) return T::T(n[1],n[2]);
  return std::string(zona);
}
C::Hsv LeerTinte25(std::string_view zona) {
  const auto& h=Ficha();
  const auto colores=C::tintes25::Leer(h.tintes25,MO::Taller(h));
  if (colores) if (const auto it=colores->find(zona); it!=colores->end()) return it->second;
  return {};
}
void AplicarTinte25(std::string_view zona,const C::Hsv& c) {
  auto& h=Ficha();
  const auto clave=MO::Taller(h);
  if (auto colores=C::tintes25::Leer(h.tintes25,clave)) {
    (*colores)[std::string(zona)]=c;
    h.tintes25=C::tintes25::Escribir(clave,*colores);
  }
}
std::string Nombre25(const T25::Modelo& m) {
  const auto& f=T25::familias[m.familia];
  return std::string(T::T(f.es,f.en)) + (m.femenino ? T::T(" · Femenino"," · Female") : T::T(" · Masculino"," · Male"));
}
// CAC-10/20: filas comunes a Create/Edit; se añaden antes de los botones clásicos.
constexpr int kFilasReceta = 3;
int FilaReceta() { return FilaBotones() - kFilasReceta; }
int FilaUtilidadesCac2() { return FilaReceta() - int(FilaFotoActiva()) - int(FilaPosturaActiva()) - int(FilaPoseActiva()) - int(FilaFormaActiva()); }
bool EsFilaAleatorio(int f) { return FilaAleatorioActiva() && f == FilaUtilidadesCac2() - 1; }
bool EsFilaFormaCac2(int f) { return FilaFormaActiva() && f == FilaUtilidadesCac2(); }
bool EsFilaPoseCac(int f) { return FilaPoseActiva() && f == FilaUtilidadesCac2() + int(FilaFormaActiva()); }
bool EsFilaFotoCac2(int f) { return FilaFotoActiva() && f == FilaReceta() - 1; }
bool EsFilaPosturaCac18(int f) { return FilaPosturaActiva() && f == FilaReceta() - int(FilaFotoActiva()) - 1; }
int g_postura_hueso = 0, g_postura_eje = 1;
std::vector<std::string> PosturaHuesos() {
  static std::string anterior;
  static std::vector<std::string> huesos;
  const std::string args = ArgsVista(H::Cuerpo(), H::Traje());
  if (args != anterior) {
    std::ifstream in(Vistas() / (ClaveFicha(args) + ".malla.postura"));
    if (in) {
      anterior = args;
      huesos.clear();
      for (std::string h; in >> h;) huesos.push_back(std::move(h));
      if (g_postura_hueso >= int(huesos.size())) g_postura_hueso = 0;
    } else {
      const auto firma = [](const std::string& s) {
        const auto i = s.find(";postura18_estilo=");
        return s.substr(0, s.find(";partes=")) + (i == std::string::npos ? "" : s.substr(i));
      };
      if (firma(args) != firma(anterior)) return {};
    }
  }
  return huesos;
}
std::map<std::string, int> LeerGirosPostura(const C::Heroe& h) {
  std::map<std::string, int> giros;
  if (h.giro_pecho) giros["CHEST,1"] = h.giro_pecho;
  std::istringstream s(h.postura18);
  for (std::string t; std::getline(s, t, '|');) {
    const auto i = t.rfind(',');
    if (i != std::string::npos) {
      const int g = std::atoi(t.c_str() + i + 1);
      if (g >= -45 && g <= 45) giros[t.substr(0, i)] = g;
    }
  }
  return giros;
}
std::vector<int> FilasPestanaCac2() {
  std::vector<int> filas;
  if (g_tab_cac2==1 && ConTaller25()) {
    for (int i=0;i<int(ZonasTinte25().size());++i) filas.push_back(kPrimeraFilaTinte25+i);
    return filas;
  }
  for (int f = 0; f < FilaBotones(); ++f) {
    const int tab = f >= FilaUtilidadesCac2() ? 3 : g_edit ? 2 :
                    ((f >= 1 && f <= 4) || EsFilaTex(f) || EsFilaEnt(f)) ? 1 : 0;
    if (tab == g_tab_cac2 && (!Editor100() || TieneOpciones100(f))) filas.push_back(f);
  }
  // Mantener Traje como entrada y reunir los modelos antes de las prendas.
  // El orden del menú se comparte con el mando, sin cambiar los ID de la ficha.
  if (g_tab_cac2 == 0 && !g_edit && Editor100() && MO::Habilitado()) {
    const auto modelo = std::find_if(filas.begin(), filas.end(), [](int f) { return Grupo20(f) == MO::Modelo; });
    if (modelo != filas.end()) {
      const auto primero = filas.begin() + (filas.front() == 0 ? 1 : 0);
      if (modelo > primero) std::rotate(primero, modelo, modelo + 1);
    }
  }
  const auto cola=std::find_if(filas.begin(),filas.end(),FilaCola31);
  if (cola!=filas.end()) std::rotate(filas.begin(),cola,cola+1);
  if (FilaTalla(kFilaTalla)) filas.insert(filas.begin(),kFilaTalla);
  if (Fila25(FilaBotones()+1)) filas.insert(filas.begin(),FilaBotones()+1);
  if (Editor100() && g_tab_cac2 == 3 && Plantilla100(FilaBotones())) filas.insert(filas.begin(), FilaBotones());
  return filas;
}
int g_receta_sel = 0, g_nom_receta = -1, g_receta_armada = -1;
int g_lista_pend = 0;   // CAC-12: la lista pide al abrir el creador 1 = Compartir, 2 = Pegar codigo
bool g_codigo_pegar = false;
std::string g_codigo_clave, g_codigo_ficha, g_codigo_texto, g_receta_aviso;
std::string RecetaEtiqueta(int i) {
  return Num(i + 1) + "/" + Num(C::kMaxRecetas) + " · " + (H::RecetaLlena(i) ? H::RecetaNombre(i) : T::T("Vacío", "Empty"));
}
int NumBotones() { return REXCVAR_GET(dbz3_heroe_importar) ? 6 : 5; }   // Importar solo si el ajuste esta encendido
bool Plantilla100(int f) { return !g_z.plantillas.empty() && f == FilaBotones(); }
bool Cambios100() {
  const auto& h = Ficha();
  if (g_z.aspecto != H::ArgsReceta() || H::Nombre() != g_z.inicio.nombre || h.titulo != g_antes.titulo ||
      h.foto_yaw != g_antes.foto_yaw || h.foto_pose != g_antes.foto_pose || h.pose_espera != g_antes.pose_espera ||
      h.talla != g_antes.talla ||
      g_z.inicio.deseos != Z::Capturar().deseos) return true;
  for (int i = 0; i < C::kMaxRecetas; ++i)
    if (h.recetas[i].nombre != g_antes.recetas[i].nombre || h.recetas[i].ficha != g_antes.recetas[i].ficha) return true;
  for (int i = 0; i < C::kMaxFormasReceta; ++i)
    if (h.forma_receta[i] != g_antes.forma_receta[i] || h.forma_estallido[i] != g_antes.forma_estallido[i]) return true;
  return false;
}

// CAC-07 "Quitar pieza": una fila que recorre las tiras (draws) del traje. La elegida parpadea en la vista previa y A
// la oculta o la vuelve a mostrar; las ocultas no se pintan. Los bits valen para el cuerpo y traje con que se marcaron.
int g_parte = 0;
// Solo metadatos propios: la caché puede podar la malla entre dos cuadros.
struct TirasCreador {
  int base = 0;
  std::vector<int> mechones;
  int cuadro = -2;
  int ficha = -1, cuerpo = -1, traje = -1;
};
TirasCreador g_tiras_creador;
const TirasCreador& TirasActuales() {
  static const TirasCreador vacias;
  const auto& t = g_tiras_creador;
  return (t.cuadro >= ImGui::GetFrameCount() - 1 && t.ficha == C::SlotActivo() &&
          t.cuerpo == H::Cuerpo() && t.traje == H::Traje()) ? t : vacias;
}
bool g_parpadeo = false;                  // el cursor esta en la fila: la tira g_parte parpadea
int ClaveTraje() { return H::Cuerpo() * 100 + H::Traje(); }
int64_t Ocultas() {
  const C::Heroe& h = Ficha();
  return h.ocultar_de == ClaveTraje() ? h.ocultar : 0;
}
int NumTiras(const Modelo3D* m) {
  int n = 0;
  if (m)
    for (uint8_t t : m->tira)
      if (t < 64) n = std::max(n, t + 1);   // 64.. = mechones de capa (CAC-16), 255 = sin tira
  return n;
}
void AlternarParte() {
  C::Heroe& h = Ficha();
  if (h.ocultar_de != ClaveTraje()) h.ocultar = 0, h.ocultar_de = ClaveTraje();
  h.ocultar ^= int64_t{1} << g_parte;
  REXLOG_INFO("dbz3 heroe: Create: tira {} {}", g_parte, (h.ocultar >> g_parte & 1) ? "oculta" : "visible");
}
// CAC-16: mechones de capa. id de tira = 64 + 47 * (capa - 1) + mechon (vista_heroe.py TIRA_CAPA0 / TIRAS_POR_CAPA).
int g_parpadeo_mechon = -1;   // id de tira del mechon que parpadea (-1: ninguno)
int g_mechon = 0;   // posicion en la lista de mechones presentes en la vista
std::vector<int> Mechones(const Modelo3D* m) {
  std::vector<int> v;
  if (m)
    for (uint8_t t : m->tira)
      if (t >= 64 && t < 64 + 47 * C::kNumCapas) v.push_back(t);
  std::sort(v.begin(), v.end());
  v.erase(std::unique(v.begin(), v.end()), v.end());
  return v;
}
void GuardarTirasCreador(const Modelo3D* m) {
  g_tiras_creador = {NumTiras(m), Mechones(m), ImGui::GetFrameCount(), C::SlotActivo(), H::Cuerpo(), H::Traje()};
}
bool MechonQuitado(int id) {
  const int c = (id - 64) / 47, b = (id - 64) % 47;
  return c >= 0 && c < C::kNumCapas && (Ficha().capas[c].quitar >> b & 1);
}
void AlternarMechon() {
  const auto v = TirasActuales().mechones;
  if (v.empty()) return;
  const int id = v[size_t(std::min(g_mechon, int(v.size()) - 1))], c = (id - 64) / 47, b = (id - 64) % 47;
  Ficha().capas[c].quitar ^= int64_t{1} << b;
  REXLOG_INFO("dbz3 heroe: Create: mechon {} de la capa {} {}", b + 1, c + 1, MechonQuitado(id) ? "quitado" : "devuelto");
}
const dbz3::ps2::Malla& MallaConOcultas(const Modelo3D& m, const dbz3::ps2::Malla& base) {
  if (Activo20() && MO::BuscaEstiloHumano(Ficha().mod20)) return base;
  const int64_t ocultas = Ocultas();
  const bool parpadea = g_parpadeo && std::fmod(ImGui::GetTime(), 0.8) < 0.4;
  bool capas_q = false;   // CAC-16: algun mechon de capa quitado o parpadeando
  for (const C::Capa& c : Ficha().capas) capas_q |= c.fid >= 0 && c.quitar != 0;
  const int mech_parp = g_parpadeo_mechon >= 0 && std::fmod(ImGui::GetTime(), 0.8) < 0.4 ? g_parpadeo_mechon : -1;
  if ((!ocultas && !parpadea && !capas_q && mech_parp < 0) || m.tira.size() != base.tris.size()) return base;
  static dbz3::ps2::Malla tmp;
  tmp.tris.clear();
  for (size_t i = 0; i < base.tris.size(); ++i) {
    const int t = m.tira[i];
    if (t >= 64 && t != 255) {
      if (MechonQuitado(t) || t == mech_parp) continue;
    } else if (t != 255 && ((ocultas >> t & 1) || (parpadea && t == g_parte))) continue;
    tmp.tris.push_back(base.tris[i]);
  }
  return tmp;
}
// --- CAC-17: colores por entrada de textura ---------------------------------------------------------------------------
// vista_heroe.py escribe <clave>.texcol junto a la malla: una linea por textura "tex w h zona r,g,b;r,g,b;..." (6 entradas, de
// la mas oscura a la mas clara, color de serie 0..255). La ficha guarda texcol="tex,entrada,h,s,v|...": g_tc es su copia editable.
struct TcTex { int tex = 0, w = 0, h = 0; std::string zona; int rgb[6][3] = {}; };
std::vector<TcTex> g_tc_lista;
std::string g_tc_clave;
std::map<std::pair<int, int>, C::Hsv> g_tc;
std::string g_tc_txt;
int g_tc_tex = 0, g_tc_ent = 0;
std::string TcSerializar() {
  std::string s;
  for (const auto& [k, c] : g_tc)
    if (k.first >= 0 && k.second >= 0 && k.second < 6 && (c.h || c.s || c.v)) s += (s.empty() ? "" : "|") + Num(k.first) + "," + Num(k.second) + "," + Num(c.h) + "," + Num(c.s) + "," + Num(c.v);
  return s;
}
void TcSincronizar(C::Heroe& h) {   // la edicion (puntero de ColorDeFila) manda; un cambio de fuera (Reset, otra ficha) recarga
  const std::string ser = TcSerializar();
  if (ser != g_tc_txt) {
    h.texcol = ser;
    g_tc_txt = ser;
  } else if (h.texcol != g_tc_txt) {
    g_tc.clear();
    size_t i = 0;
    while (i < h.texcol.size()) {
      const size_t j = std::min(h.texcol.find('|', i), h.texcol.size());
      int t = 0, e = 0, a = 0, b = 0, c = 0;
      if (std::sscanf(h.texcol.substr(i, j - i).c_str(), "%d,%d,%d,%d,%d", &t, &e, &a, &b, &c) == 5) g_tc[{t, e}] = C::Hsv{a, b, c};
      i = j + 1;
    }
    g_tc_txt = h.texcol;
  }
}
const std::vector<TcTex>& TcLista() {
  const bool nativa = H::FichaNativa();
  const std::string clave = nativa ? Num(H::Cuerpo()) + "_" + Num(H::Traje())
                                  : ClaveFicha(ArgsVista(H::Cuerpo(), H::Traje()));  // no espera a que MallaFicha dibuje
  if (clave != g_tc_clave) {
    g_tc_lista.clear();
    g_tc_clave = clave;
  }
  if (g_tc_lista.empty()) {
    std::ifstream f(Vistas() / (clave + ".texcol"));
    if (f) {
      std::vector<TcTex> v;
      for (std::string ln; std::getline(f, ln);) {
        TcTex t;
        std::istringstream fila(ln);
        std::string valores;
        if (!(fila >> t.tex >> t.w >> t.h >> t.zona >> valores) ||
            t.tex < 0 || t.w <= 0 || t.h <= 0) continue;
        const char* q = valores.c_str();
        bool completa = true;
        for (int e = 0; e < 6; ++e) {
          int n = 0;
          if (std::sscanf(q, "%3d,%3d,%3d%n", &t.rgb[e][0], &t.rgb[e][1], &t.rgb[e][2], &n) != 3 ||
              std::any_of(t.rgb[e], t.rgb[e] + 3, [](int c) { return c < 0 || c > 255; })) {
            completa = false;
            break;
          }
          q += n;
          if (e < 5 && *q == ';') ++q;
          else if (e < 5 || *q) { completa = false; break; }
        }
        if (completa) v.push_back(t);
      }
      g_tc_lista = std::move(v);  // vacía: volver a mirar; jamás devolver la lista de otra clave
    } else if (nativa) {   // vistas anteriores a CAC-17: regenerar solo el catálogo, con espera entre intentos
      using Reloj = std::chrono::steady_clock;
      static std::map<std::string, Reloj::time_point> proximas;
      const auto ahora = Reloj::now();
      const auto key = "tc_" + clave;
      auto it = proximas.try_emplace(key, ahora).first;
      if (ahora >= it->second && !EnMarcha(key) && !EnMarcha(clave) && !EnMarcha("anim_" + clave)) {
        it->second = ahora + std::chrono::seconds(30);
        {
          std::lock_guard<std::mutex> lk(g_gen_mu);
          g_fallidas.erase(key);   // GenerarCon también bloquea las fallidas
          g_error_modelo.erase(key);
        }
        GenerarCon(key, L"--texcol " + fs::path(clave).wstring(), Vistas() / (clave + ".texcol"));
      }
    }
  }
  return g_tc_lista;
}
C::Hsv* TcColorActual() {
  const auto& l = TcLista();
  if (l.empty()) return nullptr;
  return &g_tc[{l[size_t(std::min(g_tc_tex, int(l.size()) - 1))].tex, g_tc_ent}];
}
C::Hsv* ColorDeFila(int f) {
  C::Heroe& h = Ficha();
  if (ConTaller25()) {
    if (!ZonaTinte25(f).empty()) return &g_z.borrador25;
    return nullptr;
  }
  if (EsFilaEnt(f)) return TcColorActual();
  if (Xv2()) return f >= 7 && f < 13 ? &h.parte[f - 7] : nullptr;   // C4: piel | pelo | torso | piernas | botas | guantes
  if (!g_edit && f >= 1 && f <= 4) return &h.parte[f - 1];
  if (g_edit && f == 1) return &h.pelo_c1;
  if (g_edit && f == 2 && !CuerpoUT() && !Activo20()) return &h.pelo_c2;
  if (g_edit && f == 4 && !CuerpoUT()) return &h.ojos_c;
  if (g_edit && f == 5 && !CuerpoUT()) return &h.piel_c;
  return nullptr;
}
std::string NombreColor(int f) {
  if (const auto zona=ZonaTinte25(f); !zona.empty()) return NombreTinte25(zona);
  if (EsFilaEnt(f)) return std::string(T::T("Entrada ", "Entry ")) + Num(g_tc_ent + 1);
  if (Xv2()) {
    static const char* es[6] = {"Color de piel", "Color de pelo", "Color de torso", "Color de piernas", "Color de botas", "Color de guantes"};
    static const char* en[6] = {"Skin color", "Hair color", "Torso color", "Legs color", "Boots color", "Gloves color"};
    return T::T(es[std::clamp(f - 7, 0, 5)], en[std::clamp(f - 7, 0, 5)]);
  }
  if (!g_edit && CuerpoUT()) {
    switch (f) {
      case 1: return T::T("Parte de arriba", "Top");
      case 2: return T::T("Parte de abajo", "Bottoms");
      case 3: return T::T("Cinturón", "Belt");
      case 4: return T::T("Calzado", "Footwear");
    }
  }
  if (Activo20() && !g_edit && f>=1 && f<=4) {
    if (Banco20().menu==10 || Banco20().menu==35) {
      const char* prendas[]={T::T("Torso","Top"),T::T("Pantalón","Trousers"),
                            T::T("Guantes","Gloves"),T::T("Botas","Boots")};
      return prendas[f-1];
    }
    if (Banco20().menu==0) {
      const char* tejido[]={T::T("Marfil","Ivory"),T::T("Jade","Jade"),
                           T::T("Tejido","Fabric"),T::T("Fajín","Sash")};
      return tejido[f-1];
    }
    if (Banco20().familia=="majin") {
      const char* tintes[]={T::T("Tinte 1","Dye 1"),T::T("Tinte 2","Dye 2"),
                            T::T("Tinte 3","Dye 3"),T::T("Tinte 4","Dye 4")};
      return tintes[f-1];
    }
    const char* nombres[]={T::T("Piel","Skin"),T::T("Turquesa","Turquoise"),T::T("Coral","Coral"),T::T("Sombras","Shadows")};
    return nombres[f-1];
  }
  if (!g_edit && !dbz3::razas_b3::Experimental() && f >= 1 && f <= 4) {
    const int familia = dbz3::razas_b3::Familia(H::Cuerpo());
    if (familia == 1) {
      if (f == 1) return T::T("Piel", "Skin");
      if (f == 2) return T::T("Placas", "Plates");
      if (f == 3) return T::T("Gemas", "Gems");
      return T::T("Insertos", "Inlays");
    }
    if (familia == 2) {
      if (f == 1) return T::T("Piel", "Skin");
      if (f == 2) return T::T("Manchas", "Skin patches");
      if (f == 3) return T::T("Complementos", "Trim");
      return T::T("Ropa", "Clothes");
    }
  }
  if (Editor100() && !g_edit && f >= 1 && f <= 4) {
    const char* nombres[] = {T::T("Color principal", "Main color"), T::T("Color secundario", "Secondary color"),
                             T::T("Contraste", "Contrast"), T::T("Detalles", "Details")};
    return nombres[f-1];
  }
  if (!g_edit) return std::string(T::T("Parte ", "Part ")) + Num(f);
  if (Activo20() && f == 1) return T::T("Color de pelo", "Hair color");
  if (f == 4) return T::T("Color de ojos", "Eye color");
  if (f == 5) return T::T("Color de piel", "Skin color");
  return f == 1 ? T::T("Color de pelo 1", "Hair color 1") : T::T("Color de pelo 2", "Hair color 2");
}
std::string HsvTxt(const C::Hsv& c) { return Num(c.h) + " / " + Num(c.s) + " / " + Num(c.v); }

void Restablecer() {
  C::Heroe& h = Ficha();
  if (!g_edit && (Editor100() || NumPropiasRaza())) {
    // Al restablecer un modelo por piezas, volver al atuendo de su familia.
    if (Activo20() && Banco20().Admite(Banco20().coral)) h.mod20 = Banco20().coral;
    else h.mod20.clear();
    std::fill_n(h.orig, 4, -1);
    if (Editor100() && REXCVAR_QUERY(bool, dbz3_cac100_piezas)) h.cac100.clear();
  }
  if (g_edit) {
    if (const int fp = PeinadoRaza(); fp && dbz3::piezas_raza::Leer(fp, h.orig, 0))
      dbz3::piezas_raza::Poner(fp, h.orig, 0, 0);
    h.pelo = h.cara = 0;
    if (PeloComunCac2()) h.pelo_fid_cac2 = -1;
    h.pelo_c1 = h.pelo_c2 = h.ojos_c = h.piel_c = C::Hsv{};
  } else {
    H::PonerTraje(0);
    for (C::Hsv& c : h.parte) c = C::Hsv{};
    for (int& x : h.xv2) x = 0;
    for (int& fid : h.b3_piezas) fid = -1;
    h.logo = h.scouter = 0;
    h.ocultar = 0, h.ocultar_de = -1;
    h.b3_accesorio = -1;
    h.vestuario.clear();
    h.texcol.clear();
    h.material17.clear();
    h.pintura17.clear();
    for (C::Capa& c : h.capas) c = C::Capa{};   // (incluye los mechones quitados)
  }
  REXLOG_INFO("dbz3 heroe: {}: reset (valores por defecto)", g_edit ? "Edit" : "Create");
}
void Descartar() {
  C::Heroe& h = Ficha();
  if (Editor100()) {
    Z::Restaurar(g_z.inicio);
    h = g_antes;
    g_tc.clear(); g_tc_txt.clear(); TcSincronizar(h);
    PedirVista(H::Cuerpo(), H::Traje());
    return;
  }
  for (int i = 0; i < C::kNumPartes; ++i) h.parte[i] = g_antes.parte[i];
  for (int i = 0; i < 7; ++i) h.xv2[i] = g_antes.xv2[i];
  h.logo = g_antes.logo, h.scouter = g_antes.scouter, h.pelo = g_antes.pelo;
  h.pelo_c1 = g_antes.pelo_c1, h.pelo_c2 = g_antes.pelo_c2;
  h.cara = g_antes.cara, h.ojos_c = g_antes.ojos_c, h.piel_c = g_antes.piel_c;
  for (int i = 0; i < 4; ++i) h.b3_piezas[i] = g_antes.b3_piezas[i];
  h.ocultar = g_antes.ocultar, h.ocultar_de = g_antes.ocultar_de;
  h.b3_accesorio = g_antes.b3_accesorio;
  H::PonerTraje(g_traje_antes);
  h.ropa = g_antes.ropa;
  h.mod20 = g_antes.mod20;
  h.taller20 = g_antes.taller20;
  h.tintes25 = g_antes.tintes25;
  std::copy_n(g_antes.orig, 4, h.orig);
  for (int i = 0; i < C::kNumCapas; ++i) h.capas[i] = g_antes.capas[i];
  h.material17 = g_antes.material17;
  h.pintura17 = g_antes.pintura17;
  h.vestuario = g_antes.vestuario;
  h.texcol = g_antes.texcol;   // CAC-17 (despues de PonerTraje, que la limpia si el traje cambia)
  std::copy_n(g_antes.forma_receta, C::kMaxFormasReceta, h.forma_receta);
  std::copy_n(g_antes.forma_estallido, C::kMaxFormasReceta, h.forma_estallido);
  h.pelo_fid_cac2 = g_antes.pelo_fid_cac2;
  h.foto_pose = g_antes.foto_pose;
  h.pose_espera = g_antes.pose_espera;
  h.cola31 = g_antes.cola31;
  h.talla = g_antes.talla;
  h.foto_yaw = g_antes.foto_yaw;
  h.giro_pecho = g_antes.giro_pecho;
  h.postura18 = g_antes.postura18;
  h.nombre = g_antes.nombre;
  H::PonerNombre(g_antes.nombre);
  std::copy_n(g_antes.recetas, C::kMaxRecetas, h.recetas);  // X prepara el hueco; Confirmar lo persiste
}

REXCVAR_DEFINE_BOOL(dbz3_cac_deshacer, true, "DBZ3/Mods", "CaC: undo and redo appearance edits in the B3 creator");
std::optional<C::HistorialCreador> g_historial_creador;
std::optional<C::AspectoCreador> g_aspecto_antes_panel;

void RegistrarAspecto(std::optional<C::AspectoCreador>& antes, const C::Heroe& h) {
  if (antes && g_historial_creador)
    g_historial_creador->RegistrarSiCambio(std::move(*antes), h, H::Traje());
  antes.reset();
}

void CambiarHistorial(C::Heroe& h, bool deshacer) {
  auto aplicar = [&h](const C::AspectoCreador& destino) {
    H::PonerTraje(destino.Traje());  // limpia capas/texturas si cambia el traje: restaurarlas después
    destino.Restaurar(h);
    H::PonerNombre(h.nombre);
    g_tc.clear();
    g_tc_txt.clear();
    TcSincronizar(h);
    PedirVista(H::Cuerpo(), H::Traje());
  };
  auto& historial = *g_historial_creador;
  if (deshacer ? historial.Deshacer(h, H::Traje(), aplicar) : historial.Rehacer(h, H::Traje(), aplicar)) {
    g_codigo_ficha.clear();
    g_receta_armada = -1;
    g_receta_aviso.clear();
    REXLOG_INFO("dbz3 heroe: NCAC2 {} (traje {}, deshacer {}, rehacer {}, cambios {})",
                deshacer ? "deshacer" : "rehacer", H::Traje() + 1, historial.PendientesDeshacer(),
                historial.PendientesRehacer(), int(historial.HayCambiosSinGuardar(h, H::Traje())));
  }
}

// NCAC4: el azar no toca la ficha hasta que el montador de combate confirma la pieza y el presupuesto.
std::optional<C::AspectoCreador> g_azar_candidato;
std::string g_azar_trabajo;
bool g_azar_fallo = false;
fs::path ResultadoAzar() { return Vistas() / "aleatorio_cac.ventanas"; }

void PedirAleatorio(const C::Heroe& actual) {
  if (!g_azar_trabajo.empty() && EnMarcha(g_azar_trabajo)) return;
  static std::mt19937 rng([] {
    if (const char* s = std::getenv("DBZ3_TEST_CAC_SEMILLA")) return unsigned(std::strtoul(s, nullptr, 10));
    return unsigned(std::random_device{}());
  }());
  auto elegir = [&](size_t n) { return std::uniform_int_distribution<size_t>(0, n - 1)(rng); };
  C::Heroe h = actual;
  for (auto& color : h.parte) color = {};
  h.b3_accesorio = -1;
  std::fill_n(h.b3_piezas, 4, -1);
  std::fill_n(h.orig, 4, -1);
  for (auto& capa : h.capas) capa = {};
  h.pelo = h.cara = h.ropa = h.logo = h.scouter = 0;
  h.pelo_fid_cac2 = -1;
  h.pelo_c1 = h.pelo_c2 = h.ojos_c = h.piel_c = {};
  h.ocultar = 0;
  h.ocultar_de = -1;
  h.vestuario.clear();
  h.texcol.clear();
  h.material17.clear();
  h.pintura17.clear();

  if (int raza = RazaB3UI()) {
    // Alterna conjuntos completos aprobados, nunca mezcla rasgos experimentales.
    const int base = raza == 1 ? 4000 : 4080;
    if (dbz3::razas_b3::Conjunto(raza, actual.b3_piezas) == 0)
      for (int i = 0; i < 4; ++i) h.b3_piezas[i] = base + dbz3::razas_b3::kCuradas[raza - 1][1][i];
  } else {
    struct Opcion { int zona, fid; };
    std::vector<Opcion> prendas;
    for (int zona = 0; zona < 4; ++zona)
      for (const auto& prenda : OpcionesB3(zona)) prendas.push_back({zona, prenda.fid});
    // Una sola prenda sustituye la original; el resto del conjunto sigue siendo el traje nativo.
    if (!prendas.empty()) {
      const auto& opcion = prendas[elegir(prendas.size())];
      h.b3_piezas[opcion.zona] = opcion.fid;
    }
    struct Paleta { C::Hsv tela, contraste; };
    constexpr Paleta paletas[] = {
        {{210, 42, 8}, {210, -60, -28}}, {{8, 55, 6}, {8, -65, -26}},
        {{148, 35, -8}, {148, -53, -30}}, {{278, 38, 0}, {278, -55, -26}},
        {{38, 48, 12}, {38, -57, -24}}, {{184, 45, 4}, {184, -58, -25}},
    };
    size_t i = elegir(std::size(paletas));
    if (C::detalle_creador::Igual(actual.parte[0], paletas[i].tela)) i = (i + 1) % std::size(paletas);
    h.parte[0] = h.parte[1] = paletas[i].tela;
    h.parte[2] = h.parte[3] = paletas[i].contraste;
  }
  // Las piezas al azar se montan sobre un traje del juego: con uno añadido por un mod se parte del primero.
  const int traje = H::TrajeAnadido().empty() ? H::Traje() : 0;
  const auto args = H::ArgsFicha(h, H::Cuerpo(), traje, false);
  static unsigned serie = 0;
  g_azar_trabajo = "azar_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" + Num(++serie);
  g_azar_candidato.emplace(h, traje);
  g_azar_fallo = false;
  REXLOG_INFO("dbz3 heroe: NCAC4 aleatorio pedido {}: {}", g_azar_trabajo, args);
  GenerarCon(g_azar_trabajo, L"--validar-aleatorio " + fs::path(g_azar_trabajo).wstring(), ResultadoAzar(), "vista_heroe.py", args);
}

void ActualizarAleatorio(C::Heroe& h, bool cancelar) {
  if (cancelar) {
    g_azar_candidato.reset();
    g_azar_fallo = false;
  }
  if (g_azar_trabajo.empty() || EnMarcha(g_azar_trabajo)) return;
  const auto trabajo = std::exchange(g_azar_trabajo, {});
  if (!g_azar_candidato) return;
  int ventanas = 0;
  std::string clave;
  std::ifstream in(ResultadoAzar());
  if (!Fallida(trabajo) && (in >> clave >> ventanas) && clave == trabajo && ventanas > 0 && ventanas <= 3261) {
    std::optional<C::AspectoCreador> antes(std::in_place, h, H::Traje());
    H::PonerTraje(g_azar_candidato->Traje());   // antes que las piezas: cambiar de traje limpia el aspecto
    g_azar_candidato->Restaurar(h);
    g_tc.clear();
    g_tc_txt.clear();
    TcSincronizar(h);
    RegistrarAspecto(antes, h);
    REXLOG_INFO("dbz3 heroe: NCAC4 aleatorio aplicado {} ventanas {}/3261 previa {}", trabajo, ventanas,
                ClaveFicha(ArgsVista(H::Cuerpo(), H::Traje())));
  } else {
    g_azar_fallo = true;
    REXLOG_WARN("dbz3 heroe: NCAC4 aleatorio rechazado {} (se conserva el aspecto)", trabajo);
  }
  g_azar_candidato.reset();
}

// 1.5.6 Exportar como personaje: vista_heroe.py --exportar deja mods/heroe_<nombre>/ (mod normal, con receta.toml) y
// ingame_ui/heroe_vista/exportar.json con el resultado (ok | sin_id | fallo). Una peticion por pulsacion (clave nueva).
std::string g_exp_clave, g_exp_ultimo, g_exp_json, g_exp_resultado, g_exp_idioma;
bool g_exp_lista = false;
int g_exp_n = 0;
fs::path ExportarJson() { return Vistas() / "exportar.json"; }
void PedirExportar() {
  if (!g_exp_clave.empty() && Generando2(g_exp_clave) && !Fallida(g_exp_clave)) return;   // ya en marcha
  std::error_code ec;
  fs::remove(ExportarJson(), ec);
  g_exp_clave = "exportar_" + Num(++g_exp_n);
  g_exp_ultimo.clear();
  const std::string args = H::ArgsExportar();
  REXLOG_INFO("dbz3 heroe: exportar como personaje: {}", args);
  GenerarCon(g_exp_clave, L"--exportar 1", ExportarJson(), "vista_heroe.py", args);
}
std::string CampoJson(const std::string& j, const char* k) {   // "k": "valor" | "k": numero (el json lo escribe vista_heroe.py)
  const size_t p = j.find(std::string("\"") + k + "\": ");
  if (p == std::string::npos) return {};
  size_t i = p + std::strlen(k) + 4;
  if (i < j.size() && j[i] == '"') {
    const size_t e = j.find('"', i + 1);
    return e == std::string::npos ? std::string() : j.substr(i + 1, e - i - 1);
  }
  const size_t e = j.find_first_of(",}", i);
  return j.substr(i, e == std::string::npos ? std::string::npos : e - i);
}
std::vector<int> ListaJson(const std::string& j, const char* k) {   // "k": [1, 2, 3]
  std::vector<int> v;
  const size_t p = j.find(std::string("\"") + k + "\": [");
  if (p == std::string::npos) return v;
  const size_t e = j.find(']', p);
  std::istringstream s(j.substr(p + std::strlen(k) + 5, e == std::string::npos ? std::string::npos : e - p - std::strlen(k) - 5));
  for (std::string x; std::getline(s, x, ',');)
    if (const int n = std::atoi(x.c_str()); n > 0) v.push_back(n);
  return v;
}
int DonanteDe(int cap);   // mas abajo (catalogo de tecnicas)
std::string DuenoTecnica(int cap) {   // HEROE-02: nombre del duenyo de la tecnica (o su numero si no esta en el catalogo)
  const int d = DonanteDe(cap);
  return d >= 0 ? M::Nombre(d) : T::T("Otra técnica", "Other skill");
}
// Texto de la ayuda del boton Exportar: antes de pulsar, el aviso legal; despues, el estado de la ultima exportacion.
std::string TextoExportar() {
  if (g_exp_clave.empty())
    return T::T("Crea un personaje aparte con este héroe. Se comparte solo su receta, nunca el modelo.",
                "Creates a separate character from this hero. Only its recipe is shared, never the model.");
  std::string r;
  if (Fallida(g_exp_clave)) {
    r = AvisoModelo(g_exp_clave);
  } else if (Generando2(g_exp_clave)) {
    return T::T("Exportando personaje... puede tardar un minuto.", "Exporting character... this may take a minute.");
  } else {
    const std::string_view idioma = T::LangCode();
    const bool lista = REXCVAR_GET(dbz3_heroe_exportar_lista);
    if (g_exp_json == g_exp_clave && g_exp_idioma == idioma && g_exp_lista == lista) return g_exp_ultimo;
    if (g_exp_json != g_exp_clave) {
      std::ifstream f(ExportarJson());
      g_exp_resultado.assign(std::istreambuf_iterator<char>(f), {});
      g_exp_json = g_exp_clave;
    }
    g_exp_idioma = idioma;
    g_exp_lista = lista;
    const std::string& j = g_exp_resultado;
    const std::string estado = CampoJson(j, "estado"), mod = CampoJson(j, "mod");
    if (estado == "ok") {
      REXLOG_INFO("dbz3 heroe: exportado en mods/{}", mod);
      r = T::T("Personaje exportado. Pulsa JUGAR para poder elegirlo. Comparte solo la receta.",
               "Character exported. Press PLAY to select it. Share only the recipe.");
      const std::string aviso = CampoJson(j, "aviso");
      const std::vector<int> fuera = lista ? ListaJson(j, "tecnicas_excluidas") : std::vector<int>{};
      if (aviso.find("XV2") != std::string::npos || aviso.find("Xenoverse") != std::string::npos)
        r += std::string("  ") + T::T("Piezas adicionales desactivadas (se activan en el launcher).",
                         "Extra parts are off (enable them in the launcher).");
      else if (!aviso.empty() && fuera.empty())
        r += "  " + aviso;
      if (!fuera.empty()) {   // HEROE-02: traducido y con el duenyo de cada una, en vez del aviso en castellano con numeros
        r += std::string("  ") + T::T("No viajan (técnicas de otro estilo): ", "Not included (techniques of another style): ");
        for (size_t k = 0; k < fuera.size(); ++k) r += (k ? ", " : "") + DuenoTecnica(fuera[k]);
      }
    } else if (estado == "sin_id")
      r = T::T("No quedan plazas de personajes nuevos: desactiva otro y vuelve a exportar.",
               "No free new-character slots: disable another one and export again.");
    else
      r = T::T("No se pudo exportar el personaje.", "Could not export the character.");
    if (g_exp_ultimo != r) REXLOG_INFO("dbz3 heroe: exportar como personaje: {} (mod {}, id {})", estado, mod, CampoJson(j, "id_real"));
  }
  g_exp_ultimo = r;
  return r;
}

// 1.5.7 Importar receta: el boton Importar abre la lista de recetas que hay en la carpeta del juego y reconstruye
// una con las piezas de ESTE juego (vista_heroe.py --receta). Se buscan dos sitios:
//   - recetas_heroe/*.toml  (lo que se comparte: solo el .toml, nunca el modelo)
//   - mods/*/receta.toml    (heores exportados en esta misma instalacion)
fs::path ImportarJson() { return Vistas() / "importar.json"; }
bool g_imp_abierto = false;
int g_imp_sel = 0;
std::vector<fs::path> g_imp_lista;
std::string g_imp_clave, g_imp_ultimo, g_imp_json, g_imp_resultado, g_imp_idioma;
bool g_imp_mostrar_excluidas = false;
int g_imp_n = 0;
bool EsReceta(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return false;
  const std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  return s.find("[receta]") != std::string::npos && s.find("ficha") != std::string::npos;
}
std::vector<fs::path> RecetasDisponibles() {
  std::vector<fs::path> v;
  std::error_code ec;
  const fs::path compartidas = Juego() / "recetas_heroe";
  if (fs::is_directory(compartidas, ec))
    for (const auto& e : fs::directory_iterator(compartidas, ec))
      if (e.path().extension() == ".toml" && fs::is_regular_file(e.path(), ec)) v.push_back(e.path());
  for (const auto& e : fs::directory_iterator(dbz3::ModsRoot(), ec)) {
    if (fs::is_directory(e.path(), ec)) {
      const fs::path r = e.path() / "receta.toml";
      if (fs::is_regular_file(r, ec)) v.push_back(r);
    } else if (e.path().extension() == ".toml" && fs::is_regular_file(e.path(), ec)) {
      v.push_back(e.path());   // receta suelta dejada en mods/ (no es un mod: se filtra por contenido)
    }
  }
  v.erase(std::remove_if(v.begin(), v.end(), [](const fs::path& p) { return !EsReceta(p); }), v.end());
  std::sort(v.begin(), v.end(), [](const fs::path& a, const fs::path& b) {
    std::error_code ea, eb;
    const auto ta = fs::last_write_time(a, ea), tb = fs::last_write_time(b, eb);
    if (ea || eb || ta == tb) return a < b;
    return ta > tb;   // la receta recien exportada sale primera
  });
  v.erase(std::unique(v.begin(), v.end()), v.end());
  return v;
}
void AbrirImportar() {
  g_imp_lista = RecetasDisponibles();
  g_imp_sel = 0;
  g_imp_abierto = true;
  g_imp_ultimo.clear();
  REXLOG_INFO("dbz3 heroe: importar receta: {} recetas encontradas (recetas_heroe/ y mods/*/receta.toml)", g_imp_lista.size());
}
void PedirImportar(const fs::path& receta) {
  std::error_code ec;
  fs::remove(ImportarJson(), ec);
  g_imp_clave = "importar_" + Num(++g_imp_n);   // clave nueva: un fallo anterior no bloquea reintentar
  g_imp_ultimo.clear();
  REXLOG_INFO("dbz3 heroe: importar receta: {}", Utf8(receta));
  GenerarCon(g_imp_clave, L"--receta \"" + receta.wstring() + L"\"", ImportarJson());
}
// En la lista y en el pie se reconoce el personaje por el mismo nombre.
std::string NombreReceta(const fs::path& ruta) {
  std::string nombre = Utf8(ruta.filename() == "receta.toml" ? ruta.parent_path().filename() : ruta.stem());
  if (nombre.starts_with("heroe_") && nombre.size() > 6) nombre.erase(0, 6);
  std::replace(nombre.begin(), nombre.end(), '_', ' ');
  return nombre;
}
std::string TextoImportar() {
  if (g_imp_abierto) {
    if (g_imp_lista.empty()) return T::T("No se ha encontrado nada.", "Nothing found.");
    return NombreReceta(g_imp_lista[size_t(g_imp_sel)]) + "  [" + T::T("Importar", "Import") + "]";
  }
  if (g_imp_clave.empty()) return T::T("Importar un personaje de otro juego", "Import a character from another game");
  std::string r;
  if (Fallida(g_imp_clave)) {
    r = T::T("No se ha podido importar el personaje.", "Import failed. Open 'Technical details' to see why.");
  } else if (Generando2(g_imp_clave)) {
    return T::T("Importando... (un minuto como mucho)", "Importing... (a minute at most)");
  } else {
    const std::string_view idioma = T::LangCode();
    const bool lista = REXCVAR_GET(dbz3_heroe_exportar_lista);
    if (g_imp_json == g_imp_clave && g_imp_idioma == idioma && g_imp_mostrar_excluidas == lista) return g_imp_ultimo;
    if (g_imp_json != g_imp_clave) {
      std::ifstream f(ImportarJson());
      g_imp_resultado.assign(std::istreambuf_iterator<char>(f), {});
      g_imp_json = g_imp_clave;
    }
    g_imp_idioma = idioma;
    g_imp_mostrar_excluidas = lista;
    const std::string& j = g_imp_resultado;
    const std::string estado = CampoJson(j, "estado"), mod = CampoJson(j, "mod");
    if (estado == "ok") {
      REXLOG_INFO("dbz3 heroe: importado en mods/{} (#{})", mod, CampoJson(j, "id_real"));
      r = T::T("Personaje importado.", "Character imported.");
      const std::string aviso = CampoJson(j, "aviso");
      const std::vector<int> fuera = lista ? ListaJson(j, "tecnicas_excluidas") : std::vector<int>{};
      if (aviso.find("Xenoverse 2 no instalado") != std::string::npos)   // HEROE-03: receta con XV2 en un juego sin XV2
        r += std::string("  ") + T::T("Faltan las piezas adicionales de este traje.", "This costume's extra parts are missing.");
      else if (aviso.find("XV2") != std::string::npos || aviso.find("Xenoverse") != std::string::npos)
        r += std::string("  ") + T::T("Piezas adicionales desactivadas (se activan en el launcher).",
                         "Extra parts are off (enable them in the launcher).");
      else if (!aviso.empty() && fuera.empty())
        r += "  " + aviso;
      if (!fuera.empty()) {
        r += std::string("  ") + T::T("No viajan (técnicas de otro estilo): ", "Not included (techniques of another style): ");
        for (size_t k = 0; k < fuera.size(); ++k) r += (k ? ", " : "") + DuenoTecnica(fuera[k]);
      }
    } else if (estado == "sin_id") {
      r = T::T("No quedan plazas de personajes nuevos: desactiva otro y vuelve a exportar.",
               "No free new-character slots: disable another one and export again.");
    } else {
      r = T::T("No se ha podido importar el personaje.", "Import failed. Open 'Technical details' to see why.");
    }
    if (g_imp_ultimo != r)
      REXLOG_INFO("dbz3 heroe: importar receta: {} (mod {}, id {}) -> {}", estado, mod, CampoJson(j, "id_real"), r);
  }
  g_imp_ultimo = r;
  return r;
}

// Un fichero por petición; EnMarcha excluye las fallidas. Nunca se reutiliza un JSON previo.
void PedirCodigo(bool pegar) {
  if (!g_codigo_clave.empty()) return;
  std::string args;
  if (pegar) {
    // Sonda CAC-20: prueba aislada sin leer ni modificar el portapapeles del usuario.
    const char* p = std::getenv("DBZ3_TEST_CAC20_CODIGO");
    if (!p) p = ImGui::GetClipboardText();
    std::string texto;
    const size_t max_codigo = REXCVAR_QUERY(bool, dbz3_cac100_piezas) ? 17000 : 6144;
    for (; p && *p; ++p) {
      const unsigned char c = *p;
      if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
      if (texto.size() == max_codigo || !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
          (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_')) {
        g_receta_aviso = T::T("Código no válido.", "Invalid code.");
        return;
      }
      texto += char(c);
    }
    if (texto.empty()) {
      g_receta_aviso = T::T("No hay un código copiado.", "No code on the clipboard.");
      return;
    }
    args = H::ArgsPegarCodigo(texto);
  } else {
    args = H::ArgsCodigoReceta();  // ArgsReceta, no ArgsPropio (no exporta las formas)
  }
  static unsigned n = 0;
  const auto t = std::chrono::system_clock::now().time_since_epoch().count();
  std::string clave;
  do { clave = "codigo_" + std::to_string(t) + "_" + std::to_string(++n); }
  while (fs::exists(Vistas() / (clave + ".json")));
  g_codigo_pegar = pegar;
  g_codigo_clave = clave;
  g_receta_aviso = T::T("Procesando código…", "Processing code…");
  const std::string pedido = args + " --peticion " + clave;
  GenerarCon(clave, fs::path(std::u8string(pedido.begin(), pedido.end())).wstring() + L" --salida \"" + Vistas().wstring() + L"\"",
             Vistas() / (clave + ".json"), "recetas.py");
}

void LeerCodigo() {
  if (g_codigo_clave.empty() || EnMarcha(g_codigo_clave)) return;
  std::ifstream f(Vistas() / (g_codigo_clave + ".json"), std::ios::binary);
  g_codigo_clave.clear();
  const std::string j((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (CampoJson(j, "estado") == "ok") {
    if (g_codigo_pegar) {
      g_codigo_ficha = CampoJson(j, "ficha");
      if (!g_codigo_ficha.empty()) {
        g_receta_aviso = T::T("A otra vez: sustituye el aspecto de esta ficha.", "A again: replace this slot's appearance.");
        if (std::getenv("DBZ3_TEST_CAC20_CODIGO")) REXLOG_INFO("dbz3 heroe: CAC-20: codigo verificado; falta confirmar");
        return;
      }
    } else {
      g_codigo_texto = CampoJson(j, "codigo");
      if (!g_codigo_texto.empty()) {
        ImGui::SetClipboardText(g_codigo_texto.c_str());
        g_receta_aviso = T::T("Código copiado.", "Code copied.");
        return;
      }
    }
  }
  const auto clave = CampoJson(j, "clave");
  if (g_codigo_pegar && std::getenv("DBZ3_TEST_CAC20_CODIGO"))
    REXLOG_INFO("dbz3 heroe: CAC-20: codigo rechazado ({})", clave);
  if (clave == "otra_version") g_receta_aviso = T::T("Código de otra versión.", "Code from another version.");
  else if (clave == "grande") g_receta_aviso = T::T("Código demasiado grande.", "Code is too large.");
  else if (clave == "sin_cuerpo") g_receta_aviso = T::T("El código no lleva un cuerpo.", "The code has no body.");
  else if (clave == "crc" || clave == "roto") g_receta_aviso = T::T("Código incompleto o dañado.", "Incomplete or damaged code.");
  else if (clave == "no_codigo") g_receta_aviso = T::T("No es un código de guerrero.", "This is not a warrior code.");
  else g_receta_aviso = T::T("No se pudo leer el código.", "Could not read the code.");
}

std::string AyudaReceta() {
  if (!g_receta_aviso.empty()) return g_receta_aviso;
  if (g_fila == FilaReceta())
    return T::T("Izquierda/derecha: hueco. A: aplicar. X: guardar con nombre.", "Left/right: slot. A: apply. X: save with name.");
  return g_fila == FilaReceta() + 1 ? T::T("A: copiar el código.", "A: copy the code.")
                                    : T::T("A: leer el código copiado.", "A: read the copied code.");
}

bool FichaXv2NoDisponible(const std::string& ficha) {
  const int cuerpo = ficha.rfind("cuerpo=", 0) == 0 ? std::atoi(ficha.c_str() + 7) : -1;
  return H::CuerpoXv2(cuerpo) && !H::Xv2PiezasActivas();
}

std::string Ayuda() {
  if (EsFilaPoseCac(g_fila)) return T::T("Elige la pose de pie del héroe (izquierda/derecha): guardia, relajada, victoria o carga de ki.", "Choose the hero's standing pose (left/right): guard, relaxed, victory or ki charge.");
  if (EsFilaAleatorio(g_fila)) {
    return g_azar_fallo ? T::T("No salió una combinación compatible. Pulsa A para probar otra.",
                              "No compatible combination. Press A to try another.") :
        T::T("A: combina prendas y colores de Budokai 3 HD.", "A: mix Budokai 3 HD clothes and colors.");
  }
  if (g_panel < 0 && g_fila >= FilaReceta() && g_fila < FilaBotones()) return AyudaReceta();
  if (g_fila == FilaBotones() && g_boton == 4 && g_panel < 0) return TextoExportar();
  if (g_imp_abierto || (g_fila == FilaBotones() && g_boton == 5 && g_panel < 0 && REXCVAR_GET(dbz3_heroe_importar))) return TextoImportar();
  if (g_panel >= 0) {
    return g_canal == 0 ? T::T("Elige el tono.", "Select hue.")
         : g_canal == 1 ? T::T("Elige la saturación.", "Select saturation.")
                        : T::T("Elige el brillo.", "Select brightness.");
  }
  if (g_fila == FilaBotones()) {
    return g_boton == 0 ? T::T("Guarda los cambios en la ficha.", "Save the changes to the slot.")
         : g_boton == 1 ? T::T("Vuelve sin guardar los cambios.", "Go back without saving.")
         : g_boton == 3 ? T::T("Ponle nombre a tu héroe: sale en toda su historia.", "Name your hero: it appears across their story.")
                         : T::T("Deja los valores por defecto.", "Restore the default values.");
  }
  const int b3 = ZonaB3Fila(g_fila);
  if (b3 >= 0 && RazaB3UI() && b3 >= dbz3::razas_b3::Numero(RazaB3UI())) {
    if (b3 == NumPiezasB3() - 1)
      return T::T("Combina peinado y ropa. Después puedes ajustar cada pieza.",
                  "Match hair and clothing, then adjust each part.");
    return T::T("Elige una pieza. Base recupera la del traje.", "Choose a part. Base restores the original.");
  }
  if (b3 >= 0 && ArcosianoUI())
    return T::T("Izquierda/derecha: cambia el tipo original de esta pieza.", "Left/right: change this original part type.");
  if (b3 >= 0)
    return !OpcionesB3(b3).empty()
               ? T::T("Izquierda/derecha: elige Base o un donante compatible.",
                      "Choose Base or a compatible donor with left/right.")
               : T::T("Aún no hay piezas aprobadas para este cuerpo y traje.", "No approved parts for this body and costume yet.");
  if (g_edit) {
    if (g_fila == 0 && PeinadoRaza())
      return T::T("La misma pieza de cabeza se puede ajustar en Traje.", "You can also edit this headpiece in Costume.");
    return g_fila == 0 ? T::T("Elige el peinado.", "Select a hairstyle.")
         : g_fila == 1 ? T::T("Elige el color base del pelo (las cejas lo siguen).", "Select the base hair color (eyebrows follow it).")
         : g_fila == 2 ? T::T("Elige el color propio del pelo.", "Select the custom hair color.")
         : g_fila == 3 ? T::T("Elige el rostro (en todas sus expresiones).", "Select the face (in all its expressions).")
         : g_fila == 4 ? T::T("Elige el color de ojos (en Super Saiyan, turquesa).", "Select the eye color (teal as Super Saiyan).")
                        : T::T("Elige el tono de piel (cara, brazos y prendas a la vez).", "Select the skin tone (face, arms and clothes at once).");
  }
  if (Xv2() && g_fila < 7) return T::T("Elige la pieza (izquierda / derecha).", "Select the part (left / right).");
  if (EsFilaQuitar(g_fila))
    return TirasActuales().base ? T::T("Izquierda/derecha: elige una parte del traje (parpadea). A: la quita o la devuelve.",
                                         "Left/right: pick a costume part (it blinks). A: remove it or bring it back.")
                                  : T::T("Este traje no tiene partes que quitar.", "This costume has no parts to remove.");
  if (const int cz = ZonaB3Fila(g_fila); cz >= 5 && !RazaB3UI())
    return T::T("Izquierda/derecha: luchador y parte (pelo, torso, armadura, accesorios) puestos tal cual sobre el cuerpo.",
                "Left/right: fighter and part (hair, torso, armor, accessories) placed as they are on the body.");
  if (EsFilaMechon(g_fila))
    return T::T("Izquierda/derecha: elige un mechón de una capa (parpadea). A: lo quita o lo devuelve.",
                "Left/right: pick a lock of a layer (it blinks). A: remove it or bring it back.");
  if (EsFilaTex(g_fila)) return H::Materiales17() ?
      T::T("A: pintar y materiales. X: textura original.", "A: paint and materials. X: reset texture.") :
      T::T("Izquierda/derecha: elige una textura. X: original.", "Left/right: pick a texture. X: reset.");
  if (EsFilaEnt(g_fila)) return T::T("Izquierda/derecha: elige un color de la textura. A: lo cambia (recolorea todo lo que lo usa).", "Left/right: pick a color of the texture. A: change it (recolors everything that uses it).");
  if (g_fila == FilaLogo()) return T::T("Elige la marca del logo.", "Select a logo mark.");
  if (g_fila == FilaLogo() + 1) return T::T("Lleva o no el rastreador.", "Wear the scouter or not.");
  switch (g_fila) {
    case 0: return T::T("Elige el traje.", "Select a costume.");
    default: return T::T("Elige el color de la parte (A: abrir).", "Select the part color (A: open).");
  }
}

// Barra de un canal del panel HSV: tono = arcoiris; saturacion = gris -> color; brillo = negro -> color -> blanco.
void Barra(ImDrawList* dl, const S::Area& a, float x0, float y, float x1, int canal, const C::Hsv& c) {
  const float h = 13;
  const ImVec2 p0 = a.At(x0, y - h), p1 = a.At(x1, y + h);
  if (canal == 0) {
    const int n = 12;
    for (int i = 0; i < n; ++i) {
      float r0, g0, b0, r1, g1, b1;
      ImGui::ColorConvertHSVtoRGB(float(i) / n, 0.85f, 0.95f, r0, g0, b0);
      ImGui::ColorConvertHSVtoRGB(float(i + 1) / n, 0.85f, 0.95f, r1, g1, b1);
      const ImU32 ca = IM_COL32(int(r0 * 255), int(g0 * 255), int(b0 * 255), 255);
      const ImU32 cb = IM_COL32(int(r1 * 255), int(g1 * 255), int(b1 * 255), 255);
      const float xa = p0.x + (p1.x - p0.x) * i / n, xb = p0.x + (p1.x - p0.x) * (i + 1) / n;
      dl->AddRectFilledMultiColor(ImVec2(xa, p0.y), ImVec2(xb + 0.5f, p1.y), ca, cb, cb, ca);
    }
  } else if (canal == 1) {
    C::Hsv g = c, f = c;
    g.s = -100, f.s = 100;
    dl->AddRectFilledMultiColor(p0, p1, ColorHsv(g), ColorHsv(f), ColorHsv(f), ColorHsv(g));
  } else {
    C::Hsv m = c;
    m.v = 0;
    const float xm = (p0.x + p1.x) * 0.5f;
    const ImU32 neg = IM_COL32(0, 0, 0, 255), bla = IM_COL32(255, 255, 255, 255);
    dl->AddRectFilledMultiColor(p0, ImVec2(xm, p1.y), neg, ColorHsv(m), ColorHsv(m), neg);
    dl->AddRectFilledMultiColor(ImVec2(xm, p0.y), p1, ColorHsv(m), bla, bla, ColorHsv(m));
  }
  dl->AddRect(p0, p1, IM_COL32(20, 10, 0, 255), 0, 0, 2.5f * a.s);
  const float v = canal == 0 ? c.h / 360.0f : ((canal == 1 ? c.s : c.v) + 100) / 200.0f;
  const float xv = p0.x + (p1.x - p0.x) * std::clamp(v, 0.0f, 1.0f);
  dl->AddTriangleFilled(ImVec2(xv, p0.y + 2 * a.s), ImVec2(xv - 9 * a.s, p0.y - 12 * a.s), ImVec2(xv + 9 * a.s, p0.y - 12 * a.s),
                        IM_COL32(255, 255, 255, 255));
  dl->AddTriangle(ImVec2(xv, p0.y + 2 * a.s), ImVec2(xv - 9 * a.s, p0.y - 12 * a.s), ImVec2(xv + 9 * a.s, p0.y - 12 * a.s),
                  IM_COL32(20, 10, 0, 255), 2 * a.s);
  dl->AddLine(ImVec2(xv, p0.y), ImVec2(xv, p1.y), IM_COL32(255, 255, 255, 255), 2.5f * a.s);
}

// Columnas de la pantalla (px del area 1200x900)
constexpr float kPx0 = 40, kPx1 = 410, kPy0 = 172, kPy1 = 760;   // vista previa
constexpr float kLx0 = 440, kLx1 = 1130, kLy0 = 172;             // lista
float Paso() { return std::min(54.0f, 450.0f / float(FilaBotones())); }   // C4: 13 filas en XV2

// studies 8 fase 2 (H2): si el combate ya lleva los colores de la ficha (mira los ficheros 1 vez por segundo); "" = nada
// que decir. HEROE-V03: sacado de DibujarVista tal cual para compartirlo con el dibujo nuevo.
const char* TextoCombate() {
  static double visto = -1e9;
  static int st = 0;
  if (dbz3::RelojT(ImGui::GetTime()) - visto > 1.0) {
    visto = dbz3::RelojT(ImGui::GetTime());
    H::TrajeCombate(&st);
  }
  if (st <= 0) return "";
  return st == 1   ? T::T("En combate: con estos colores", "In battle: with these colors")
         : st == 2 ? T::T("En combate: al reiniciar el juego", "In battle: after restarting the game")
                   : T::T("En combate: al confirmar", "In battle: after confirming");
}

// HEROE-V03: que se pinta de la ficha (malla 3D, tira de giros o nada) y su aviso de error. Lo comparten el dibujo de
// siempre (DibujarVista) y el nuevo (heroe_v2_creador.inl); mismas llamadas y en el mismo orden que antes.
struct VistaElegida {
  const Modelo3D* m3 = nullptr;
  S::Pic p;
  std::string aviso, clave_error;
  bool reserva = false;   // m3 es el modelo anterior, mientras se prepara el nuevo
};
// POST3/HEROE-VISTAS (solo con el aspecto nuevo): una vista hecha antes de las animaciones (sin bloque ANI1) se rehace
// una vez en segundo plano con los mismos argumentos; mientras, se ve la de siempre, quieta.
std::set<std::string> g_anim_pedidas;
void PedirAnims(const Modelo3D* m, const std::string& clave, const std::string& ficha = {}) {
  if (!m || !m->anims.empty() || Generando2(clave) || Generando2("ut_" + clave) || !g_anim_pedidas.insert(clave).second) return;
  REXLOG_INFO("dbz3 heroe: vista {} sin animaciones: se rehace", clave);
  if (!ficha.empty()) GenerarVistaFicha("anim_" + clave, clave, ficha, Vistas() / (clave + ".malla"));
  else GenerarCon("anim_" + clave, L"--solo " + fs::path(clave).wstring(), Vistas() / (clave + ".malla"));
}

const char* PreparandoGuerrero() {
  if (REXCVAR_GET(dbz3_heroe_aviso_vista)) {
    const std::string_view lang = T::LangCode();
    if (lang == "fr") return "Préparation du guerrier…";
    if (lang == "de") return "Kämpfer wird vorbereitet…";
    if (lang == "it") return "Preparo il tuo guerriero…";
    if (lang == "pt") return "Preparando seu guerreiro…";
    if (lang == "ja") return "戦士を準備中…";
  }
  return T::T("Preparando tu guerrero…", "Preparing your warrior…");
}

VistaElegida ElegirVista(bool exacta = false) {
  VistaElegida v;
  const int id = H::Cuerpo(), traje = H::Traje();
  const bool ut = CuerpoUT(), nueva = REXCVAR_GET(dbz3_heroe_ui_nueva);
  const double ahora = dbz3::RelojT(ImGui::GetTime());
  const Modelo3D* mf = ut ? nullptr : MallaFicha(id, traje, Ficha(), ahora, exacta);   // colores/pelo/logo de la ficha
  static std::string ultima_vista;
  if (mf) ultima_vista = ClaveFicha(ArgsVista(id, traje));
  const auto anterior = [&] {   // el guerrero anterior sigue a la vista hasta que esté el nuevo
    const auto it = g_mallas.find(ultima_vista);
    if (exacta || it == g_mallas.end() || !it->second) return false;
    it->second.visto = ahora;
    v.m3 = &it->second;
    return v.reserva = true;
  };
  if (!ut && !mf && (exacta || VistaExacta100()) && (!H::FichaNativa() || H::PosturaCac18() || id == 34)) {
    v.clave_error = ClaveFicha(ArgsVista(id, traje));
    v.aviso = AvisoModelo(v.clave_error);
    if (!v.aviso.empty()) return v;
    if (anterior()) return v;
    v.aviso = PreparandoGuerrero();
    return v;
  }
  v.m3 = ut ? nullptr : (mf ? mf : Malla3D(id, traje, ahora));
  if (nueva && !ut && !v.m3 && AvisoModelo(Num(id) + "_" + Num(traje)).empty() && anterior()) return v;
  v.p = v.m3 ? S::Pic{} : (ut ? VistaUT(id, traje, ahora) : Vista(id, traje, ahora));
  const std::string ficha_args = ArgsVista(id, traje) + (Xv2() ? ";donante=" + Num(H::DonanteCombate()) : std::string());
  if (nueva) {
    if (ut) {   // POST3: el cuerpo propio (XV2/UT) tambien en 3D, con vistas y animaciones (antes: un solo retrato de frente)
      const std::string k = ClaveFicha(ficha_args);
      Modelo3D* mu = MallaClave(k, ahora);
      if (mu && mu->malla.tris.size() <= 30000) v.m3 = mu;
      PedirAnims(v.m3, k, ficha_args);
    } else if (mf) {
      PedirAnims(mf, ClaveFicha(ficha_args), ficha_args);
    } else if (v.m3) {
      PedirAnims(v.m3, Num(id) + "_" + Num(traje));
    }
  }
  const std::string clave = ut ? "ut_" + ClaveFicha(ficha_args) :
                            H::FichaNativa() && !mf ? Num(id) + "_" + Num(traje) : ClaveFicha(ficha_args);
  v.aviso = AvisoModelo(clave);
  v.clave_error = clave;
  if (v.aviso.empty() && !ut && !v.m3 && !v.p) {
    v.clave_error = Num(id) + "_" + Num(traje);
    v.aviso = AvisoModelo(v.clave_error);
  }
  return v;
}
// Solo la fila de formas pide el bin montado; nunca confundir una carga/fallo con la Base.
REXCVAR_DEFINE_BOOL(dbz3_cac_cejas_ssj3, true, "DBZ3/Mods", "CaC: preview eyebrow correction for SSJ3");
REXCVAR_DEFINE_BOOL(dbz3_cac_cejas_ssj3_goku_nativo, true, "DBZ3/Mods",
                   "CaC: preserve the original Goku SSJ3 face in the creator");
std::string ArgsFormasCac2() {
  const int donante = H::DonanteCombate();
  // NCAC3: forma 4 del primer traje, sin cambios de aspecto, coincide con el FID 268 byte a byte.
  const bool goku_nativo = REXCVAR_GET(dbz3_cac_cejas_ssj3_goku_nativo) && H::Cuerpo() == 0 && H::Traje() == 0 &&
                           donante == 0 && H::FichaNativa();
  return H::ArgsPropio() + ";donante=" + Num(donante) +
         (goku_nativo || REXCVAR_GET(dbz3_cac_cejas_ssj3) ? ";_cejas_ssj3=1" : "");
}
void LeerCatalogoFormasCac2(const std::string& args) {
  g_caps_cac2.fill(-1);
  const std::string clave = ClaveFicha(args + ";cac2_catalogo=1");
  const auto dst = Vistas() / (clave + ".formas");
  std::ifstream in(dst);
  if (in) {
    for (int f = 0, cap = 0; in >> f >> cap;) {
      if (f >= 0 && f < int(g_caps_cac2.size()) && cap >= 0 && cap <= 65535) g_caps_cac2[f] = cap;
    }
  } else {
    GenerarCon("cat_" + clave, L"--catalogo-cac2 --clave " + fs::path(clave).wstring(), dst, "vista_heroe.py", args);
  }
  if (g_caps_cac2[g_forma_cac2] < 0) g_forma_cac2 = 0;
  g_estado_forma_cac2 = g_caps_cac2[0] >= 0 ? "" : Fallida("cat_" + clave) ?
      T::T("Catálogo no disponible", "Catalog unavailable") : T::T("Buscando formas…", "Finding forms…");
}

VistaElegida VistaFormaCac2() {
  const std::string args = ArgsFormasCac2();
  // No reutilizar vistas SSJ3 generadas con la primera corrección de cejas.
  const std::string clave = ClaveFicha(args + ";cac2_forma=" + Num(g_forma_cac2) +
                                       (g_forma_cac2 == 4 ? ";ncac3_uv=2" : ""));
  const auto malla = Vistas() / (clave + ".malla");
  const auto ahora = dbz3::RelojT(ImGui::GetTime());
  static std::string reciente, puesta;
  static double cambio = 0;
  if (clave != reciente) reciente = clave, cambio = ahora;
  VistaElegida v;
  v.m3 = MallaClave(clave, ahora, 0.25);
  if (v.m3) {
    if (g_forma_cac2 && puesta != clave) REXLOG_INFO("dbz3 heroe: CAC2 forma {} lista", g_forma_cac2);
    puesta = clave;
  } else {
    const std::string trabajo = "ut_" + clave;
    if (ahora - cambio > 0.4) GenerarCon(trabajo, L"--vista-cac2 --forma-vista " + fs::path(Num(g_forma_cac2)).wstring() +
        L" --clave " + fs::path(clave).wstring(), malla, "vista_heroe.py", args);
    v.clave_error = trabajo;
    v.aviso = AvisoModelo(trabajo);
    if (v.aviso.empty()) v.aviso = T::T("Preparando esta forma…", "Preparing this form…");
  }
  return v;
}

// Giro actual de la tira `p` en la caja ix0..ix1 x iy0..iy1 (px del area), con su sombra de suelo. HEROE-V03: sacado de
// DibujarVista tal cual.
void PintarTira(ImDrawList* dl, const S::Area& a, const S::Pic& p, float ix0, float iy0, float ix1, float iy1) {
  const int giros = std::max(1, int(p.w / std::max(p.h, 1.0f) + 0.5f));
  const int k = (int(std::floor(g_giro)) % giros + giros) % giros;
  const float tw = p.w / giros;
  // recorte central de cada giro (el modelo de pie ocupa el centro): aspecto 0.6
  const float cw = tw * 0.6f, sx0 = tw * k + (tw - cw) * 0.5f;
  const float hh = iy1 - iy0, ww = std::min(ix1 - ix0, hh * cw / p.h);
  const float cx = (ix0 + ix1) * 0.5f;
  // suelo: sombra eliptica bajo los pies
  dl->AddEllipseFilled(a.At(cx, iy1 - 6), ImVec2(ww * 0.42f * a.s, 10 * a.s), IM_COL32(0, 0, 0, 110));
  S::DrawPic(dl, p, a.At(cx - ww * 0.5f, iy0), a.At(cx + ww * 0.5f, iy1), ImVec4(sx0, 0, sx0 + cw, p.h));
}

void DibujarVista(ImDrawList* dl, const S::Area& a, float t) {
  Marco(dl, a, kPx0, kPy0, kPx1, kPy1, 235);
  const int id = H::Cuerpo(), traje = H::Traje();
  const float ix0 = kPx0 + 34, ix1 = kPx1 - 34, iy0 = kPy0 + 30, iy1 = kPy1 - 104;
  const VistaElegida v = ElegirVista();
  const Modelo3D* m3 = v.m3;
  GuardarTirasCreador(v.reserva ? nullptr : m3);
  const S::Pic p = v.p;
  const std::string& aviso = v.aviso;
  const std::string& clave_error = v.clave_error;
  bool pintada = false;
  if (m3) {   // 3D en vivo
    const float cx = (ix0 + ix1) * 0.5f;
    if (g_cam_preset <= 1)   // cuerpo entero: sombra de contacto bajo los pies; en busto/retrato no hay suelo
      dl->AddEllipseFilled(a.At(cx, iy1 - 0.16f * (iy1 - iy0)), ImVec2(62 * a.s, 8 * a.s), IM_COL32(0, 0, 0, 110));
    static bool dicho = false;
    if (!dicho) {
      dicho = true;
      REXLOG_INFO("dbz3 heroe: vista previa 3D en vivo (ps2::Escena, {} triangulos)", m3->malla.tris.size());
    }
    const auto& malla = FilaPosturaActiva() && !g_forma_cac2 ? MallaCuadro(*m3, 0, ImGui::GetTime()) : m3->malla;
    pintada = Pintar3D(dl, *m3, a.At(ix0 - 20, iy0 - 10), a.At(ix1 + 20, iy1), g_giro * 6.2831853f / 8.0f,
                        &MallaConOcultas(*m3, malla));
  }
  if (!pintada) {
    const S::Pic tira = p ? p : m3 && !CuerpoUT() ? Vista(id, traje, dbz3::RelojT(ImGui::GetTime())) : S::Pic{};
    if (tira) {
      PintarTira(dl, a, tira, ix0, iy0, ix1, iy1);
    } else {
      Cara(dl, a, CuerpoUT() ? H::EstiloId() : id, (ix0 + ix1) * 0.5f, (iy0 + iy1) * 0.5f - 40, 160);
      Texto(dl, a, (ix0 + ix1) * 0.5f, (iy0 + iy1) * 0.5f + 90, D::kSmall,
            HayGenerando() ? std::string(T::T("Preparando la vista previa", "Preparing the preview")) + std::string(size_t(int(ImGui::GetTime() * 3) % 4), '.')
                                 : T::T("Vista previa: retrato", "Preview: portrait"),
            false, true, ix1 - ix0);
    }
  }
  if (!aviso.empty()) {
    const float y = iy1 - 245;
    dl->AddRectFilled(a.At(kPx0 + 12, y), a.At(kPx1 - 12, iy1 + 8), IM_COL32(25, 16, 28, 245), 5 * a.s);
    const auto ruta_log = (Vistas() / (clave_error + ".log")).u8string();
    const std::string mensaje = aviso + "\n\n" + T::T("Registro: ", "Log: ") + std::string(ruta_log.begin(), ruta_log.end());
    dl->AddText(ImGui::GetFont(), 18 * a.s, a.At(kPx0 + 24, y + 12), IM_COL32(255, 220, 150, 255),
                mensaje.c_str(), nullptr, (kPx1 - kPx0 - 48) * a.s);
  }
  if (!clave_error.empty() && clave_error.rfind("f_", 0) == 0) {   // CAC-13: barra de progreso y aviso del tope de ventanas
    int pn = 0, pt = 1;
    std::string ptxt;
    if (EnMarcha(clave_error) && ProgresoClave(clave_error, &pn, &pt, &ptxt)) {
      const float x0 = kPx0 + 30, x1 = kPx1 - 30, y = kPy1 - 96;
      dl->AddRectFilled(a.At(x0, y), a.At(x1, y + 4), IM_COL32(255, 255, 255, 40), 2 * a.s);
      dl->AddRectFilled(a.At(x0, y), a.At(x0 + (x1 - x0) * std::min(pn, pt) / float(pt), y + 4), IM_COL32(255, 200, 90, 230), 2 * a.s);
    }
    if (const TopeInfo* ti = TopeClave(clave_error); ti && ti->excedido) {
      const std::string msg = std::string(T::T("Esta mezcla pasa del tope (", "This mix goes over the limit (")) + std::to_string(ti->ventanas) + "/" +
                              std::to_string(ti->tope) + T::T("): el cuerpo desaparecería en combate. Quita una pieza.",
                                                              "): the body would vanish in battle. Remove a piece.");
      dl->AddText(ImGui::GetFont(), 17 * a.s, a.At(kPx0 + 24, iy1 - 34), IM_COL32(255, 190, 60, 255), msg.c_str(), nullptr, (kPx1 - kPx0 - 48) * a.s);
    }
  }
  if (Xv2() && HayGenerando())   // K: aviso mientras se compone la pieza nueva (se ve el modelo anterior)
    Texto(dl, a, (kPx0 + kPx1) * 0.5f, kPy1 - 112, D::kSmall,
          std::string(T::T("Actualizando el modelo", "Updating the model")) + std::string(size_t(int(ImGui::GetTime() * 3) % 4), '.'),
          false, true, kPx1 - kPx0 - 60);   // bajo el nombre, fuera del marco; puntos animados
  // nombre del heroe, cuerpo + traje y el giro
  Texto(dl, a, (kPx0 + kPx1) * 0.5f, kPy1 - 82, D::kRow, H::NombreMostrado(), true, false, kPx1 - kPx0 - 60);
  Texto(dl, a, (kPx0 + kPx1) * 0.5f, kPy1 - 50, D::kSmall,
        H::NombreCuerpo() + "  -  " + T::T("Traje ", "Costume ") + Num(traje + 1) + "/" + Num(H::NumTrajes()), false, true,
        kPx1 - kPx0 - 60);
  const char* combate = TextoCombate();
  if (*combate) Texto(dl, a, (kPx0 + kPx1) * 0.5f, kPy1 - 22, D::kSmall * 0.85f, combate, false, true, kPx1 - kPx0 - 60);
  (void)t;
}

// HEROE-V03: textos de la fila f de Create/Edit (etiqueta, valor, si lleva flechas, icono del pack y color si es una
// parte de color). Sacado de DibujarLista tal cual; lo comparten el dibujo de siempre y el nuevo.
struct FilaCrear {
  std::string et, val;
  bool flechas = true;
  const char* icono = nullptr;   // pack Dragon HUB (opcional): ingame_ui/hub/heroe_icono_*.png
  const C::Hsv* color = nullptr;
  uint32_t orig = 0;   // CAC-17: color de serie de la entrada (ImU32) mientras su color propio es 0/0/0
};
bool TituloCac12();
bool VestuarioPropio();
FilaCrear TextosFila(int f) {
  C::Heroe& h = Ficha();
  FilaCrear r;
  if (const auto zona=ZonaTinte25(f); !zona.empty()) {
    r.et=NombreTinte25(zona);
    r.val=C::tintes25::Neutro(LeerTinte25(zona)) ? T::T("Original","Original") : T::T("Color propio","Custom color");
    r.flechas=false;
    return r;
  }
  if (FilaCola31(f)) {
    r.et=T::T("Cola saiyan","Saiyan tail");
    r.val=ConCola31(h) ? (h.cola31<0 ? T::T("Sí (fija)","Yes (fixed)") : T::T("Sí (animada)","Yes (animated)")) : T::T("Sin cola","No tail");
    return r;
  }
  if (FilaTalla(f)) {
    r.et=T::T("Talla","Size");
    r.val=NombreTalla(h.talla);
    return r;
  }
  if (Fila25(f)) {
    r.et=T::T("Raza y cuerpo","Race and body");
    const auto* m=Identidad25(h);
    r.val=m ? Nombre25(*m) : g_z.indice25.modelos.empty() ? T::T("Sin modelos","No models") : T::T("Elegir","Choose");
    r.flechas=false;
    return r;
  }
  if (!g_edit && f == 0 && Editor100() && TituloCac12() && VestuarioPropio()) {
    r.et = T::T("Vestuario", "Wardrobe");
    r.val = T::T("Pruébatelo", "Try it on");
    r.flechas = false;
    return r;
  }
  if (const int k=Grupo20(f); k>=0) {
    const auto& c=Banco20();
    r.et=T::T(c.Etiqueta(k,false),c.Etiqueta(k,true));
    MO::Seleccion s;
    if (!c) r.val=MO::RegionUS() ? T::T("Falta el proveedor","Missing provider") : T::T("Solo versión US","US version only");
    else if (h.mod20.empty()) r.val=T::T("Clásico","Classic");
    else if (!c.Leer(h.mod20,s)) r.val=T::T("Falta el modelo","Missing model");
    else if (k==MO::Modelo) {
      const auto* p = MO::Portada(MO::Taller(h));
      const bool taller = H::ArgsFicha(H::Cuerpo(),H::Traje()).find(";taller20=") != std::string::npos;
      r.val = taller && p ? std::string(p->nombre) : std::string(T::T(c.Plantilla(h.mod20,false),c.Plantilla(h.mod20,true)));
      if (const auto* m=Identidad25(h); m && taller) r.val=T25::NombreVisible(m->nombre);
    }
    else if (k==MO::Rostro) r.val=T::T(MO::NombreCara(s[MO::Cabeza].ends_with(MO::kRoca),false),MO::NombreCara(s[MO::Cabeza].ends_with(MO::kRoca),true));
    else if (const auto* o=c.Buscar(k,s[k])) r.val=T::T(o->es.c_str(),o->en.c_str());
    r.flechas=false;
    return r;
  }
  if (Editor100() && Plantilla100(f)) {
    r.et = T::T("Plantillas", "Templates");
    r.val = T::T("Elegir guerrero", "Choose a warrior");
    r.flechas = false;
    return r;
  }
  std::string& et = r.et;
  std::string& val = r.val;
  const char*& icono = r.icono;
  if (EsFilaAleatorio(f)) {
    r.et = T::T("Aleatorio", "Random outfit");
    r.val = g_azar_candidato ? T::T("Preparando la vista previa", "Preparing the preview") : "A";
    r.flechas = false;
    return r;
  }
  // Se comparte la fila de forma, no un segundo selector que pueda apuntar a otra cápsula.
  if (EsFilaFormaCac2(f)) {
    r.et = T::T("Ver forma", "View form");
    r.val = g_forma_cac2 ? T::T("Forma ", "Form ") + Num(g_forma_cac2) : T::T("Base", "Base");
    if (g_caps_cac2[g_forma_cac2] > 0) r.val += T::T(" · Cápsula ", " · Capsule ") + Num(g_caps_cac2[g_forma_cac2]);
    if (g_forma_cac2 && !Activo20() && H::RecetaFormaCac2()) {
      const int ri = H::FormaReceta(g_forma_cac2);
      r.val += ri < 0 ? T::T(" · Original", " · Original") : " · " + H::RecetaNombre(ri);
    }
    if (!g_estado_forma_cac2.empty()) r.val = g_estado_forma_cac2;
    return r;
  }
  if (EsFilaPoseCac(f)) {
    r.et = T::T("Pose de pie", "Standing pose");
    r.val = NombrePose(h.pose_espera);
    return r;
  }
  if (EsFilaPosturaCac18(f)) {
    r.et = T::T("Espera · A hueso / Y eje", "Idle · A bone / Y axis");
    const auto huesos = PosturaHuesos();
    if (huesos.empty()) r.val = T::T("Sin pistas disponibles", "No tracks available");
    else {
      const auto& n = huesos[size_t(g_postura_hueso)];
      const auto giros = LeerGirosPostura(h);
      const auto it = giros.find(n + "," + Num(g_postura_eje));
      r.val = n + " " + "XYZ"[g_postura_eje] + " · " + Num(it == giros.end() ? 0 : it->second) + "°";
    }
    return r;
  }
  if (EsFilaFotoCac2(f)) {
    r.et = T::T("Pose del retrato", "Portrait pose");
    r.val = h.foto_pose == 0 ? T::T("Automática", "Automatic") :
        std::string(h.foto_pose == 1 ? T::T("Brazos bajos", "Arms down") : T::T("Brazos abiertos", "Arms out")) +
        " · " + Num(h.foto_yaw) + "°";
    return r;
  }
  if (f >= FilaReceta() && f < FilaBotones()) {
    if (f == FilaReceta()) {
      et = T::T("Traje guardado", "Saved costume");
      val = RecetaEtiqueta(g_receta_sel);
    } else {
      r.flechas = false;
      et = f == FilaReceta() + 1 ? T::T("Compartir código", "Share code") : T::T("Pegar código", "Paste code");
      val = f == FilaReceta() + 1 && !g_codigo_texto.empty() ? g_codigo_texto : "";
    }
    return r;
  }
  if (EsFilaTex(f)) {
    et = T::T("Textura", "Texture");
    const auto& l = TcLista();
    if (l.empty()) val = T::T("(se prepara la vista)", "(preparing preview)");
    else {
      const TcTex& t = l[size_t(std::min(g_tc_tex, int(l.size()) - 1))];
      val = std::string(T::T("Textura ", "Texture ")) + Num(std::min(g_tc_tex, int(l.size()) - 1) + 1) + " / " + Num(int(l.size())) + "  (" + t.zona + ")";
    }
    return r;
  }
  if (EsFilaEnt(f)) {
    const C::Hsv* c = TcColorActual();
    et = std::string(T::T("Entrada ", "Entry ")) + Num(g_tc_ent + 1) + " / 6";
    if (!c) { val = T::T("(se prepara la vista)", "(preparing preview)"); return r; }
    const auto& l = TcLista();
    const TcTex& t = l[size_t(std::min(g_tc_tex, int(l.size()) - 1))];
    r.orig = IM_COL32(t.rgb[g_tc_ent][0], t.rgb[g_tc_ent][1], t.rgb[g_tc_ent][2], 255);
    r.color = c;
    val = c->h == 0 && c->s == 0 && c->v == 0 ? std::string(T::T("Original", "Original")) : std::string(T::T("Color propio", "Custom color"));
    r.flechas = true;
    return r;
  }
  if (const C::Hsv* c = ColorDeFila(f)) {
    r.color = c;
    et = NombreColor(f);
    val = c->h == 0 && c->s == 0 && c->v == 0 ? std::string(T::T("Original", "Original"))
                                              : std::string(T::T("Color propio", "Custom color"));
    r.flechas = false;
    return r;
  }
  const int b3 = ZonaB3Fila(f);
  if (Xv2() && f < 7) {   // C4: piezas de XV2 (pelo, cara, torso, piernas, botas, guantes)
    et = H::NombreTipoXv2(f);
    const auto lst = H::PiezasXv2(H::Cuerpo(), f);
    int k = 0;
    for (size_t i = 0; i < lst.size(); ++i)
      if (lst[i] == h.xv2[f]) k = int(i);
    val = lst.empty() ? std::string(T::T("(no disponible)", "(not available)"))
                      : std::string(T::T("Pieza ", "Piece ")) + Num(k + 1) + " / " + Num(int(lst.size()));
  } else if (b3 >= 0) {
    if (const int raza = RazaB3UI(); raza && b3 >= dbz3::razas_b3::Numero(raza)) {   // CACPIEZAS
      const int k = b3 - dbz3::razas_b3::Numero(raza);
      const int fp = FamPropia();
      et = T::T(dbz3::piezas_raza::ZonaDe(fp, k).es, dbz3::piezas_raza::ZonaDe(fp, k).en);
      val = std::string(T::T(dbz3::piezas_raza::Nombre(fp, h.orig, k, false).c_str(), dbz3::piezas_raza::Nombre(fp, h.orig, k, true).c_str()));
    } else if (const int raza = RazaB3UI()) {
      et = T::T(dbz3::razas_b3::Etiqueta(raza, b3, false), dbz3::razas_b3::Etiqueta(raza, b3, true));
      val = dbz3::razas_b3::Nombre(raza, h.b3_piezas, b3);
    } else if (b3 >= 5) {   // CAC-15: Capa 1-4
      et = std::string(T::T("Capa ", "Layer ")) + Num(b3 - 4);
      val = NombreCapa(h.capas[b3 - 5]);
    } else {
      et = T::T(kB3ZonaEs[b3], kB3ZonaEn[b3]);
      val = NombrePiezaB3(b3, PiezaB3(h, b3));
    }
  } else if (f == 0 && PeinadoRaza()) {
    const int fp = PeinadoRaza();
    const auto& z = dbz3::piezas_raza::ZonaDe(fp, 0);
    et = T::T(z.es, z.en);
    val = std::string(T::T(dbz3::piezas_raza::Nombre(fp, h.orig, 0, false).c_str(), dbz3::piezas_raza::Nombre(fp, h.orig, 0, true).c_str()));
  } else if (g_edit && f == 3) {
    et = T::T("Rostro", "Face");
    const int k = std::clamp(h.cara, 0, kNumRostros - 1);
    val = T::T(kRostros[k][0], kRostros[k][1]);
  } else if (g_edit) {
    et = T::T("Pelo", "Hair");
    // studies 8 fase 2: el 1 es el pelo propio del cuerpo; 2..10 = piezas UT (vista_heroe.py buscar_pelo)
    if (PeloComunCac2()) {
      const int legado = std::clamp(h.pelo, 0, kNumPelos - 1);
      val = legado ? kPelosNativos[legado] : T::T("Del cuerpo", "Body's own");
      if (DonantesPeloCac2()) for (auto [fid, nombre] : kPelosCac2)
        if (h.pelo_fid_cac2 == fid) val = std::string(nombre) + T::T(" · Base", " · Base");
      if (std::any_of(std::begin(h.capas), std::end(h.capas), [](const C::Capa& c) { return c.fid >= 0 && c.parte == 0; }))
        val += T::T(" (capa prioritaria)", " (layer takes priority)");
    } else val = h.pelo == 0 ? std::string(T::T("Peinado 1 (del cuerpo)", "Hairstyle 1 (body's own)")) + " / " + Num(kNumPelos)
                      : std::string(T::T("Peinado ", "Hairstyle ")) + Num(h.pelo + 1) + " (" + (H::Xv2PiezasActivas() ? "UT" : kPelosNativos[h.pelo]) + (H::Xv2PiezasActivas() ? "" : ", beta") + ") / " + Num(kNumPelos);
  } else if (f == 0) {
    et = T::T("Traje", "Costume");
    icono = "hub/heroe_icono_traje";
    val = H::TrajeAnadido();
    val = val.empty() ? T::T("Traje ", "Costume ") + Num(H::Traje() + 1) : Num(H::Traje() + 1) + " \xC2\xB7 " + val;
    if (H::Cuerpo() == 11 && H::Traje() < 4 && h.b3_piezas[0] < 0) {
      switch (H::Traje()) {
        case 0: val = T::T("Gi y fajín", "Gi and sash"); break;
        case 1: val = T::T("Bufanda y pantalón ancho", "Scarf and loose trousers"); break;
        case 2: val = T::T("Turbante y capa larga", "Turban and long cape"); break;
        case 3: val = "Daimao"; break;
      }
    }
  } else if (EsFilaQuitar(f)) {
    et = T::T("Quitar pieza", "Remove part");
    const int n = TirasActuales().base;
    int quitadas = 0;
    for (int i = 0; i < 64; ++i) quitadas += int(Ocultas() >> i & 1);
    val = !n ? std::string(T::T("(no disponible)", "(not available)"))
             : std::string(T::T("Parte ", "Part ")) + Num(std::min(g_parte, n - 1) + 1) + " / " + Num(n) +
                   ((Ocultas() >> g_parte & 1) ? T::T(" (quitada)", " (removed)") : "") +
                   (quitadas ? "  ·  " + Num(quitadas) + T::T(" quitadas", " removed") : std::string());
  } else if (EsFilaMechon(f)) {
    et = T::T("Mechón de capa", "Layer lock");
    const auto v = TirasActuales().mechones;
    if (v.empty()) {
      val = T::T("(sin capa de pelo)", "(no hair layer)");
    } else {
      const int id = v[size_t(std::min(g_mechon, int(v.size()) - 1))];
      val = std::string(T::T("Capa ", "Layer ")) + Num((id - 64) / 47 + 1) + " · " + Num((id - 64) % 47 + 1) + " / " + Num(int(v.size())) +
            (MechonQuitado(id) ? T::T(" (quitado)", " (removed)") : "");
    }
  } else if (f == FilaLogo()) {
    et = T::T("Logo", "Logo mark");
    icono = S::Img("hub/heroe_icono_emblema_estrella") ? "hub/heroe_icono_emblema_estrella" : "hub/heroe_icono_logo";
    const int k = std::clamp(h.logo, 0, kNumLogos - 1);
    val = T::T(kLogos[k][0], kLogos[k][1]);
  } else {
    et = "Scouter";
    icono = "hub/heroe_icono_scouter";
    val = h.scouter ? "ON" : "OFF";
  }
  return r;
}

void DibujarLista(ImDrawList* dl, const S::Area& a, float t) {
  const int n = Filas() - 1;
  const float y1 = kLy0 + 2 * D::kPad + Paso() * n;
  Marco(dl, a, kLx0, kLy0, kLx1, y1);
  const float xm = 700, xv = (xm + 40 + kLx1 - D::kLine) * 0.5f;   // etiqueta | valor
  for (int f = 0; f < n; ++f) {
    const float y = kLy0 + D::kPad + Paso() * (f + 0.5f);
    const bool sel = f == g_fila && g_panel < 0;
    if (sel) D::Stripe(dl, a, kLx0, y - Paso() * 0.5f + 2, kLx1, y + Paso() * 0.5f - 2, t);
    const FilaCrear r = TextosFila(f);
    const std::string& et = r.et;
    const std::string& val = r.val;
    const bool flechas = r.flechas;
    const char* icono = r.icono;
    if (const C::Hsv* c = r.color) {
      Muestra(dl, a, xm + 40, y - 14, xm + 92, y + 14, ColorHsv(*c));
      Texto(dl, a, xv + 40, y, D::kRow, val, sel, false, kLx1 - xm - 160);
    } else {
      Texto(dl, a, xv, y, D::kRow, val, sel, false, kLx1 - xm - 120);
    }
    if (icono)
      if (const S::Pic ic = S::Img(icono)) S::DrawPic(dl, ic, a.At(kLx0 + 14, y - 24), a.At(kLx0 + 62, y + 24), ImVec4(0, 0, 0, 0), sel ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 190));
    Texto(dl, a, (kLx0 + xm) * 0.5f + 10, y, D::kRow, et, sel, !sel, xm - kLx0 - 30);
    if (sel && flechas) S::Arrows(dl, a.At(xm + 20, y - Paso() * 0.5f), a.At(kLx1 - 14, y + Paso() * 0.5f), 32 * a.s, t);
  }
  // botones Confirmar / Atras / Reset / Nombre / Exportar (/ Importar si dbz3_heroe_importar)
  const int nb_n = NumBotones();
  const float hueco = nb_n == 6 ? 12.0f : 20.0f;
  const float by0 = y1 + 18, by1 = by0 + 62, bw = (kLx1 - kLx0 - hueco * (nb_n - 1)) / nb_n;
  const char* nb[6] = {T::T("Confirmar", "Confirm"), T::T("Atrás", "Back"), T::T("Restablecer", "Reset"), T::T("Nombre", "Name"),
                       T::T("Exportar", "Export"), T::T("Importar", "Import")};
  for (int b = 0; b < nb_n; ++b) {
    const float x0 = kLx0 + (bw + hueco) * b, x1 = x0 + bw;
    const bool sel = g_fila == FilaBotones() && g_boton == b && g_panel < 0;
    Marco(dl, a, x0, by0, x1, by1);
    if (sel) D::Stripe(dl, a, x0, by0 + 8, x1, by1 - 8, t);
    Texto(dl, a, (x0 + x1) * 0.5f, (by0 + by1) * 0.5f, D::kRow, nb[b], sel, !sel, bw - 40);
  }
  // linea de ayuda (UT: "Select brightness.")
  const float hy0 = by1 + 16, hy1 = hy0 + 58;
  Marco(dl, a, kLx0, hy0, kLx1, hy1, 200);
  Texto(dl, a, (kLx0 + kLx1) * 0.5f, (hy0 + hy1) * 0.5f, D::kSmall, Ayuda(), false, false, kLx1 - kLx0 - 70);
}

void DibujarPanel(ImDrawList* dl, const S::Area& a, float t) {
  C::Hsv* c = ColorDeFila(g_panel);
  if (c && EsFilaEnt(g_panel)) c = &g_panel_texcol;
  if (!c) return;
  const int n = Filas() - 1;
  const float y1 = kLy0 + 2 * D::kPad + Paso() * n;
  Marco(dl, a, kLx0, kLy0, kLx1, y1, 245);
  const float cab = kLy0 + D::kPad + 30;
  Texto(dl, a, (kLx0 + kLx1) * 0.5f - 60, cab, D::kHead, NombreColor(g_panel) + ": " + T::T("color propio", "custom color"),
        true, false, kLx1 - kLx0 - 260);
  Muestra(dl, a, kLx1 - 150, cab - 22, kLx1 - 60, cab + 22, ColorHsv(*c));
  const char* nom[3] = {T::T("Tono", "Hue"), T::T("Saturación", "Saturation"), T::T("Brillo", "Brightness")};
  const int val[3] = {c->h, c->s, c->v};
  const float paso = std::min(90.0f, (y1 - cab - 60) / 3);
  for (int k = 0; k < 3; ++k) {
    const float y = cab + 56 + paso * (k + 0.5f);
    const bool sel = k == g_canal;
    if (sel) D::Stripe(dl, a, kLx0, y - paso * 0.5f + 4, kLx1, y + paso * 0.5f - 4, t);
    Texto(dl, a, kLx0 + 110, y, D::kRow, nom[k], sel, !sel, 160);
    Barra(dl, a, kLx0 + 210, y + 4, kLx1 - 140, k, *c);
    Texto(dl, a, kLx1 - 80, y, D::kRow, Num(val[k]), sel, false, 90);
    if (sel) S::Arrows(dl, a.At(kLx0 + 186, y - paso * 0.42f), a.At(kLx1 - 118, y + paso * 0.42f), 30 * a.s, t);
  }
}

// Lista de recetas del boton Importar: tapa la columna de la derecha (la de la vista previa se sigue viendo).
void DibujarImportar(ImDrawList* dl, const S::Area& a, float t) {
  if (!g_imp_abierto) return;
  const int filas = Filas() - 1;
  const float y1 = kLy0 + 2 * D::kPad + Paso() * filas;
  Marco(dl, a, kLx0, kLy0, kLx1, y1, 248);
  const float cab = kLy0 + D::kPad + 30;
  Texto(dl, a, (kLx0 + kLx1) * 0.5f, cab, D::kHead,
        T::T("Importar un personaje de otro juego", "Import a character from another game"), true, false, kLx1 - kLx0 - 60);
  if (g_imp_lista.empty()) {
    Texto(dl, a, (kLx0 + kLx1) * 0.5f, (cab + y1) * 0.5f, D::kRow, T::T("No se ha encontrado nada.", "Nothing found."), false, false,
          kLx1 - kLx0 - 60);
    return;
  }
  const float paso = 40;   // no Paso(): se encoge con las filas del creador y las recetas se pisan
  const int vis = std::max(1, int((y1 - cab - 60) / paso));
  const int n = int(g_imp_lista.size());
  const int first = std::clamp(g_imp_sel - vis / 2, 0, std::max(0, n - vis));
  const int last = std::min(n, first + vis);
  for (int i = first; i < last; ++i) {
    const fs::path& r = g_imp_lista[size_t(i)];
    const bool sel = i == g_imp_sel;
    const float y = cab + 50 + paso * (i - first + 0.5f);
    if (sel) D::Stripe(dl, a, kLx0, y - paso * 0.5f + 4, kLx1, y + paso * 0.5f - 4, t);
    const std::string et = NombreReceta(r);
    Texto(dl, a, (kLx0 + kLx1) * 0.5f, y, D::kRow, et, sel, !sel, kLx1 - kLx0 - 60);
  }
}

// Nombre del heroe: rejilla de letras con el mando (A escribe, X borra, Y acepta, B cancela). Hasta 16 bytes (PonerNombre).
bool g_nom_abierto = false;
std::string g_nom_txt;
int g_nom_cur = 0;
const std::vector<std::string>& LetrasNombre() {
  static const std::vector<std::string> v = [] {
    std::vector<std::string> r;
    for (char c = 'A'; c <= 'Z'; ++c) r.push_back(std::string(1, c));
    for (const char* s : {"\xC3\x91", "\xC3\x81", "\xC3\x89", "\xC3\x8D"}) r.push_back(s);
    for (char c = 'a'; c <= 'z'; ++c) r.push_back(std::string(1, c));
    for (const char* s : {"\xC3\xB1", "\xC3\xA1", "\xC3\xA9", "\xC3\xAD"}) r.push_back(s);
    for (const char* s : {"\xC3\x93", "\xC3\x9A", "\xC3\xB3", "\xC3\xBA", "\xC3\xBC", " ", "-", ".", "'", "!"}) r.push_back(s);
    for (char c = '0'; c <= '9'; ++c) r.push_back(std::string(1, c));
    return r;
  }();
  return v;
}
void BorrarLetra(std::string& s) {
  while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back();
  if (!s.empty()) s.pop_back();
}
// CAC-12: LB/RB cambian entre Nombre y Titulo (dbz3_cac12_pantallas); g_nom_otro guarda el texto del otro campo.
int g_nom_campo = 0;
std::string g_nom_otro;
void NombreEntrada(uint16_t p) {
  const int n = int(LetrasNombre().size());
  if (g_nom_receta < 0 && TituloCac12() && (p & (kLb | kRb))) {
    std::swap(g_nom_txt, g_nom_otro);
    g_nom_campo ^= 1;
    REXLOG_INFO("dbz3 heroe: CAC-12: teclado: {}", g_nom_campo ? "titulo" : "nombre");
  }
  constexpr int kCols = 10;
  if (p & kLeft) g_nom_cur = (g_nom_cur + n - 1) % n;
  if (p & kRight) g_nom_cur = (g_nom_cur + 1) % n;
  if (p & kUp) g_nom_cur = (g_nom_cur + n - kCols) % n;
  if (p & kDown) g_nom_cur = (g_nom_cur + kCols) % n;
  if (p & kA) {
    const std::string& l = LetrasNombre()[size_t(g_nom_cur)];
    if (g_nom_txt.size() + l.size() <= (g_nom_receta >= 0 || g_nom_campo ? 24u : 16u)) g_nom_txt += l;
  }
  if (p & kX) BorrarLetra(g_nom_txt);
  if (p & kB) { g_nom_abierto = false; g_nom_receta = -1; g_nom_campo = 0; return; }
  if ((p & kY) && !g_nom_txt.empty() && g_nom_txt.find_first_not_of(' ') != std::string::npos) {
    if (g_nom_receta >= 0) {
      const bool ok = H::RecetaGuardar(g_nom_receta, g_nom_txt, false);
      if (ok && std::getenv("DBZ3_TEST_CAC10_HUECO"))
        REXLOG_INFO("dbz3 heroe: CAC-10: receta {} preparada", g_nom_receta + 1);
      g_receta_aviso = ok ? T::T("Traje preparado. Confirma para guardar.", "Costume ready. Confirm to save.")
                          : T::T("No se pudo guardar el traje.", "Could not save the costume.");
      g_nom_receta = -1;
      g_nom_abierto = false;
      return;
    }
    if (g_nom_campo) std::swap(g_nom_txt, g_nom_otro), g_nom_campo = 0;
    H::PonerNombre(g_nom_txt);
    Ficha().nombre = H::Nombre();
    REXLOG_INFO("dbz3 heroe: nombre = {}", H::Nombre());
    if (TituloCac12()) {
      Ficha().titulo = g_nom_otro.substr(0, 24);
      REXLOG_INFO("dbz3 heroe: CAC-12: titulo = {}", Ficha().titulo);
    }
    g_nom_abierto = false;
  }
}
void NombreDibujo(ImDrawList* dl, const S::Area& a, float t) {
  constexpr int kCols = 10;
  const auto& v = LetrasNombre();
  const int filas = (int(v.size()) + kCols - 1) / kCols;
  const float y1 = kLy0 + 2 * D::kPad + Paso() * (Filas() - 1);
  Marco(dl, a, kLx0, kLy0, kLx1, y1, 245);
  const std::string cursor = std::fmod(t, 1.0f) < 0.5f ? "_" : " ";
  if (g_nom_receta < 0 && TituloCac12()) {   // CAC-12: los dos campos; el activo, dorado y con cursor
    const float w = (kLx1 - kLx0 - 60) * 0.5f;
    const std::string nom = g_nom_campo ? g_nom_otro : g_nom_txt + cursor, tit = g_nom_campo ? g_nom_txt + cursor : g_nom_otro;
    Texto(dl, a, kLx0 + 30 + w * 0.5f, kLy0 + 44, D::kRow, std::string(T::T("Nombre: ", "Name: ")) + nom, !g_nom_campo, g_nom_campo, w);
    Texto(dl, a, kLx0 + 30 + w * 1.5f, kLy0 + 44, D::kRow, std::string(T::T("Título: ", "Title: ")) + tit, g_nom_campo, !g_nom_campo, w);
  } else
  Texto(dl, a, (kLx0 + kLx1) * 0.5f, kLy0 + 44, D::kHead, g_nom_txt + cursor, true, false, kLx1 - kLx0 - 60);
  const float gy0 = kLy0 + 90, cw = (kLx1 - kLx0 - 40) / kCols, ch = std::min(56.0f, (y1 - gy0 - 16) / filas);
  for (int i = 0; i < int(v.size()); ++i) {
    const float x = kLx0 + 20 + cw * (i % kCols), y = gy0 + ch * (i / kCols);
    const bool sel = i == g_nom_cur;
    if (sel) D::Stripe(dl, a, x + 2, y + 2, x + cw - 2, y + ch - 2, t);
    Texto(dl, a, x + cw * 0.5f, y + ch * 0.5f, D::kRow, v[size_t(i)], sel, !sel, cw);
  }
}

}  // namespace

bool EnEdit() { return g_edit; }

void PedirVista(int id, int traje) {
  ReintentarVistas();
  std::error_code ec;
  fs::path malla = VistaPng(id, traje);
  malla.replace_extension(".malla");
  if (!fs::exists(VistaPng(id, traje), ec) || !fs::exists(malla, ec)) Generar(id, traje);
}

// studies 9: monta mods/heroe_propio = el heroe de la ficha como PERSONAJE NUEVO (ID propio en el roster: nombre de la
// ficha, modelo con los colores, el logo y el peinado UT, moveset del estilo). El juego lo carga al arrancar (roster_build
// en JUGAR): hasta reiniciar, el combate sale como antes (estilo + cuerpo). Antes: traje extra heroe_fichaN (studies 8).
// Menu nativo de deseos en la historia del Heroe (campaigns.cpp avisa cada cuadro del menu): solo el registro de la fila
std::atomic<int> g_deseo_fila{-1};
std::atomic<int> g_deseo_filas{0};             // HEROE-V04 (08): filas del menu y cuando se aviso por ultima vez (ms),
std::atomic<long long> g_deseo_ms{-100000};    // para que el aspecto nuevo (heroe_v2_shenron.inl) sepa que esta en pantalla
long long MsDeseo() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
void AvisarMenuDeseo(int fila, int filas) {
  if (static bool panel = false; !panel) panel = true, dbz3::modos::AsegurarPanel();   // HEROE-V05
  if (g_deseo_fila.exchange(fila) != fila) REXLOG_INFO("dbz3 heroe: menu de deseos: fila {} de {}", fila + 1, filas);
  g_deseo_filas = filas;
  g_deseo_ms = MsDeseo();
}
void LimpiarMenuDeseo() { g_deseo_ms = -100000; }
bool MenuDeseo(int* fila, int* filas) {
  if (MsDeseo() - g_deseo_ms.load() > 250) return false;
  *fila = g_deseo_fila.load();
  *filas = g_deseo_filas.load();
  return true;
}
bool MontajeFallido() { return g_montaje_fallo; }
bool Montando() {   // el personaje del heroe se esta montando
  std::lock_guard<std::mutex> lk(g_gen_mu);
  return std::any_of(g_generando.begin(), g_generando.end(), [](const auto& c) { return c.rfind("combate_", 0) == 0; });
}
bool Ocupado(float* frac) {   // algo en marcha (montaje o vista previa); frac < 0 = sin medida
  *frac = -1;
  std::lock_guard<std::mutex> lk(g_gen_mu);
  for (const auto& c : g_generando) {
    int n = 0, total = 1;
    std::string texto;
    if (ProgresoClave(c, &n, &total, &texto)) *frac = float(n) / float(total);
  }
  return !g_generando.empty();
}
bool FaltaRotuloNombre() {
  std::error_code ec;
  return H::IdPropio() >= 0 && (!H::HistoriaMontada() || !fs::exists(dbz3::ModsRoot() / "heroe_nombres" / "nombres.json", ec));
}
// El titulo de cada saga va pintado en su imagen: al cambiar de idioma se rehace (una vez por sesion, por si no saliera).
bool g_idioma_rehecho = false;
bool HistoriaEnOtroIdioma() {
  if (g_idioma_rehecho) return false;
  std::ifstream f(dbz3::ModsRoot() / ("historia_heroe_" + Num(H::CasillaDu())) / ".idioma");
  uint32_t montado = 0;
  return !(f >> montado) || montado != REXCVAR_GET(user_language);
}
void PedirCombate(bool reintentar) {
  if (Activo20() && !MO::Vigente(H::Cuerpo(),H::Traje(),Ficha())) {
    g_z.aviso=AvisoBanco20(T::T("Falta el proveedor. Combate sin preparar.","Missing provider. Battle model not built."));
    REXLOG_ERROR("CaC mod20: falta el proveedor o el banco del cuerpo {}",H::Cuerpo());
    return;
  }
  const std::string args = H::ArgsPropio();
  const fs::path hecho = dbz3::ModsRoot() / "heroe_propio" / "ficha.txt";
  std::error_code ec;
  const char* sin_py = std::getenv("DBZ3_TEST_SIN_PYTHON");   // prueba (pruebas.py): sin cache, para ver el aviso del montaje fallido
  if (!(sin_py && *sin_py == '1') && fs::exists(hecho, ec)) {
    std::ifstream f(hecho);
    std::string l;
    std::getline(f, l);
    while (!l.empty() && (l.back() == 13 || l.back() == ' ')) l.pop_back();
    const bool otro_idioma = HistoriaEnOtroIdioma();
    g_idioma_rehecho |= otro_idioma;
    if (l == args && !otro_idioma && H::HistoriaMontada() && fs::exists(dbz3::ModsRoot() / "heroe_nombres" / "nombres.json", ec))
      return;   // ya esta hecho con estos valores (y su historia de DU y el rotulo del nombre montados)
  }
  REXLOG_INFO("dbz3 heroe: el heroe propio de la ficha {}: se monta ({})", H::FichaNumero(), args);
  const std::string con_donante = args + ";donante=" + Num(H::DonanteCombate());
  const std::string clave = "combate_" + ClaveFicha(args);
  if (reintentar) {   // A en la ficha: como máximo una generación por pulsación.
    std::lock_guard<std::mutex> lk(g_gen_mu);
    if (g_fallidas.erase(clave)) g_error_modelo.erase(clave);
  }
  GenerarCon(clave,
             // studies 9b: UTF-8 -> UTF-16 (fs::path(std::string) usa la pagina ANSI y rompe los acentos del nombre)
             L"--combate " + fs::path(Num(H::FichaNumero())).wstring(),
             hecho, "vista_heroe.py", con_donante);
}

void AbrirCrear(bool edit) {
  PrecalentarVistas();
  g_azar_candidato.reset();
  g_azar_fallo = false;
  g_receta_sel = 0;
  g_nom_receta = g_receta_armada = -1;
  g_codigo_clave.clear(); g_codigo_ficha.clear(); g_codigo_texto.clear(); g_receta_aviso.clear();
  g_edit = edit;
  g_tab_cac2 = edit ? 2 : 0;
  g_fila = g_boton = g_canal = 0;
  if (const char* e = std::getenv("DBZ3_CAC_FILA"); e && !edit && PiezasB3UI() && !RazaB3UI()) {   // PRUEBA: fila de pieza B3
    constexpr const char* zonas[] = {"pieza_torso", "pieza_piernas", "pieza_guantes", "pieza_botas", "pieza_accesorios"};
    for (int z = 0; z < 5; ++z)
      if (std::strcmp(e, zonas[z]) == 0) g_fila = 5 + z;
  }
  g_panel = -1;
  g_imp_abierto = false;
  g_antes = Ficha();
  if (Editor100()) {
    g_z = {};
    g_z.inicio = Z::Capturar();
    g_z.aspecto = H::ArgsReceta();
    g_z.plantillas = Z::Plantillas();
    if (MO::Habilitado() && MO::RegionUS() && !Xv2()) {
      g_z.indice25=T25::Leer(Juego()/"cac_taller20");
      if (g_z.indice25.presente) {
        if (!edit) g_fila=FilaBotones()+1;
        if (g_z.indice25.modelos.empty())
          g_z.aviso=T::T("No hay modelos disponibles.","No models available.");
        else if (MO::VinculoTaller(Ficha().taller20) && !Identidad25(Ficha()) && g_z.indice25.omitidos)
          g_z.aviso=T::T("Biblioteca incompleta. Se conserva tu ficha.","Incomplete library. Your character is unchanged.");
      }
    }
    g_nom_abierto = false;
    if (MO::Habilitado() && !MO::RegionUS()) g_z.aviso = MO::AvisoRegion();
  }
  g_historial_creador.reset();
  g_aspecto_antes_panel.reset();
  g_forma_cac2 = 0;
  g_caps_cac2.fill(-1);
  g_estado_forma_cac2.clear();
  g_traje_antes = H::Traje();
  g_giro_mano = -1e9;
  g_pose_sync = true;
  PedirVista(H::Cuerpo(), H::Traje());
  // El atuendo inicial ya se conoce. Sólo las sucesivas ediciones necesitan
  // esperar 400 ms a que se estabilicen las pulsaciones del selector.
  if (!H::CuerpoPropio(H::Cuerpo()) && (!H::FichaNativa() || H::PosturaCac18() || H::Cuerpo() == 34) &&
      !std::getenv("DBZ3_TEST_MODELO_PREVIA")) {
    const auto args = ArgsVista(H::Cuerpo(), H::Traje());
    const auto clave = ClaveFicha(args);
    const auto destino = Vistas() / (clave + ".malla");
    std::error_code ec;
    if (!fs::exists(destino, ec) && !Generando2("ut_" + clave))
      GenerarVistaFicha(clave, clave, args, destino);
  }
  REXLOG_INFO("dbz3 heroe: {} abierto (ficha {}, cuerpo {}, traje {}, logo {}, scouter {}, pelo {})", edit ? "Edit" : "Create",
              C::SlotActivo() + 1, H::Cuerpo(), H::Traje() + 1, g_antes.logo, g_antes.scouter, g_antes.pelo);
  if (ArcosianoUI()) REXLOG_INFO("dbz3 heroe: Arcosiano: seis selectores originales disponibles");
  if (g_lista_pend && !edit) {   // CAC-12: Compartir / Pegar codigo desde la lista: la pestana Recetas en esa fila
    g_tab_cac2 = 3;
    g_fila = FilaReceta() + g_lista_pend;
    PedirCodigo(g_lista_pend == 2);
    REXLOG_INFO("dbz3 heroe: CAC-12: lista: {}", g_lista_pend == 2 ? "pegar codigo" : "compartir");
  }
  g_lista_pend = 0;
}

namespace {
S::Pic PicPng(Tira& t, const fs::path& f, double ahora, double cada);
S::Pic PicPng(const fs::path& f, double ahora);
}
// Fondo del Modo Heroe otra vez encima del anfitrion (lo dibuja modos.cpp antes): estas pantallas usan toda el area,
// como las de UT, y la vista previa / la lista no deben tener al anfitrion asomando por detras.
// `propio`: fondo opcional del pack Dragon HUB (ingame_ui/hub/heroe_fondo_*.png, 16:9). Sin el pack queda el de siempre.
// Con el: un velo oscuro suave (los fondos son claros) para que el texto se lea.
static void FondoSinAnfitrion(ImDrawList* dl, const S::Area& a, const char* propio = nullptr) {
  const bool con_pack = propio && S::Img(propio);
  const char* fondo = con_pack ? propio : S::Img("heroe_kami") ? "heroe_kami" : "fondo_duelo";
  S::Backdrop(dl, a, fondo);
  if (con_pack) {
    const auto g = S::GuestImage(ImGui::GetIO());
    dl->AddRectFilled(g.p0, g.p1, IM_COL32(0, 8, 28, 110));
  }
  S::Sides(dl, a);
}

void DibujarAvatarUT(ImDrawList* dl, const S::Area& a) {   // G06a: selector con el cuerpo propio
  FondoSinAnfitrion(dl, a, "hub/heroe_fondo_creador");
  if (const auto p = VistaUT(H::Cuerpo(), H::Traje(), dbz3::RelojT(ImGui::GetTime()))) {
    const float frame = p.h;   // fotogramas cuadrados: 12 giros
    S::DrawPic(dl, p, a.At(55, 210), a.At(440, 825), ImVec4(0, 0, frame, p.h));
  }
}

// HEROE-V04: dibujo nuevo de Create/Edit (maquetas 01 y 02). Solo dibuja: la entrada sigue en Crear.
#include "heroe_v2_creador.inl"
#include "heroe_v2_cac12.inl"      // CAC-12: Pruébatelo y modo foto (dbz3_cac12_pantallas)
namespace {
bool TituloCac12() { return REXCVAR_GET(dbz3_cac12_pantallas); }
}  // namespace
#include "heroe_v2_ficha.inl"      // HEROE-V04: ficha del heroe (Principal, maqueta 03)
REXCVAR_DEFINE_BOOL(dbz3_heroe_motivo_maestro, true, "DBZ3/Mods",
                    "Hero: show the actual master selection restriction");

#include "heroe_v2_maestros.inl"   // HEROE-V04: Elige maestro (Maestros, maqueta 05)
#include "heroe_v2_mapa.inl"       // HEROE-V04: Mapa del mundo (MapaUI, maqueta 04)
REXCVAR_DEFINE_BOOL(dbz3_heroe_ayuda_esquiva, true, "DBZ3/Mods",
                    "Hero room: show the dodge slot when Techniques v2 is on");

REXCVAR_DEFINE_BOOL(dbz3_heroe_sala_3d, true, "DBZ3/Mods",
                    "Hero: live native background for Room and Techniques in the hub");
#include "heroe_v2_habitacion.inl"   // Habitacion (maqueta 2, dbz3_heroe_habitacion)
#include "heroe_v2_evolucion.inl"     // Evolucion por raza (maqueta 4, dbz3_heroe_evolucion)

#include "heroe_cac17.inl"
#include "heroe_cac100.inl"

// CAC_XP_POSES: el heroe creado (3D) a la izquierda del resultado del Heroe; sin la pose elegida (o con el ajuste de poses apagado): la guardia.
bool DibujarHeroeFin(ImDrawList* dl, const S::Area& a) {
  if (!REXCVAR_GET(dbz3_heroe_xp_figura) || !REXCVAR_GET(dbz3_heroe_ui_nueva)) return false;
  if (FichaUnica()) {
    // Misma iluminación, tiras ocultas y encuadre del creador. No heredar un zoom de Foto ni mostrar otro anfitrión al cargar.
    const int preset = g_cam_preset, anim = g_anim_v2;
    const float zoom = g_cam_zoom, giro = g_giro;
    g_cam_preset = 1; g_cam_zoom = 1; g_giro = 0;
    g_anim_v2 = kTiposPose[REXCVAR_GET(dbz3_cac_pose_espera) ? std::clamp(Ficha().pose_espera, 0, 3) : 0];
    FiguraV2(dl, v2::Lienzo(a));
    g_cam_preset = preset; g_cam_zoom = zoom; g_giro = giro; g_anim_v2 = anim;
    return true;
  }
  if (CuerpoUT()) return false;
  const VistaElegida v = ElegirVista();
  if (!v.m3) return false;
  const S::Area q = v2::Lienzo(a);
  constexpr float alto = 640, ancho = alto * 342.0f / 464.0f, cx = 335, pies = 794, y0 = pies - 0.94f * alto;
  const int tipo = kTiposPose[REXCVAR_GET(dbz3_cac_pose_espera) ? std::clamp(Ficha().pose_espera, 0, 3) : 0];
  const auto& cuadro = tipo < 0 ? v.m3->malla : MallaCuadro(*v.m3, tipo, dbz3::RelojT(ImGui::GetTime()), tipo == 4);
  const int preset = g_cam_preset;
  const float yaw = g_cam_yaw;
  g_cam_preset = 1, g_cam_yaw = 20.0f;
  dl->AddEllipseFilled(q.At(cx, pies + 32), ImVec2(150 * q.s, 18 * q.s), IM_COL32(0, 0, 0, 100));
  const bool ok = Pintar3D(dl, *v.m3, q.At(cx - ancho * 0.5f, y0), q.At(cx + ancho * 0.5f, y0 + alto), 0.0f, &MallaConOcultas(*v.m3, cuadro));
  g_cam_preset = preset, g_cam_yaw = yaw;
  return ok;
}

// Escenas 3D de la narracion (heroe_escena3d.inl): el guerrero de la partida con su ropa y su forma, en su cuadro.
// Clip 8 = brazos en alto (cargar la definitiva): los brazos no vienen del banco, se giran por el hombro y el codo sobre
// la guardia. Cada cuerpo numera sus huesos a su manera: el brazo se reconoce por el sitio que ocupa en la malla quieta.
const dbz3::ps2::Malla& BrazosEnAlto(const Modelo3D& m, double t) {
  using dbz3::ps2::V3;
  const auto a = std::find_if(m.anims.begin(), m.anims.end(), [](const Modelo3D::Anim& x) { return x.tipo == 0; });
  const size_t nv = m.hueso16.empty() ? m.hueso.size() : m.hueso16.size();
  if (a == m.anims.end() || nv != m.malla.tris.size() * 3) return m.malla;
  const auto vert = [&](size_t i) -> const V3& { return m.malla.tris[i / 3].p[i % 3]; };
  const size_t nh = size_t(m.nhuesos);
  std::vector<V3> lo(nh, {1e9f, 1e9f, 1e9f}), hi(nh, {-1e9f, -1e9f, -1e9f}), c(nh);
  float y0 = 1e9f, y1 = -1e9f;
  for (size_t i = 0; i < nv; ++i) {
    const V3 p = vert(i);
    const size_t h = m.Hueso(i);
    lo[h] = {std::min(lo[h].x, p.x), std::min(lo[h].y, p.y), std::min(lo[h].z, p.z)};
    hi[h] = {std::max(hi[h].x, p.x), std::max(hi[h].y, p.y), std::max(hi[h].z, p.z)};
    y0 = std::min(y0, p.y), y1 = std::max(y1, p.y);
  }
  const float T = y1 - y0;
  for (size_t h = 0; h < nh; ++h) c[h] = {(lo[h].x + hi[h].x) / 2, (lo[h].y + hi[h].y) / 2, (lo[h].z + hi[h].z) / 2};
  const int f = int(std::fmod(std::max(t, 0.0) * a->fps, a->cuadros));
  using M = std::array<float, 12>;
  std::vector<M> w(nh);
  std::memcpy(w.data(), a->m.data() + size_t(f) * nh * 12, nh * sizeof(M));
  const auto quieta = w;
  const auto por = [](const M& x, const M& y) {
    M r;
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 4; ++j) r[i * 4 + j] = x[i * 4] * y[j] + x[i * 4 + 1] * y[4 + j] + x[i * 4 + 2] * y[8 + j] + (j == 3 ? x[i * 4 + 3] : 0);
    return r;
  };
  const auto gira = [](float g, const V3& o) {
    const float k = std::cos(g), s = std::sin(g);
    return M{k, -s, 0, o.x - k * o.x + s * o.y, s, k, 0, o.y - s * o.x - k * o.y, 0, 0, 1, 0};
  };
  for (const float lado : {1.f, -1.f}) {
    size_t mano = nh;
    for (size_t h = 0; h < nh; ++h)
      if (hi[h].y >= lo[h].y && lado * c[h].x > 0 && c[h].y - y0 > .42f * T && c[h].y - y0 < .92f * T &&
          (mano == nh || lado * c[h].x > lado * c[mano].x)) mano = h;
    if (mano == nh) continue;
    const float X = std::abs(c[mano].x);
    std::vector<uint8_t> brazo(nh);
    size_t alto = mano, pecho = nh;
    for (size_t h = 0; h < nh; ++h) {
      brazo[h] = hi[h].y >= lo[h].y && lado * c[h].x > .5f * X && c[h].y - y0 > .42f * T && c[h].y - y0 < .92f * T;
      if (brazo[h] && c[h].y > c[alto].y) alto = h;
    }
    float ya = -1e9f, sx = 0, n = 0;
    for (size_t i = 0; i < nv; ++i) if (brazo[m.Hueso(i)]) ya = std::max(ya, vert(i).y);
    for (size_t i = 0; i < nv; ++i) if (brazo[m.Hueso(i)] && vert(i).y > ya - .1f * T) sx += vert(i).x, ++n;
    const V3 hombro{sx / std::max(n, 1.f), ya - .045f * T, c[mano].z};
    const V3 codo{hombro.x + (c[mano].x - hombro.x) * .52f, hombro.y + (c[mano].y - hombro.y) * .52f, hombro.z};
    for (size_t h = 0; h < nh; ++h)
      if (hi[h].y >= lo[h].y && std::abs(c[h].x) < .12f * X &&
          (pecho == nh || std::abs(c[h].y - ya + .09f * T) < std::abs(c[pecho].y - ya + .09f * T))) pecho = h;
    if (pecho == nh) continue;
    const float sube = 2.653f - std::atan2(lado * (c[mano].x - hombro.x), hombro.y - c[mano].y);   // hasta 152 grados desde abajo
    const M G = gira(lado * sube, hombro), D = por(G, gira(lado * .419f, codo)), H = gira(lado * sube * .5f, hombro);
    for (size_t h = 0; h < nh; ++h) if (brazo[h]) w[h] = por(quieta[pecho], h == alto ? H : c[h].y < codo.y ? D : G);
  }
  static dbz3::ps2::Malla tmp;
  return PosarMalla(m, tmp, [&w](uint32_t b) { return w[b].data(); });
}

bool FiguraHeroe(int clip, double t, dbz3::heroe_escena3d::Heroe& out) {
  if (CuerpoUT()) return false;
  const VistaElegida v = ElegirVista();
  if (!v.m3 || v.m3->tx.empty()) return false;
  const auto& cuadro = clip == 8 ? BrazosEnAlto(*v.m3, t) : MallaCuadro(*v.m3, clip, t, true);
  out = {&MallaConOcultas(*v.m3, cuadro), &v.m3->tx, &v.m3->rampa, v.m3->alto};
  return true;
}

Accion Crear(ImDrawList* dl, const S::Area& a, float t, uint16_t p, bool desde_mapa) {
  heroe_escena3d::Adelantar();
  const MotorAqui aqui(!desde_mapa, 54);
  C::Heroe& h = Ficha();
  const bool fondo_nativo_3d = !desde_mapa && !dbz3::g_guest_eu && REXCVAR_GET(dbz3_heroe_motor) ? MotorListo() : (!desde_mapa || !REXCVAR_GET(dbz3_heroe_sala_3d)) && dbz3::heroe_creador_3d::Paso();
  auto salir_crear = [](Accion r) { if (r != Accion::kNada) dbz3::heroe_creador_3d::Salir(); return r; };
  if (g_pose_sync) {   // CAC_XP_POSES: al abrir el creador, la vista parte de la pose guardada
    g_pose_sync = false;
    if (Editor100()) {
      g_galeria = {};
      g_cam_preset = 1; g_cam_zoom = 1; g_vista_v2 = 0; g_giro = 0;
      g_anim_v2 = dbz3::pulido100::Activo() && !CuerpoUT() && REXCVAR_QUERY(bool, dbz3_cac100_vista) ? 0 : -1;
      if (g_anim_v2 == 0) g_anim_t0 = dbz3::RelojT(ImGui::GetTime());
    } else if (FilaPoseActiva()) g_anim_v2 = kTiposPose[std::clamp(h.pose_espera, 0, 3)], g_anim_t0 = dbz3::RelojT(ImGui::GetTime());
  }
  LeerCodigo();
  struct TcSync { C::Heroe& h; explicit TcSync(C::Heroe& x) : h(x) { TcSincronizar(h); } ~TcSync() { TcSincronizar(h); } } tc_sync(h);   // CAC-17
  const bool nueva = REXCVAR_GET(dbz3_heroe_ui_nueva);   // HEROE-V04: apagado = el dibujo de siempre
  if (nueva && REXCVAR_GET(dbz3_cac_deshacer) && !CuerpoUT() && !Xv2()) {
    if (!g_historial_creador) g_historial_creador.emplace(h, H::Traje());
  } else if (g_historial_creador) {
    g_historial_creador.reset();
    g_aspecto_antes_panel.reset();
  }
  if (g_p17.abierta && H::Materiales17()) {
    EditarMateriales17(h, p);
    if (!g_p17.abierta) RegistrarAspecto(g_aspecto_antes_panel, h);
    return Accion::kNada;
  }
  if (g_p17.abierta) {
    g_p17 = {};
    g_aspecto_antes_panel.reset();
  }
  g_boton = std::min(g_boton, NumBotones() - 1);   // si se apaga Importar con el cursor en el, no cae en Reset
  const bool fondo_cac2 = PestanasCac2();
  if (!fondo_nativo_3d) {   // H2-08: la escena nativa queda detras; no se pinta el fondo 2D encima
    if (fondo_cac2) {
      if (!v2::Fondo(dl, a, v2::kFondoCreador)) {
        S::Backdrop(dl, a, "fondo_duelo");  // recurso nativo del Duelo, data_usi 2055
        S::Sides(dl, a);
      }
    } else if (!nueva || !v2::Fondo(dl, a, v2::kFondoCreador)) FondoSinAnfitrion(dl, a, "hub/heroe_fondo_creador");
  }
  // giro de la vista previa: automatico (1,6 giros por segundo) salvo 3 s despues de girar a mano (LB/RB)
  const double ahora = dbz3::RelojT(ImGui::GetTime());
  const float dt = float(std::clamp(ahora - g_t_ant, 0.0, 0.1));
  g_t_ant = ahora;
  // H06: giro mas lento (30 grados/s), zoom con rueda, orbita con Q/E y reset con R; X cambia de preset.
  if (!nueva && ahora - g_giro_mano > 3.0) g_giro += 0.667f * dt;   // POST3: con el aspecto nuevo ya no gira solo
  if (!nueva && (p & (kLb | kRb))) {
    g_giro = std::floor(g_giro) + ((p & kRb) ? 1.0f : -1.0f) + 0.01f;
    g_giro_mano = ahora;
  }
  ImGuiIO& io = ImGui::GetIO();
  if (Editor100()) Entrada100(a, p);
  if (nueva) ControlesVistaV2(a, Editor100() && (g_galeria.abierta || g_cac12 || g_nom_abierto || g_z.salida >= 0) ? 0 : p, dt, ahora);
  if (io.MouseWheel != 0.0f) {
    g_cam_zoom = std::clamp(g_cam_zoom * std::pow(1.10f, io.MouseWheel), 0.62f, 3.20f);
    REXLOG_INFO("dbz3 heroe: camara zoom {:.2f}", g_cam_zoom);
  }
  if (Editor100() && g_galeria.abierta) {
    Galeria100(dl, a, t, p, ahora);
    return Accion::kNada;
  }
  if (Editor100() && g_z.salida >= 0) {
    const int opcion = Salir100(dl, a, t, p);
    if (opcion == 1) { Descartar(); return salir_crear(Accion::kVolver); }
    if (opcion != 0) return Accion::kNada;
    p = kRb;
  }
  if (g_cac12 == 1) {
    PruebateloUI(dl, a, t, p);
    return Accion::kNada;
  }
  if (g_cac12 == 2) {
    ModoFotoUI(dl, a, p, ahora);
    return Accion::kNada;
  }
  if (!nueva && ImGui::IsKeyPressed(ImGuiKey_Q)) g_cam_yaw -= 5.0f;   // con el aspecto nuevo Q/E son LT/RT: vistas
  if (!nueva && ImGui::IsKeyPressed(ImGuiKey_E)) g_cam_yaw += 5.0f;
  if (ImGui::IsKeyPressed(ImGuiKey_R)) {
    g_cam_preset = 1, g_cam_zoom = 1.0f, g_cam_yaw = 25.0f;
    REXLOG_INFO("dbz3 heroe: camara reset (tres cuartos)");
  }
  if ((p & (nueva ? kRsV2 : kX)) && !g_nom_abierto && (nueva || (!EsFilaTex(g_fila) && !EsFilaEnt(g_fila)))) {   // HEROE-V05: con el aspecto nuevo, X es Nombre: camara a RS
    if (nueva && REXCVAR_GET(dbz3_cac12_pantallas) && g_cam_preset == 3) {   // CAC-12: tras la ultima camara, el modo foto
      g_cam_preset = 1;
      AbrirModoFoto();
      return Accion::kNada;
    }
    g_cam_preset = (g_cam_preset + 1) % 4;
    REXLOG_INFO("dbz3 heroe: camara preset={} ({}) zoom={:.2f}", g_cam_preset, kCams[g_cam_preset].nombre, g_cam_zoom);
  }
  if (g_nom_abierto) {
    std::optional<C::AspectoCreador> antes;
    if (g_historial_creador && (p & kY) && !(p & kB)) antes.emplace(h, H::Traje());
    NombreEntrada(p);
    if (antes && !g_nom_abierto) RegistrarAspecto(antes, h);
  } else if (C::Hsv* color = g_panel >= 0 ? ColorDeFila(g_panel) : nullptr; g_panel >= 0 && !color) {
    g_panel = -1;   // la entrada desapareció: cerrar y consumir la pulsación
    g_aspecto_antes_panel.reset();
  } else if (color) {
    if (ResetColoresCac2() && (p & kY) && !(p & kB)) {
      C::RestaurarColoresCac2(h);
      g_tc.clear();
      if (g_aspecto_antes_panel) TcSincronizar(h);
      RegistrarAspecto(g_aspecto_antes_panel, h);
      g_panel = -1;
      REXLOG_INFO("dbz3 heroe: CAC2 colores originales");
      DibujarCreadorV2(dl, a, t);
      return Accion::kNada;
    }
    const bool entrada = EsFilaEnt(g_panel);
    C::Hsv& c = entrada ? g_panel_texcol : *color;
    const int nc = Editor100() && !g_z.recientes.empty() ? 5 : nueva ? 4 : 3;
    if (p & kUp) g_canal = (g_canal + nc - 1) % nc;
    if (p & kDown) g_canal = (g_canal + 1) % nc;
    const int d = ((p & kRight) ? 1 : 0) - ((p & kLeft) ? 1 : 0);
    if (d && g_canal == 4 && nc == 5) {
      const int total = int(g_z.recientes.size());
      g_z.reciente = (g_z.reciente + d + total) % total;
    } else if (d && g_canal == 3) {
      g_rapido_v2 = (g_rapido_v2 + d + kNumRapidosV2) % kNumRapidosV2;
    } else if (d) {
      if (g_canal == 0) c.h = ((c.h + 10 * d) % 360 + 360) % 360;
      else if (g_canal == 1) c.s = std::clamp(c.s + 10 * d, -100, 100);
      else c.v = std::clamp(c.v + 10 * d, -100, 100);
    }
    if ((nueva || EsFilaEnt(g_panel)) && (p & kX)) c = C::Hsv{};
    if (EsFilaEnt(g_panel) && ((p & kY) || ImGui::IsKeyPressed(ImGuiKey_Delete))) {
      g_tc.clear();
      if (g_aspecto_antes_panel) TcSincronizar(h);
      RegistrarAspecto(g_aspecto_antes_panel, h);
      g_panel = -1;
      return Accion::kNada;
    }   // X Original: el color de serie de la parte
    // A en los colores rapidos: pone ese color y vuelve a Tono para afinarlo (el panel sigue abierto; A otra vez acepta)
    const bool rapido = nueva && (g_canal == 3 || (g_canal == 4 && nc == 5)) && (p & kA) && !(p & kB);
    if (rapido) {
      c = g_canal == 4 ? g_z.recientes[g_z.reciente] : kRapidosV2[g_rapido_v2];
      g_canal = 0;
      REXLOG_INFO("dbz3 heroe: {}: color rapido {} = ({}, {}, {})", g_edit ? "Edit" : "Create", g_rapido_v2 + 1, c.h, c.s, c.v);
    }
    if (const auto zona=ZonaTinte25(g_panel); !zona.empty()) {
      auto& espera=g_z.confirmar_tinte;
      if (p&kB) {
        h.tintes25=g_z.tintes25_antes;
        espera={};
        g_z.aviso.clear();
      } else {
        const auto anterior=h.tintes25;
        AplicarTinte25(zona,c);
        if (anterior!=h.tintes25 || rapido || (p&(kUp|kDown|kLeft|kRight|kX))) {
          espera={};
          g_z.aviso.clear();
        }
        if (!rapido && ((p&kA) || espera.Activa()) && h.tintes25!=g_z.tintes25_antes) {
          if (ConfirmarVista25(espera)) {
            p|=kA;
            g_z.aviso.clear();
          } else p&=~kA;
        }
      }
    }
    if (p & kB) c = g_panel_antes;
    if (!rapido && (p & (kA | kB))) {
      C::ClampHsv(c);
      if (Editor100() && !(p & kB)) Recordar100(c);
      if (entrada && !(p & kB)) *color = c;
      if (p & kB) g_aspecto_antes_panel.reset();
      if (g_aspecto_antes_panel) TcSincronizar(h);
      RegistrarAspecto(g_aspecto_antes_panel, h);
      REXLOG_INFO("dbz3 heroe: {}: {} = ({}, {}, {}){}", g_edit ? "Edit" : "Create", NombreColor(g_panel), c.h, c.s, c.v,
                  (p & kB) ? " (sin cambios)" : "");
      g_panel = -1;
    }
  } else if (g_imp_abierto) {   // lista de recetas: arriba/abajo elige, A reconstruye, B cierra
    const int n = int(g_imp_lista.size());
    if (n) {
      if (p & kUp) g_imp_sel = (g_imp_sel + n - 1) % n;
      if (p & kDown) g_imp_sel = (g_imp_sel + 1) % n;
      if (p & kA) {
        PedirImportar(g_imp_lista[size_t(g_imp_sel)]);
        g_imp_abierto = false;
      }
    }
    if (p & kB) g_imp_abierto = false;
  } else {
    // HEROE-V05: con el aspecto nuevo la fila de botones no esta en el panel (van en la barra de ayuda, maqueta 01)
    // Si el jugador sigue editando, un resultado de una selección anterior no debe sobreescribirlo.
    ActualizarAleatorio(h, !EsFilaAleatorio(g_fila) || (p & ~kA));
    if (static bool probado = false; !probado) {   // PRUEBA (solo pruebas.py): DBZ3_TEST_CAPAS="FID:PARTE,FID:PARTE,.." pone las capas sin teclear
      probado = true;
      if (const char* e = std::getenv("DBZ3_TEST_CAPAS")) {
        int i = 0;
        for (const char* q = e; *q && i < C::kNumCapas; ++i) {
          int fid = -1, parte = 0, n_ = 0;
          if (std::sscanf(q, "%d:%d%n", &fid, &parte, &n_) < 2) break;
          h.capas[i] = C::Capa{fid, parte, 0};
          q += n_;
          if (*q == ',') ++q;
        }
      }
    }
    // Ctrl+Z comparte Z con BACK en el teclado. Consumirlo antes de cambiar de pestaña.
    if (g_historial_creador && !(p & kB)) {
      const bool ctrl_z = io.KeyCtrl && !io.KeyAlt && !io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z, false);
      const bool ctrl_y = io.KeyCtrl && !io.KeyAlt && !io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Y, false);
      const bool ls = (p & kLsV2) && !REXCVAR_GET(dbz3_heroe_importar);
      if (ctrl_z || ctrl_y || ls) {
        CambiarHistorial(h, ctrl_z || ls);
        p = 0;
      }
    }
    const int n = nueva ? FilaBotones() : Filas();
    // Los controles de color del Taller tienen identificadores propios fuera de la lista modular.
    if (nueva && !Fila25(g_fila) && !FilaTalla(g_fila) && ZonaTinte25(g_fila).empty() && !(Editor100() && Plantilla100(g_fila)))
      g_fila = std::clamp(g_fila, 0, n - 1);
    if (p & (kUp | kDown)) g_ayuda_v2 = 0;   // el resultado de Exportar / Importar se ve hasta moverse
    const bool pestanas = PestanasCac2();
    if (pestanas && (p & kBackV2) && !(p & kB)) {
      g_tab_cac2 = (g_tab_cac2 + 1) % int(std::size(kTabsCac2));
      if (g_tab_cac2 == 1 && !Colores20()) g_tab_cac2 = 2;
      g_edit = g_tab_cac2 == 2;
      g_fila = g_tab_cac2 == 3 ? FilaReceta() : -1;
      g_ayuda_v2 = 0;
      REXLOG_INFO("dbz3 heroe: CAC2 pestana {}", g_tab_cac2);
      p = 0;  // no aplicar otra pulsacion sobre la primera fila de la nueva pestaña
      g_codigo_ficha.clear();
      g_receta_armada = -1;
      g_receta_aviso.clear();
    }
    // Un deshacer también puede cambiar de familia mientras se ve Colores.
    if (pestanas && g_tab_cac2 == 1 && !Colores20()) {
      g_tab_cac2 = 0;
      g_edit = false;
      g_fila = 5;
    }
    const auto filas_cac2 = pestanas ? FilasPestanaCac2() : std::vector<int>{};
    if (!filas_cac2.empty()) {
      const auto i = std::find(filas_cac2.begin(), filas_cac2.end(), g_fila);
      const int m = int(filas_cac2.size()), d = int(bool(p & kDown)) - int(bool(p & kUp));
      g_fila = i == filas_cac2.end() ? filas_cac2.front() : filas_cac2[(i - filas_cac2.begin() + d + m) % m];
    } else {
      if (p & kUp) g_fila = (g_fila + n - 1) % n;
      if (p & kDown) g_fila = (g_fila + 1) % n;
    }
    if (p & (kUp | kDown | kB)) {
      g_codigo_ficha.clear();
      g_receta_armada = -1;
      g_receta_aviso.clear();
    }
    if (Editor100()) {
      if (p) g_z.aviso.clear();
      if (p & kB) {
        if (!Cambios100()) { Descartar(); return salir_crear(Accion::kVolver); }
        g_z.salida = 2;
        Salir100(dl, a, t, 0);
        return Accion::kNada;
      }
      if (EsGaleria100(g_fila) && (p & (kA | kLeft | kRight))) {
        AbrirGaleria100();
        if (g_galeria.abierta) Galeria100(dl, a, t, p & (kLeft | kRight), ahora);
        else DibujarCreadorV2(dl, a, t);
        return Accion::kNada;
      }
    }
    g_parpadeo = EsFilaQuitar(g_fila) && g_panel < 0;
    g_parpadeo_mechon = -1;
    if (EsFilaMechon(g_fila) && g_panel < 0) {
      const auto mv = TirasActuales().mechones;
      if (!mv.empty()) g_parpadeo_mechon = mv[size_t(std::min(g_mechon, int(mv.size()) - 1))];
    }
    std::optional<C::AspectoCreador> antes_lista;
    if (g_historial_creador && (p & (kA | kLeft | kRight | kX | kY | kStartV2)) && !(p & kB))
      antes_lista.emplace(h, H::Traje());
    const int d = ((p & kRight) ? 1 : 0) - ((p & kLeft) ? 1 : 0);
    if (!Activo20() && EsFilaFormaCac2(g_fila) && g_forma_cac2 && H::RecetaFormaCac2() && !(p & kB) && (p & (kX | kY)) &&
        (h.cac100.empty() || !REXCVAR_QUERY(bool, dbz3_cac100_piezas))) {
      constexpr const char* kEstallidos[] = {"", "#FFAA00", "#64B4FF", "#DF50FF", "#FFFFFF"};
      const int f = g_forma_cac2;
      int r = H::FormaReceta(f);
      std::string color = h.forma_estallido[f];
      if (p & kY) {
        do r = r + 1 >= C::kMaxRecetas ? -1 : r + 1; while (r >= 0 && !H::RecetaCompatibleForma(r));
      } else if (r >= 0) {
        const auto fin = std::end(kEstallidos);
        const auto i = std::find(std::begin(kEstallidos), fin, color);
        color = i == fin || i + 1 == fin ? kEstallidos[0] : *(i + 1);
      }
      if (H::PonerFormaReceta(f, r, color))
        REXLOG_INFO("dbz3 heroe: CAC2 forma {} receta {} estallido '{}'", f, r, h.forma_estallido[f]);
      p &= ~(kX | kY | kA | kLeft | kRight | kRb);
    }
    if (EsFilaFormaCac2(g_fila)) {
      LeerCatalogoFormasCac2(!h.cac100.empty() && REXCVAR_QUERY(bool, dbz3_cac100_piezas) ? ArgsFormasCac2() :
                             H::ArgsReceta() + ";donante=" + Num(H::DonanteCombate()));
      if (!(p & kB)) {
        const int paso = d ? d : (p & kA) ? 1 : 0;
        if (paso && g_caps_cac2[0] >= 0) {
          for (int i = 0; i < 8; ++i) {
            g_forma_cac2 = (g_forma_cac2 + paso + 8) % 8;
            if (g_caps_cac2[g_forma_cac2] >= 0) break;
          }
          REXLOG_INFO("dbz3 heroe: CAC2 forma {} capsula {}", g_forma_cac2, g_caps_cac2[g_forma_cac2]);
        }
        p &= ~(kA | kLeft | kRight);
      }
    } else g_forma_cac2 = 0;
    if (FilaCola31(g_fila) && (p & (kA | kLeft | kRight)) && !(p & kB)) {
      h.cola31 = ConCola31(h) ? 0 : 1;
      PedirVista(H::Cuerpo(),H::Traje());
      REXLOG_INFO("dbz3 heroe: cola saiyan {}",h.cola31);
      p &= ~(kA | kLeft | kRight);
    }
    if (FilaTalla(g_fila) && (p & (kA | kLeft | kRight)) && !(p & kB)) {
      constexpr int kOrden[3] = {1, 0, 2};   // S, M, L; la ficha guarda 0 M, 1 S, 2 L
      const int i = h.talla == 1 ? 0 : h.talla == 2 ? 2 : 1;
      h.talla = kOrden[(i + ((p & kLeft) ? 2 : 1)) % 3];
      REXLOG_INFO("dbz3 heroe: talla {}", NombreTalla(h.talla));
      p &= ~(kA | kLeft | kRight);
    }
    if (EsFilaPoseCac(g_fila) && (p & (kA | kLeft | kRight)) && !(p & kB)) {
      h.pose_espera = (h.pose_espera + ((p & kLeft) ? 3 : 1)) % 4;
      g_anim_v2 = kTiposPose[h.pose_espera], g_anim_t0 = dbz3::RelojT(ImGui::GetTime());
      REXLOG_INFO("dbz3 heroe: CAC pose de pie {} ({})", h.pose_espera, NombrePose(h.pose_espera));
      p &= ~(kA | kLeft | kRight);
    }
    if (EsFilaPosturaCac18(g_fila) && (p & (kA | kY | kLeft | kRight)) && !(p & kB)) {
      const auto huesos = PosturaHuesos();
      if (!huesos.empty()) {
        if (p & kA) g_postura_hueso = (g_postura_hueso + 1) % int(huesos.size());
        if (p & kY) g_postura_eje = (g_postura_eje + 1) % 3;
        const auto& n = huesos[size_t(g_postura_hueso)];
        if (d) {
          auto giros = LeerGirosPostura(h);
          auto& v = giros[n + "," + Num(g_postura_eje)];
          v = std::clamp(v + d * 5, -45, 45);
          h.giro_pecho = 0;
          h.postura18.clear();
          for (const auto& [k, g] : giros)
            if (g) h.postura18 += (h.postura18.empty() ? "" : "|") + k + "," + Num(g);
          REXLOG_INFO("dbz3 heroe: CAC18 giro {} {} {}", n, "XYZ"[g_postura_eje], v);
        } else REXLOG_INFO("dbz3 heroe: CAC18 seleccion {} {}", n, "XYZ"[g_postura_eje]);
      }
      p &= ~(kA | kY | kLeft | kRight);
    }
    if (EsFilaFotoCac2(g_fila) && (p & (kA | kLeft | kRight)) && !(p & kB)) {
      if (p & kA) h.foto_pose = (h.foto_pose + 1) % 3;
      else if (h.foto_pose) h.foto_yaw = std::clamp(h.foto_yaw + d * 10, -40, 40);
      REXLOG_INFO("dbz3 heroe: CAC2 retrato pose {} giro {}", h.foto_pose, h.foto_yaw);
      p &= ~(kA | kLeft | kRight);
    }
    // La entrada Vestuario es un botón. Cambiar aquí el traje anfitrión invalidaría el modelo.
    if (d && !g_edit && g_fila == 0 && Editor100() && TituloCac12() && VestuarioPropio())
      p &= ~(kLeft | kRight);
    if (d && (p & (kLeft | kRight))) {
      const int b3 = ZonaB3Fila(g_fila);
      if (g_fila == FilaReceta()) {
        g_receta_sel = (g_receta_sel + d + C::kMaxRecetas) % C::kMaxRecetas;
        if (std::getenv("DBZ3_TEST_CAC10_HUECO"))
          REXLOG_INFO("dbz3 heroe: CAC-10: hueco {} de {}", g_receta_sel + 1, C::kMaxRecetas);
        g_receta_armada = -1;
        g_receta_aviso.clear();
      } else if (g_fila >= FilaReceta() && g_fila < FilaBotones()) {
        // Acciones de código: no tienen flechas.
      } else if (b3 >= 0) {
        MoverPiezaB3(h, b3, d);
      } else
      if (g_fila == FilaBotones()) {
        const int nb_n = NumBotones();
        g_boton = (g_boton + d + nb_n) % nb_n;
      } else if (Xv2() && g_fila < 7) {   // C4: cambia de pieza (la 1.a vez genera el modelo: ~6-12 s)
        const auto lst = H::PiezasXv2(H::Cuerpo(), g_fila);
        if (!lst.empty()) {
          int k = 0;
          for (size_t i = 0; i < lst.size(); ++i)
            if (lst[i] == h.xv2[g_fila]) k = int(i);
          h.xv2[g_fila] = lst[size_t((k + d + int(lst.size())) % int(lst.size()))];
          REXLOG_INFO("dbz3 heroe: XV2: {} = modelo {}", H::NombreTipoXv2(g_fila), h.xv2[g_fila]);
        }
      } else if (g_edit && g_fila == 3 && !CuerpoUT()) {
        h.cara = (h.cara + d + kNumRostros) % kNumRostros;
        REXLOG_INFO("dbz3 heroe: Edit: rostro {} ({})", h.cara, kRostros[h.cara][1]);
      } else if (g_edit && g_fila == 0) {
        if (const int fp = PeinadoRaza()) {
          dbz3::piezas_raza::Cambiar(fp, h.orig, 0, d);
        } else if (PeloComunCac2()) {
          const int np = kNumPelos + (DonantesPeloCac2() ? int(std::size(kPelosCac2)) : 0);
          int i = std::clamp(h.pelo, 0, kNumPelos - 1);
          if (DonantesPeloCac2()) for (int j = 0; j < int(std::size(kPelosCac2)); ++j)
            if (kPelosCac2[j].first == h.pelo_fid_cac2) i = kNumPelos + j;
          i = (i + d + np) % np;
          h.pelo = i < kNumPelos ? i : 0;
          h.pelo_fid_cac2 = i < kNumPelos ? -1 : kPelosCac2[i - kNumPelos].first;
          REXLOG_INFO("dbz3 heroe: CAC2 pelo legado {} fid {}", h.pelo, h.pelo_fid_cac2);
        } else {
        const int np = H::Xv2PiezasActivas() ? 10 : kNumPelos;   // piezas UT: 10 (los nativos 8-10 son solo B3)
        do h.pelo = (h.pelo + d + np) % np;
        while (h.pelo != 0 && !H::Xv2PiezasActivas() && !*kPelosNativos[h.pelo]);
        }
      } else if (!g_edit && g_fila == 0) {
        const int nt = std::max(1, H::NumTrajes());
        H::PonerTraje((H::Traje() + d + nt) % nt);
        PedirVista(H::Cuerpo(), H::Traje());
        REXLOG_INFO("dbz3 heroe: Create: traje {} / {}", H::Traje() + 1, nt);
      } else if (EsFilaQuitar(g_fila)) {
        if (const int nt = TirasActuales().base) g_parte = (std::min(g_parte, nt - 1) + d + nt) % nt;
      } else if (EsFilaMechon(g_fila)) {
        if (const int nm = int(TirasActuales().mechones.size())) g_mechon = (std::min(g_mechon, nm - 1) + d + nm) % nm;
      } else if (EsFilaTex(g_fila)) {
        if (const int nt = int(TcLista().size())) g_tc_tex = (std::min(g_tc_tex, nt - 1) + d + nt) % nt;
      } else if (EsFilaEnt(g_fila)) {
        g_tc_ent = (g_tc_ent + d + 6) % 6;
      } else if (!g_edit && g_fila == FilaLogo()) {
        h.logo = (h.logo + d + kNumLogos) % kNumLogos;
      } else if (!g_edit && g_fila == FilaLogo() + 1) {
        h.scouter = !h.scouter;
      }
    }
    if (!pestanas && (p & (nueva ? kBackV2 : kY)) && !Xv2()) {   // Create <-> Edit (UT: dos pantallas con la misma vista previa); se conserva lo cambiado (aspecto nuevo: BACK)
      g_edit = !g_edit;
      g_fila = g_boton = 0;
      REXLOG_INFO("dbz3 heroe: pasa a {}", g_edit ? "Edit" : "Create");
    }
    if (p & kB) {
      Descartar();
      REXLOG_INFO("dbz3 heroe: {}: atras (sin guardar)", g_edit ? "Edit" : "Create");
      return salir_crear(Accion::kVolver);
    }
    const int anterior20=H::Cuerpo();
    const bool modularAntes=Activo20();
    bool receta_consumida = false;
    if (EsFilaAleatorio(g_fila) && (p & kA)) {
      PedirAleatorio(h);
      receta_consumida = true;
    } else if (g_fila == FilaReceta() && (p & kX)) {
      g_nom_receta = g_receta_sel;
      g_nom_abierto = true;
      g_nom_txt = H::RecetaLlena(g_receta_sel) ? H::RecetaNombre(g_receta_sel) : T::T("Traje", "Costume");
      g_nom_cur = 0;
      receta_consumida = true;
    } else if (g_fila >= FilaReceta() && g_fila < FilaBotones() && (p & kA)) {
      receta_consumida = true;
      bool aplicada = false;
      if (g_fila == FilaReceta()) {
        const auto& ficha = h.recetas[g_receta_sel].ficha;
        if (ficha.empty()) g_receta_aviso = T::T("Ese hueco está vacío.", "This slot is empty.");
        else if (FichaXv2NoDisponible(ficha)) g_receta_aviso = T::T("El traje necesita piezas adicionales.", "This costume needs extra parts.");
        else if (g_receta_armada != g_receta_sel) {
          g_receta_armada = g_receta_sel;
          g_receta_aviso = Editor100() ? T::T("A otra vez: probar el traje. RB para guardar.", "A again: try it on. RB to save.") : T::T("A otra vez: aplica y guarda el traje.", "A again: apply and save the costume.");
        } else {
          aplicada = H::RecetaAplicar(g_receta_sel);
          g_receta_armada = -1;
          if (!aplicada) g_receta_aviso = T::T("No se puede aplicar ese cuerpo.", "That body cannot be applied.");
        }
      } else if (g_fila == FilaReceta() + 2 && !g_codigo_ficha.empty()) {
        const std::string ficha = std::move(g_codigo_ficha);
        g_codigo_ficha.clear();
        if (FichaXv2NoDisponible(ficha)) g_receta_aviso = T::T("El código necesita piezas adicionales.", "This code needs extra parts.");
        else {
          aplicada = H::AplicarFicha(ficha);
          if (!aplicada) g_receta_aviso = T::T("No se puede aplicar ese cuerpo.", "That body cannot be applied.");
        }
      } else {
        PedirCodigo(g_fila == FilaReceta() + 2);
      }
      if (aplicada) {
        PedirVista(H::Cuerpo(), H::Traje());
        if (Editor100()) {
          Sincronizar100();
          if ((modularAntes || Activo20()) && anterior20==H::Cuerpo()) RegistrarAspecto(antes_lista,h);
          else g_historial_creador.reset();
            g_receta_aviso = T::T("Comprueba el traje y pulsa RB para guardar.", "Check the outfit and press RB to save.");
          DibujarCreadorV2(dl, a, t);
          return Accion::kNada;
        }
        PedirCombate();
        return salir_crear(Accion::kConfirmar);
      }
    }
    int boton = -1;   // boton pulsado de la fila de botones (0 Confirmar, 1 Atras, 2 Reset, 3 Nombre, 4 Exportar, 5 Importar)
    if ((p & kX) && (EsFilaTex(g_fila) || EsFilaEnt(g_fila))) {
      const auto& lista = TcLista();
      if (!lista.empty()) {
        const int ti = lista[std::min(g_tc_tex, int(lista.size()) - 1)].tex;
        if (EsFilaTex(g_fila)) for (int i = 0; i < 6; ++i) g_tc.erase({ti, i});
        else g_tc.erase({ti, g_tc_ent});
      }
      p &= ~kX;
    }
    if (!receta_consumida && (p & kA) && nueva && !g_edit && g_fila == 0 && !CuerpoUT() && !Xv2() &&
        REXCVAR_GET(dbz3_cac12_pantallas)) {   // CAC-12: A en Traje abre Pruébatelo
      AbrirPruebatelo();
      return Accion::kNada;
    }
    if (!receta_consumida && (p & kA)) {
      if (H::Materiales17() && EsFilaTex(g_fila)) {
        AbrirMateriales17(h);
      } else if (const C::Hsv* color = ColorDeFila(g_fila)) {
        g_panel = g_fila;
        g_canal = 0;
        if (const auto zona=ZonaTinte25(g_panel); !zona.empty()) {
          g_z.borrador25=LeerTinte25(zona);
          g_z.tintes25_antes=h.tintes25;
          g_z.confirmar_tinte={};
          g_z.aviso.clear();
        }
        g_panel_antes = g_panel_texcol = *color;
        REXLOG_INFO("dbz3 heroe: {}: panel de color de {}", g_edit ? "Edit" : "Create", NombreColor(g_fila));
      } else if (g_fila == FilaBotones()) {
        boton = g_boton;
      } else if (EsFilaQuitar(g_fila) && TirasActuales().base) {
        AlternarParte();
      } else if (EsFilaMechon(g_fila) && !TirasActuales().mechones.empty()) {
        AlternarMechon();
      } else {
        if (filas_cac2.empty()) g_fila = std::min(g_fila + 1, n - 1);
        else {
          const auto i = std::find(filas_cac2.begin(), filas_cac2.end(), g_fila);
          if (i != filas_cac2.end() && i + 1 != filas_cac2.end()) g_fila = *(i + 1);
        }   // n - 1 = FilaBotones() con el aspecto de siempre
      }
    }
    if (!receta_consumida && nueva && boton < 0 && !(p & kA)) {   // HEROE-V05: los botones, en el mando (barra de ayuda de la maqueta 01)
      if (p & kRb) boton = 0;
      else if (p & kStartV2) boton = 2;
      else if (p & kX) boton = 3;
      else if (p & kY) boton = 4;
      else if ((p & kLsV2) && REXCVAR_GET(dbz3_heroe_importar)) boton = 5;
      if (boton == 4 || boton == 5) g_ayuda_v2 = boton;   // su resultado va en la linea de ayuda
    }
    if (boton >= 0) {
      {
        if (boton == 0) {
          if (Editor100() && !Guardar100()) {
            DibujarCreadorV2(dl, a, t);
            return Accion::kNada;
          }
          const TopeInfo* ti = TopeClave(ClaveFicha(ArgsVista(H::Cuerpo(), H::Traje())));
          if (!ti && TopeRealCac13(h) && !H::FichaNativa()) {
            g_receta_aviso = T::T("Espera a que termine el montaje.", "Wait for the preview to finish.");
            if (nueva) DibujarCreadorV2(dl, a, t);

            return Accion::kNada;
          }
          if (ti && ti->excedido) {
            REXLOG_WARN("dbz3 heroe: CAC-13: Confirmar bloqueado por el tope ({}/{})", ti->ventanas, ti->tope);
            if (nueva) DibujarCreadorV2(dl, a, t);
            return Accion::kNada;   // la mezcla no cabe: no se monta nada (el aviso ambar dice que quitar)
          }
          REXLOG_INFO("dbz3 heroe: {}: confirmar (traje {}, partes {} | {} | {} | {}, logo {}, scouter {}, pelo {}, "
                      "colores de pelo {} | {})",
                      g_edit ? "Edit" : "Create", H::Traje() + 1, HsvTxt(h.parte[0]), HsvTxt(h.parte[1]),
                      HsvTxt(h.parte[2]), HsvTxt(h.parte[3]), h.logo, h.scouter, h.pelo, HsvTxt(h.pelo_c1),
                      HsvTxt(h.pelo_c2));
          PedirVista(H::Cuerpo(), H::Traje());   // la vista previa del traje guardado (si aun no esta)
          PedirCombate();                        // studies 8 fase 2 (H2): el traje de combate con los colores
          return salir_crear(Accion::kConfirmar);
        }
        if (boton == 1) {
          Descartar();
          REXLOG_INFO("dbz3 heroe: {}: atras (sin guardar)", g_edit ? "Edit" : "Create");
          return salir_crear(Accion::kVolver);
        }
        if (boton == 4) {
          PedirExportar();
          return Accion::kNada;
        }
        if (boton == 5 && REXCVAR_GET(dbz3_heroe_importar)) {
          AbrirImportar();
          return Accion::kNada;
        }
        if (boton == 3) {
          g_nom_abierto = true;
          g_nom_txt = H::Nombre();
          g_nom_otro = h.titulo;
          g_nom_campo = 0;
          g_nom_cur = 0;
          return Accion::kNada;
        }
        Restablecer();
      }
    }
    if (g_panel >= 0 || g_p17.abierta) {
      g_aspecto_antes_panel = std::move(antes_lista);
    } else if (antes_lista) {
      TcSincronizar(h);
      RegistrarAspecto(antes_lista, h);
    }
  }
  // --- dibujo ---
  if (nueva) {
    DibujarCreadorV2(dl, a, t);
    if (std::getenv("DBZ3_TEST_VISTA_VERTICES"))
      REXLOG_INFO("dbz3 vista R18: final frame={} vertices={} indice={}",
                  ImGui::GetFrameCount(), dl->VtxBuffer.Size, dl->_VtxCurrentIdx);
    return Accion::kNada;
  }
  S::BannerBeta(dl, a, g_edit ? T::T("Editar héroe", "Edit hero") : T::T("Crear héroe", "Create hero"));
  if (!g_edit && (!H::Xv2Instalado() || !H::Xv2PiezasActivas()))   // C8b: aviso claro; las piezas XV2 son opcionales
    Texto(dl, a, 578, 826, D::kSmall,   // bajo la ayuda: arriba lo tapaban el banner y los marcos
          H::Xv2Instalado()
              ? T::T("Piezas adicionales desactivadas (se activan en el launcher).",
                     "Extra parts are off (enable them in the launcher).")
              : T::T("Sin piezas adicionales: se usan las del juego.",
                     "No extra parts: using the game's own."),
          false, true, 1100);
  // esquina: ficha y nivel
  {
    constexpr float c0 = D::kCornerY0, c1 = D::kTop - 24;
    Marco(dl, a, D::kCornerX0 + 40, c0, kLx1, c1);
    const std::string s = std::string(T::T("Ficha ", "Slot ")) + Num(C::SlotActivo() + 1) + "/" + Num(C::NumSlots()) +
                          "   " + H::NombreMostrado();
    Texto(dl, a, (D::kCornerX0 + 40 + kLx1) * 0.5f, (c0 + c1) * 0.5f, D::kRow, s, true, false, kLx1 - D::kCornerX0 - 100);
  }
  DibujarVista(dl, a, t);
  DibujarLista(dl, a, t);
  DibujarImportar(dl, a, t);
  if (g_panel >= 0) DibujarPanel(dl, a, t);
  if (g_nom_abierto) {
    NombreDibujo(dl, a, t);
    S::HelpLine(dl, a.At(600, 868), 38 * a.s,
                {{"A", T::T("Escribir", "Type")}, {"X", T::T("Borrar", "Delete")}, {"Y", T::T("Aceptar", "OK")}, {"B", T::T("Cancelar", "Cancel")}});
  } else if (g_panel >= 0) {
    S::HelpLine(dl, a.At(600, 868), 38 * a.s,
                {{"A", T::T("Aceptar", "OK")}, {"B", T::T("Cancelar", "Cancel")}});
  } else {
    S::HelpLine(dl, a.At(600, 868), 38 * a.s,
                {{"A", T::T("Elegir", "Select")},
                 {"B", T::T("Atrás", "Back")},
                 {"LB", T::T("Girar", "Rotate")},
                 {"RB", T::T("Girar", "Rotate")},
                 {"Y", g_edit ? T::T("Crear", "Create") : T::T("Editar (pelo)", "Edit (hair)")}});
  }
  return Accion::kNada;
}

// ---------------------------------------------------------------------------------------------------------------------
// Movesets (studies 8 fase 2): elegir de quien son los golpes sin salir del modo
// ---------------------------------------------------------------------------------------------------------------------
namespace {
std::vector<int> g_movs;
int g_mov_cur = 0, g_mov_scroll = 0, g_mov_antes = -1;
int g_mov_tab = 0;   // DS144: 0 = movesets (donantes), 1 = estilos de lucha
std::vector<int> g_estilos;
int g_est_cur = 0, g_est_scroll = 0;
constexpr int kMovCols = 5, kMovFilas = 4;
}  // namespace

// ---------------------------------------------------------------------------------------------------------------------
// Tecnicas (studies 5 C2): inventario del heroe con la carta de cada tecnica (tecnicas_cartas.py las arma sola con las
// piezas del juego: nombre, duenyo, descripcion, coste de ki y la cara del luchador). 4 huecos equipables.
// ---------------------------------------------------------------------------------------------------------------------
namespace {
int g_tab = 0;   // 0 moveset, 1 tecnicas
std::vector<int> g_tec_inv;
int g_tec_cur = 0, g_tec_scroll = 0, g_tec_hueco = 0;
bool g_tec_cambio = false;
int g_pregunta_cap = 0;   // C4 (decision C2 #3): tecnica de otro donante pendiente de "cambiar el moveset?" (0 = sin pregunta)
constexpr int kTecFilas = 6;
std::map<std::string, Tira> g_cartas;   // textura por carta (se relee si el fichero cambia)

// Los dos núcleos comparten los índices, pero no el banco inglés. Resolver una vez por arranque,
// antes de consultar listo.txt: una caché US antigua no debe ocultar un fallo de lectura de EU.
struct BancoCartas {
  fs::path datos, salida;
  std::string banco, clave;
};
const BancoCartas& Cartas() {
  static const BancoCartas normal{{}, Juego() / "ingame_ui" / "heroe_tecnicas", {}, "cartas"};
  if (!REXCVAR_GET(dbz3_heroe_cartas_region)) return normal;
  static const BancoCartas regional = [] {
    const auto raiz = dbz3::HostDataRoot();
    const std::string region = dbz3::settings::ResolveRegion(raiz);
    const auto dir = raiz / region;
    const std::string_view l = T::LangCode();
    const char* idioma = l == "es" ? "spn" : l == "de" ? "ger" : l == "fr" ? "fra" : l == "it" ? "ita" :
                         l == "ja" ? "jpn" : l == "pt" ? "por" : "";
    auto existe = [&](const char* codigo) {
      std::error_code ec;
      return fs::is_regular_file(dir / (std::string("data_") + codigo + ".afs"), ec);
    };
    const std::string banco = *idioma && existe(idioma) ? idioma : region == "us" && existe("usi") ? "usi" : "eng";
    const std::string id = region + "_" + banco;
    REXLOG_INFO("dbz3 heroe: cartas {} data_{}.afs (UI {})", region, banco, l);
    return BancoCartas{dir, normal.salida / id, banco, "cartas_" + id};
  }();
  return regional;
}
fs::path CartaPng(int cap) { return Cartas().salida / ("cap_" + Num(cap) + ".png"); }
S::Pic PicPng(Tira& t, const fs::path& f, double ahora, double cada) {
  if (ahora - t.visto < cada) return t.pic;
  t.visto = ahora;
  std::error_code ec;
  const auto cuando = fs::last_write_time(f, ec);
  if (ec) return t.pic;
  if (t.pic && cuando == t.cuando) return t.pic;
  auto* drawer = dbz3::launcher::PreviewDrawer();
  if (!drawer) return t.pic;
  std::ifstream in(f, std::ios::binary);
  const std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  int w = 0, h = 0;
  const std::vector<uint8_t> px = rex::ui::DecodeImageRGBA(data.data(), data.size(), w, h);
  if (px.empty()) return t.pic;
  if (f.filename().string().rfind("f_", 0) == 0) {
    bool visible = false;
    for (size_t i = 3; i < px.size() && !visible; i += 4) visible = px[i] > 8;
    if (!visible) return {};
  }
  t.tex = drawer->CreateTexture(uint32_t(w), uint32_t(h), rex::ui::ImmediateTextureFilter::kLinear, false, px.data());
  t.pic = t.tex ? S::Pic{reinterpret_cast<ImTextureID>(t.tex.get()), float(w), float(h)} : S::Pic{};
  t.cuando = cuando;
  return t.pic;
}
S::Pic PicPng(const fs::path& f, double ahora) {
  return PicPng(g_cartas[f.string()], f, ahora, 1.0);
}
int DonanteDe(int cap) {
  for (const H::Tecnica& t : H::CatalogoTecnicas())
    if (t.cap == cap) {
      const int efectivo = H::DonanteEfectivo();
      return t.Dueno(efectivo) && H::TecnicaActiva(cap) ? efectivo : t.donante;
    }
  return -1;
}
void ReordenarTecnicas() {
  g_tec_inv = H::InventarioTecnicas();
  const int ef = H::DonanteEfectivo();
  std::stable_sort(g_tec_inv.begin(), g_tec_inv.end(), [ef](int x, int y) {
    const int dx = DonanteDe(x), dy = DonanteDe(y);
    if ((dx == ef) != (dy == ef)) return dx == ef;
    return dx != dy ? dx < dy : x < y;
  });
}
void AsegurarCartas() {
  const auto& c = Cartas();
  const auto sello = c.salida / "listo.txt";
  std::error_code ec;
  // d: si un roster.toml de mods/ es mas nuevo que listo.txt (se montaron capsulas >= 596), se rehacen las cartas
  if (fs::exists(sello, ec)) {
    const auto listo = fs::last_write_time(sello, ec);
    bool viejo = !c.banco.empty() && (!fs::exists(CartaPng(6), ec) ||
        fs::last_write_time(c.datos / ("data_" + c.banco + ".afs"), ec) > listo ||
        fs::last_write_time(c.datos / "data_cmn.afs", ec) > listo);
    for (const auto& m : fs::directory_iterator(Juego() / "mods", ec)) {
      const fs::path r = m.path() / "roster.toml";
      std::error_code e2;
      if (fs::exists(r, e2) && fs::last_write_time(r, e2) > listo) viejo = true;
    }
    if (!viejo) return;
  }
  const std::string caras = H::ArgsCartas();
  std::wstring args = L"--caras \"" + std::wstring(caras.begin(), caras.end()) + L"\"";
  if (!c.banco.empty()) {
    args += L" --datos \"" + c.datos.wstring() + L"\" --banco " + std::wstring(c.banco.begin(), c.banco.end()) +
            L" --salida \"" + c.salida.wstring() + L"\"";
  }
  GenerarCon(c.clave, args, sello, c.banco.empty() ? "tecnicas_cartas.py" : "cartas_region.py");
}
// Cabecera de la carta (cara + nombre + orbes de ki) = las primeras 104 filas de la imagen.
void CabeceraCarta(ImDrawList* dl, const S::Area& a, int cap, float x0, float y0, float w, double ahora, int alfa = 255) {
  const S::Pic pic = PicPng(CartaPng(cap), ahora);
  if (pic && !Cartas().banco.empty()) {
    static bool primera = true;
    if (primera) REXLOG_INFO("dbz3 heroe: {} en pantalla: cap_{}", Cartas().clave, cap);
    primera = false;
  }
  const float h = w * 104.0f / std::max(pic.w, 468.0f);   // la carta mide lo que miden sus tiras de texto (>= 584 px)
  if (pic) S::DrawPic(dl, pic, a.At(x0, y0), a.At(x0 + w, y0 + h), ImVec4(0, 0, pic.w, 104), IM_COL32(255, 255, 255, alfa));
  else dl->AddRectFilled(a.At(x0, y0), a.At(x0 + w, y0 + h), IM_COL32(28, 74, 88, alfa), 8 * a.s);
}
// Capa visual propia del Heroe: piezas nativas de los menus recoloreadas en marcha (heroe_arte.py, del data_usi del jugador).
fs::path ArteListo() { return Juego() / "ingame_ui" / "heroe_arte" / "listo.txt"; }
S::Pic Arte(const char* nombre, double ahora) {
  std::error_code ec;
  if (!fs::exists(ArteListo(), ec)) {
    GenerarCon("arte", L"", ArteListo(), "heroe_arte.py");
    return {};
  }
  return PicPng(Juego() / "ingame_ui" / "heroe_arte" / (std::string(nombre) + ".png"), ahora);
}
}  // namespace

S::Pic Png(const fs::path& f, double ahora) { return PicPng(f, ahora); }

#include "heroe_v2_tecnicas.inl"   // HEROE-TEC: Tecnicas v2 (maqueta 6, dbz3_heroe_tecnicas_v2)

Accion TecnicasUI(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  if (REXCVAR_GET(dbz3_heroe_tecnicas_v2)) return TecnicasV2UI(dl, a, t, p);
  const double ahora = dbz3::RelojT(ImGui::GetTime());
  static bool tipos_aplicados = false;
  if (!tipos_aplicados && H::TiposListos()) {   // C4: al llegar los tipos, la lista se rehace sin las tecnicas sin entrada
    tipos_aplicados = true;
    ReordenarTecnicas();
  }
  if (g_tec_inv.empty() && !H::InventarioTecnicas().empty()) ReordenarTecnicas();
  const int n = int(g_tec_inv.size());
  if (n > 0) {
    g_tec_cur = std::clamp(g_tec_cur, 0, n - 1);
    if (p & kUp) g_tec_cur = (g_tec_cur + n - 1) % n;
    if (p & kDown) g_tec_cur = (g_tec_cur + 1) % n;
  }
  if (g_tec_cur < g_tec_scroll) g_tec_scroll = g_tec_cur;
  if (g_tec_cur >= g_tec_scroll + kTecFilas) g_tec_scroll = g_tec_cur - kTecFilas + 1;
  if (p & (kLb | kLeft)) g_tec_hueco = (g_tec_hueco + 2) % 3;
  if (p & (kRb | kRight)) g_tec_hueco = (g_tec_hueco + 1) % 3;
  if (g_pregunta_cap > 0) {   // el aviso Si/No manda: A = cambia el moveset a ese donante, B = se queda marcada "no disponible"
    const int cap = g_pregunta_cap;
    if (p & (kA | kB)) {
      const int don = DonanteDe(cap);
      if (p & kA) {
        H::PonerMoveset(don == H::EstiloId() ? -1 : don);
        ReordenarTecnicas();
        REXLOG_INFO("dbz3 heroe: tecnica {}: moveset cambiado al donante {} (Si)", cap, don);
      } else {
        REXLOG_INFO("dbz3 heroe: tecnica {}: queda equipada pero no disponible con este estilo (No)", cap);
      }
      const int tipo = H::TipoTecnica(cap, H::DonanteEfectivo());
      if (tipo >= 0) H::Equipar(tipo, cap);
      g_tec_hueco = std::max(0, tipo);
      g_tec_cambio = true;
      g_pregunta_cap = 0;
    }
    p = 0;
  }
  if ((p & kA) && n > 0) {
    const int cap = g_tec_inv[size_t(g_tec_cur)];
    bool ya = false;
    for (int k = 0; k < 3; ++k) ya = ya || H::Equipada(k) == cap;
    if (ya) {   // A sobre una carta ya equipada la quita
      for (int k = 0; k < 3; ++k)
        if (H::Equipada(k) == cap) H::Equipar(k, 0);
    } else if (const int tipo = H::TipoTecnica(cap, H::DonanteEfectivo()); tipo >= 0) {
      if (DonanteDe(cap) != H::DonanteEfectivo()) {
        g_pregunta_cap = cap;   // C4: tecnica de otro donante: primero se pregunta (arriba)
      } else {
        H::Equipar(tipo, cap);   // va al hueco de su tipo (definitiva / E+derecha / E+izquierda); la anterior sale
        g_tec_hueco = tipo;
      }
    }
    g_tec_cambio = true;
  }
  if (p & kX) {
    H::Equipar(g_tec_hueco, 0);
    g_tec_cambio = true;
  }
  if (p & kY) {
    g_tab = 0;
    return Accion::kNada;
  }
  if (p & kB) {
    REXLOG_INFO("dbz3 heroe: tecnicas: atras ({})", g_tec_cambio ? "con cambios" : "sin cambios");
    return g_tec_cambio ? Accion::kConfirmar : Accion::kVolver;
  }
  AsegurarCartas();
  if (!H::TiposListos()) GenerarCon("tipos", L"", H::TiposRutaPublica(), "tecnicas_tipo.py");   // C4: tipo de cada tecnica
  FondoSinAnfitrion(dl, a);
  S::BannerBeta(dl, a, T::T("Técnicas", "Techniques"));
  const int ef = H::DonanteEfectivo();
  // lista (izquierda): cabecera de cada carta
  constexpr float lx0 = 40, lx1 = 420, ly0 = 172;
  const float rowh = 340.0f * 104.0f / 584.0f + 16;
  Marco(dl, a, lx0, ly0, lx1, ly0 + 24 + rowh * kTecFilas, 235);
  if (n == 0) {
    Texto(dl, a, (lx0 + lx1) * 0.5f, ly0 + 120, D::kRow, T::T("Sin técnicas todavía.", "No techniques yet."), false, true, 330);
    Texto(dl, a, (lx0 + lx1) * 0.5f, ly0 + 160, D::kSmall,
          T::T("Se abren con los estilos de lucha.", "They unlock with fighting styles."), false, true, 330);
  }
  for (int k = 0; k < kTecFilas; ++k) {
    const int i = g_tec_scroll + k;
    if (i >= n) break;
    const int cap = g_tec_inv[size_t(i)];
    const float y = ly0 + 12 + rowh * k;
    const bool sel = i == g_tec_cur;
    bool eq = false;
    for (int h = 0; h < 3; ++h) eq = eq || H::Equipada(h) == cap;
    if (sel) D::Stripe(dl, a, lx0 + 6, y - 2, lx1 - 6, y + rowh - 10, t);
    CabeceraCarta(dl, a, cap, lx0 + 20, y, 340, ahora, sel || eq ? 255 : 170);
    if (eq) Texto(dl, a, lx1 - 30, y + 14, D::kSmall, "E", true, false);
    if (DonanteDe(cap) != ef) Texto(dl, a, lx0 + 270, y + 60, 14, T::T("no disponible con este estilo", "not available with this style"), false, true, 110);
  }
  if (g_tec_scroll > 0) S::Arrows(dl, a.At(lx0 + 120, ly0 - 30), a.At(lx0 + 250, ly0 + 5), 24 * a.s, t);
  // carta elegida (centro/derecha)
  constexpr float cx0 = 450, cx1 = 1130;
  Marco(dl, a, cx0, ly0, cx1, ly0 + 24 + rowh * kTecFilas, 235);
  if (n > 0) {
    const int cap = g_tec_inv[size_t(g_tec_cur)];
    const S::Pic pic = PicPng(CartaPng(cap), ahora);
    if (pic) {
      const float maxw = 380, maxh = rowh * kTecFilas - 8;
      const float sc = std::min(maxw / pic.w, maxh / pic.h);
      S::DrawPic(dl, pic, a.At(cx0 + 20, ly0 + 14), a.At(cx0 + 20 + pic.w * sc, ly0 + 14 + pic.h * sc));
    } else {
      Texto(dl, a, cx0 + 210, ly0 + 140, D::kRow,
            Fallida("cartas") ? T::T("No se pudieron hacer las cartas.", "The cards could not be made.")
            : Generando2("cartas") ? std::string(T::T("Generando las cartas", "Making the cards")) + std::string(size_t(int(ImGui::GetTime() * 3) % 4), '.')
                                   : T::T("Carta no disponible", "Card unavailable"),
            false, true, 380);
    }
    const int don = DonanteDe(cap);
    Cara(dl, a, don, cx0 + 540, ly0 + 80, 96);
    Texto(dl, a, cx0 + 540, ly0 + 150, D::kSmall, M::Nombre(don), true, false, 200);
    Texto(dl, a, cx0 + 540, ly0 + 200, D::kSmall,
          don == ef ? std::string(T::T("Usable con tu estilo", "Usable with your style"))
                    : std::string(T::T("Pide el estilo de ", "Needs the style of ")) + M::Nombre(don),
          false, don != ef, 200);
  }
  // huecos equipados (abajo)
  const float hy = ly0 + 24 + rowh * kTecFilas + 14;
  static const char* kNomHueco[3] = {"Definitiva", "E + →", "E + ←"};   // C4: definitiva, E+derecha, E+izquierda
  for (int k = 0; k < 3; ++k) {
    const float x0 = 40 + k * 370, x1 = x0 + 352;
    Marco(dl, a, x0, hy, x1, hy + 104, k == g_tec_hueco ? 240 : 190);
    if (k == g_tec_hueco) D::Stripe(dl, a, x0 + 4, hy + 6, x1 - 4, hy + 98, t);
    const int cap = H::Equipada(k);
    if (cap > 0) CabeceraCarta(dl, a, cap, x0 + 10, hy + 6, 332, ahora, H::TecnicaActiva(cap) ? 255 : 120);
    else
      Texto(dl, a, (x0 + x1) * 0.5f, hy + 52, D::kSmall,
            std::string(k == 0 ? T::T("Definitiva", "Ultimate") : kNomHueco[k]) + " - " + T::T("libre", "empty"), false, true, 330);
  }
  if (g_pregunta_cap > 0) {   // aviso Si/No (C2 #3)
    const int don = DonanteDe(g_pregunta_cap);
    Marco(dl, a, 300, 330, 900, 540, 250);
    Texto(dl, a, 600, 372, D::kRow, std::string(T::T("Esta técnica es de ", "This technique belongs to ")) + M::Nombre(don), true, false, 540);
    Texto(dl, a, 600, 420, D::kSmall, T::T("¿Usar los golpes de ese estilo?", "Use that style's moves?"), false, false, 540);
    Texto(dl, a, 600, 470, D::kSmall * 0.85f,
          T::T("Si no, queda equipada pero no disponible con este estilo.", "If not, it stays equipped but unavailable with this style."), false, true, 560);
    S::HelpLine(dl, a.At(600, 520), 38 * a.s, {{"A", T::T("Sí", "Yes")}, {"B", T::T("No", "No")}});
  }
  S::HelpLine(dl, a.At(600, 868), 38 * a.s,
              {{"A", T::T("Equipar/quitar", "Equip/remove")}, {"X", T::T("Vaciar", "Clear")},
               {"LB", T::T("Hueco", "Slot")}, {"Y", T::T("Golpes", "Moves")}, {"B", T::T("Atrás", "Back")}});
  return Accion::kNada;
}


// ---------------------------------------------------------------------------------------------------------------------
// C4: pantalla principal del Heroe (antes: lista centrada de 9 lineas + carrusel + bocadillo del Kaio). Misma estructura que
// Crear/Tecnicas (marcos naranja de B3, banner, franja de seleccion): vista previa del MODELO a la izquierda, tres secciones
// (Apariencia / Combate / Progreso) con etiqueta y valor a la derecha, y un panel de detalle legible debajo.
// ---------------------------------------------------------------------------------------------------------------------
namespace {
std::vector<std::string> Parrafo(const std::string& s, size_t ancho) {   // corte por palabras (la fuente de B3 mide ~13 px a tam. 26)
  std::vector<std::string> out;
  std::istringstream ls(s);
  std::string linea;
  while (std::getline(ls, linea)) {
    std::istringstream ws(linea);
    std::string w, cur;
    while (ws >> w) {
      if (!cur.empty() && cur.size() + 1 + w.size() > ancho) {
        out.push_back(cur);
        cur.clear();
      }
      cur += (cur.empty() ? "" : " ") + w;
    }
    out.push_back(cur);
  }
  return out;
}
}  // namespace

void Principal(ImDrawList* dl, const S::Area& a, float t, int cursor, int tab_sel, const std::vector<std::string>& filas,
               const std::string& detalle, const std::string& aviso, const std::string& ficha) {
  const bool nueva = REXCVAR_GET(dbz3_heroe_ui_nueva);   // HEROE-V04: apagado = el dibujo de siempre
  if (!nueva) {
    FondoSinAnfitrion(dl, a);
    S::Banner(dl, a, T::T("Tu héroe (beta)", "Your hero (beta)"), ficha.c_str());
  }
  // la vista previa gira sola; stick derecho / Q-E la giran a mano (como en Crear)
  {
    static double antes = 0;
    const double ahora = dbz3::RelojT(ImGui::GetTime());
    const float dt = float(std::clamp(ahora - antes, 0.0, 0.1));
    antes = ahora;
    float stick = 0.0f;   // ponytail: el stick derecho no llega por esta version de ImGui (solo Q/E)
    if (ImGui::IsKeyDown(ImGuiKey_E)) stick += 1.0f;
    if (ImGui::IsKeyDown(ImGuiKey_Q)) stick -= 1.0f;
    g_giro += (std::abs(stick) > 0.15f ? stick * 2.0f : 0.667f) * dt;
  }
  if (nueva) {   // HEROE-V04: maqueta 03 (heroe_v2_ficha.inl); mismas filas, cursor y pestana
    DibujarFichaV2(dl, a, t, cursor, tab_sel, filas, detalle, aviso, ficha);
    return;
  }
  DibujarVista(dl, a, t);   // izquierda: el modelo del heroe girando, nombre, cuerpo y traje
  // --- pestanas (LB / RB): Apariencia / Combate / Progreso; cada una tiene 3 filas (0-2, 3-5, 6-8)
  static const char* kTabES[3] = {"APARIENCIA", "COMBATE", "PROGRESO"};
  static const char* kTabEN[3] = {"APPEARANCE", "COMBAT", "PROGRESS"};
  const int tab = std::clamp(tab_sel, 0, 2);
  constexpr float x0 = 440, x1 = 1130, ty0 = 150, ty1 = 196;
  const float tw = (x1 - x0) / 3.0f;
  for (int i = 0; i < 3; ++i) {
    const float a0 = x0 + tw * i + 4, a1 = x0 + tw * (i + 1) - 4;
    Fondo(dl, a, a0, ty0, a1, ty1, i == tab ? 240 : 150);
    if (i == tab) D::Stripe(dl, a, a0 + 2, ty0 + 3, a1 - 2, ty1 - 3, t);
    S::Frame(dl, a.At(a0, ty0), a.At(a1, ty1), a.s * 0.55f);
    Texto(dl, a, (a0 + a1) * 0.5f, (ty0 + ty1) * 0.5f, D::kRow * 0.9f, T::T(kTabES[i], kTabEN[i]), i == tab, i != tab, a1 - a0 - 20);
  }
  // --- filas de la pestana activa
  constexpr float y0 = 206, paso = 50;
  Marco(dl, a, x0, y0, x1, y0 + 5 * paso + 18, 235);
  static const int kFilasTab[3][4] = {{0, 1, 2, 10}, {3, 4, 5, 9}, {6, 7, -1, -1}};   // C4: la 9 = color del ki (Combate)
  for (int k = 0; k < 5; ++k) {
    const int f = k == 4 ? 8 : kFilasTab[tab][k];   // la 5.a ranura: "Empezar", fija en las tres pestanas
    if (f < 0 || f >= int(filas.size())) continue;
    const float cy = y0 + 9 + paso * (k + 0.5f);
    const bool sel = f == cursor;
    if (sel) D::Stripe(dl, a, x0 + 12, cy - paso * 0.5f + 4, x1 - 12, cy + paso * 0.5f - 4, t);
    std::string et = filas[size_t(f)], val;
    if (const size_t p = et.find(": "); p != std::string::npos) {
      val = et.substr(p + 2);
      et.resize(p);
    }
    if (f == 8) {   // Empezar: un solo texto grande
      Texto(dl, a, (x0 + x1) * 0.5f, cy, D::kHead, et + (val.empty() ? "" : ": " + val), sel, false, x1 - x0 - 60);
      continue;
    }
    const bool gris = f == 10 && !H::Xv2Instalado();   // piezas XV2: gris si no hay Xenoverse 2
    Texto(dl, a, x0 + 130, cy, D::kRow, et, sel, gris, 200);
    Texto(dl, a, x0 + 440, cy, D::kRow, val, sel, gris, 400);
    if (sel && !gris && f != 2 && f != 4 && f != 7) S::Arrows(dl, a.At(x0 + 236, cy - paso * 0.5f), a.At(x1 - 18, cy + paso * 0.5f), 30 * a.s, t);
  }
  // --- barras (como el panel de estadisticas de la pantalla de nivel de B3): vida, dano, resistencia, experiencia
  {
    const H::Barras b = H::Barras_();
    constexpr float by0 = 500, bh = 30, bx0 = x0 + 190, bx1 = x1 - 90;
    Marco(dl, a, x0, by0 - 14, x1, by0 + 4 * (bh + 10) + 6, 235);
    struct Fila { const char* es; const char* en; int v, m; std::string txt; };
    const Fila fs[4] = {{"VIDA", "HEALTH", b.vida, b.vida_max, Num(b.vida)},
                        {"DAÑO", "DAMAGE", b.dano, b.dano_max, Num(b.dano) + "%"},
                        {"GUARDIA", "GUARD", b.resist, b.resist_max, Num(b.resist) + "%"},
                        {"NIVEL", "LEVEL", b.xp, b.xp_max, std::string(T::T("Nv ", "Lv ")) + Num(b.nivel)}};
    for (int i = 0; i < 4; ++i) {
      const float cy = by0 + (bh + 10) * i + bh * 0.5f;
      Texto(dl, a, x0 + 100, cy, D::kSmall, T::T(fs[i].es, fs[i].en), false, false, 150);
      const ImVec2 p0 = a.At(bx0, cy - 11), p1 = a.At(bx1, cy + 11);
      dl->AddRectFilled(p0, p1, IM_COL32(8, 18, 40, 255), 4 * a.s);
      const float k = std::clamp(float(fs[i].v) / float(std::max(1, fs[i].m)), 0.0f, 1.0f);
      dl->AddRectFilled(p0, ImVec2(p0.x + (p1.x - p0.x) * k, p1.y), i == 3 ? IM_COL32(60, 200, 90, 255) : IM_COL32(40, 150, 235, 255), 4 * a.s);
      dl->AddRect(p0, p1, IM_COL32(232, 140, 32, 255), 4 * a.s, 0, 2 * a.s);
      Texto(dl, a, bx1 + 48, cy, D::kSmall * 0.9f, fs[i].txt, false, false, 90);
    }
  }
  // --- detalle (abajo): letra mas grande, blanca con perfil oscuro
  constexpr float dy0 = 768, dy1 = 852;
  Marco(dl, a, 40, dy0, x1, dy1, 240);
  const std::vector<std::string> ls = Parrafo(aviso.empty() ? detalle : aviso, 66);
  for (size_t i = 0; i < ls.size() && i < 3; ++i)
    Texto(dl, a, (40 + x1) * 0.5f, dy0 + 22 + 25.0f * float(i), D::kSmall * 0.82f, ls[i], !aviso.empty(), false, x1 - 90);
}

namespace {
std::vector<std::string> Parrafo(const std::string& s, size_t ancho);   // definida abajo (pantalla principal)
}

void PrepararFondoSala(bool habitacion, bool movesets) {
  const bool tecnicas = movesets && g_tab == 1 && H::TecnicasV2On() && !g_tv_prueba_pendiente;
  const bool usar = REXCVAR_GET(dbz3_heroe_sala_3d) && !MotorElegido() && (habitacion || tecnicas);   // la sala es un combate de fondo: con el motor, el escenario va con la figura
  const bool kame = H::CasaActual() == H::CasaHabitacion::kKame;
  dbz3::heroe_creador_3d::PrepararSala(usar ? (kame ? 56 : 66) : -1);   // ISLAND / CITY en data_cmn
}

static bool g_tecnicas_habitacion = false;
void AbrirMovesets(bool estilo) {
  g_tv_prueba_pendiente.reset();
  g_tab = 0;
  g_mov_tab = estilo ? 1 : 0;   // DS144: A en la fila Estilo abre directo la pestana Estilo; LB/RB cambia
  g_tec_cambio = false;
  g_pregunta_cap = 0;
  const bool directa = g_tecnicas_habitacion && !estilo && H::TecnicasV2On();
  g_tecnicas_habitacion = false;
  if (REXCVAR_GET(dbz3_heroe_tecnicas_directas)) {
    g_tv_foco = 0;
    g_tv_leido = -10;
    if (directa) {
      g_tv_hueco = 3;
      g_tv_cur = g_tv_scroll = 0;
      REXLOG_INFO("dbz3 heroe: Habitacion: acceso directo a Tecnicas");
    }
  }
  if (const char* e = std::getenv("DBZ3_TEST_HEROE_TEC"); directa || (e && *e == '1')) {
    g_tab = 1;
    g_tec_cur = g_tec_scroll = 0;
    ReordenarTecnicas();
  }
  g_movs = H::Movesets();
  g_mov_antes = H::MovesetEleccion();
  g_mov_cur = 0;
  for (size_t i = 0; i < g_movs.size(); ++i)
    if (g_movs[i] == g_mov_antes) g_mov_cur = int(i);
  g_mov_scroll = std::max(0, g_mov_cur / kMovCols - kMovFilas + 1);
  g_estilos = H::Estilos();
  g_est_cur = 0;
  for (size_t i = 0; i < g_estilos.size(); ++i)
    if (g_estilos[i] == H::EstiloId()) g_est_cur = int(i);
  g_est_scroll = std::max(0, g_est_cur / kMovCols - kMovFilas + 1);
  REXLOG_INFO("dbz3 heroe: pantalla de movesets abierta ({} movesets, {} estilos, actual {}, estilo {})", g_movs.size(),
              g_estilos.size(), g_mov_antes, H::EstiloId());
}

REXCVAR_DEFINE_BOOL(dbz3_heroe_aviso_formas_moveset, true, "DBZ3/Mods",
                    "Hero moveset: disclose form limits for swapped bodies");

Accion MovesetsUI(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  if (g_tab == 1) return TecnicasUI(dl, a, t, p);
  if (p & kY) {   // C2: Y pasa a la pestana Tecnicas (inventario y 4 huecos)
    g_tab = 1;
    g_tec_cur = g_tec_scroll = 0;
    g_tec_cambio = false;
    g_pregunta_cap = 0;
    ReordenarTecnicas();
    REXLOG_INFO("dbz3 heroe: tecnicas abiertas ({} en el inventario, donante {}, equipo {} {} {} {})", g_tec_inv.size(),
                H::DonanteEfectivo(), H::Equipada(0), H::Equipada(1), H::Equipada(2), H::Equipada(3));
    return Accion::kNada;
  }
  if (p & (kLb | kRb)) {   // DS144: LB/RB cambian entre la lista de movesets y la de estilos de lucha
    g_mov_tab = (g_mov_tab + 1) % 2;
    p &= uint16_t(~(kLb | kRb));
  }
  const bool est = g_mov_tab == 1;
  const std::vector<int>& lista = est ? g_estilos : g_movs;
  int& cur = est ? g_est_cur : g_mov_cur;
  int& scroll = est ? g_est_scroll : g_mov_scroll;
  const int n = std::max(1, int(lista.size()));
  cur = std::clamp(cur, 0, n - 1);
  if (p & kLeft) cur = (cur + n - 1) % n;
  if (p & kRight) cur = (cur + 1) % n;
  if (p & kUp) cur = std::max(0, cur - kMovCols);
  if (p & kDown) cur = std::min(n - 1, cur + kMovCols);
  const int fila = cur / kMovCols;
  if (fila < scroll) scroll = fila;
  if (fila >= scroll + kMovFilas) scroll = fila - kMovFilas + 1;
  if (p & kB) {
    REXLOG_INFO("dbz3 heroe: {}: atras (sigue estilo {}, moveset {})", est ? "estilos" : "movesets", H::EstiloId(),
                g_mov_antes);
    return Accion::kVolver;
  }
  if ((p & kA) && !lista.empty()) {
    const int id = lista[size_t(cur)];
    if (est) {
      H::PonerEstilo(id);
      REXLOG_INFO("dbz3 heroe: estilo {} ({}) elegido en la lista (combate siguiente; la ficha lo guarda al confirmar)",
                  id, M::Nombre(id));
    } else {
      H::PonerMoveset(id);
    }
    if (H::MareaRequiereMontaje()) PedirCombate();
    return Accion::kConfirmar;
  }
  FondoSinAnfitrion(dl, a);
  S::BannerBeta(dl, a, T::T("Elige estilo o golpes", "Choose style or moves"));
  // pestanas (DS144): Moveset / Estilo; la franja marca la activa, como en la pantalla principal
  constexpr float tx0 = 40, tx1 = 760, ty0 = 140, ty1 = 180;
  const float tw = (tx1 - tx0) * 0.5f;
  static const char* const kTabEs[2] = {"GOLPES", "ESTILO"};
  static const char* const kTabEn[2] = {"MOVES", "STYLE"};
  for (int i = 0; i < 2; ++i) {
    const float a0 = tx0 + tw * i + 4, a1 = tx0 + tw * (i + 1) - 4;
    Fondo(dl, a, a0, ty0, a1, ty1, i == g_mov_tab ? 240 : 150);
    if (i == g_mov_tab) D::Stripe(dl, a, a0 + 2, ty0 + 3, a1 - 2, ty1 - 3, t);
    S::Frame(dl, a.At(a0, ty0), a.At(a1, ty1), a.s * 0.55f);
    Texto(dl, a, (a0 + a1) * 0.5f, (ty0 + ty1) * 0.5f, D::kRow * 0.9f, T::T(kTabEs[i], kTabEn[i]), i == g_mov_tab,
          i != g_mov_tab, a1 - a0 - 20);
  }
  // rejilla (izquierda)
  constexpr float gx0 = 40, gx1 = 760, gy0 = 190, celda_w = (gx1 - gx0 - 2 * 24) / kMovCols, celda_h = 128;
  const float gy1 = gy0 + 2 * 24 + celda_h * kMovFilas;
  Marco(dl, a, gx0, gy0, gx1, gy1, 235);
  for (int k = 0; k < kMovFilas * kMovCols; ++k) {
    const int i = scroll * kMovCols + k;
    if (i >= int(lista.size())) break;
    const int id = lista[size_t(i)];
    const float cx = gx0 + 24 + celda_w * (k % kMovCols + 0.5f), cy = gy0 + 24 + celda_h * (k / kMovCols + 0.5f);
    const bool sel = i == cur, actual = est ? id == H::EstiloId() : id == g_mov_antes;
    if (sel) D::Stripe(dl, a, cx - celda_w * 0.5f + 2, cy - celda_h * 0.5f + 4, cx + celda_w * 0.5f - 2, cy + celda_h * 0.5f - 4, t);
    Cara(dl, a, id < 0 ? H::EstiloId() : id, cx, cy - 18, 64, sel || actual ? 255 : 170);
    std::string nombre = (!est && id < 0) ? std::string(T::T("Del estilo", "Style's own")) : H::MovesetNombre(id);
    if (est && H::EsMaestro(id)) nombre += " *";
    // un nombre largo se parte en dos renglones por el espacio más centrado, en vez de encogerse hasta no leerse
    size_t corte = std::string::npos;
    if (nombre.size() > 13)
      for (size_t p = nombre.find(' '); p != std::string::npos; p = nombre.find(' ', p + 1))
        if (corte == std::string::npos || std::abs(int(p * 2) - int(nombre.size())) < std::abs(int(corte * 2) - int(nombre.size()))) corte = p;
    if (corte == std::string::npos) {
      Texto(dl, a, cx, cy + 36, 24, nombre, sel, !sel, celda_w - 8);
    } else {
      Texto(dl, a, cx, cy + 28, 20, nombre.substr(0, corte), sel, !sel, celda_w - 8);
      Texto(dl, a, cx, cy + 48, 20, nombre.substr(corte + 1), sel, !sel, celda_w - 8);
    }
    if (actual) Texto(dl, a, cx, cy - 56, 15, T::T("ACTUAL", "CURRENT"), true, false, celda_w - 10);
  }
  if (scroll > 0) S::Arrows(dl, a.At(gx0 + 300, gy0 - 30), a.At(gx0 + 420, gy0 + 10), 26 * a.s, t);
  // ficha del elegido (derecha)
  const int id = lista.empty() ? (est ? H::EstiloId() : -1) : lista[size_t(cur)];
  constexpr float px0 = 790, px1 = 1130, py0 = 190;
  const float py1 = gy1;
  Marco(dl, a, px0, py0, px1, py1, 235);
  const int cara = est ? id : (id < 0 ? H::EstiloId() : H::MovesetRetrato(id));
  Cara(dl, a, id < 0 ? H::EstiloId() : id, (px0 + px1) * 0.5f, py0 + 110, 130);
  std::string titulo = est ? std::string(M::Nombre(id)) : (id < 0 ? M::Nombre(H::EstiloId()) : H::MovesetNombre(id));
  if (est && H::EsMaestro(id)) titulo += T::T(" (maestro)", " (master)");
  Texto(dl, a, (px0 + px1) * 0.5f, py0 + 200, D::kHead, titulo, true, false, px1 - px0 - 60);
  if (est) {
    Texto(dl, a, (px0 + px1) * 0.5f, py0 + 240, D::kSmall, T::T("Estilo de lucha", "Fighting style"), false, false,
          px1 - px0 - 60);
    const std::vector<std::string> ls = Parrafo(H::DetalleEstilo(id), 34);
    float yy = py0 + 280;
    for (size_t i = 0; i < ls.size() && i < 7 && yy < py1 - 40; ++i, yy += 28)
      Texto(dl, a, (px0 + px1) * 0.5f, yy, D::kSmall * 0.85f, ls[i], false, false, px1 - px0 - 50);
    if (H::EsMaestro(id))
      Texto(dl, a, (px0 + px1) * 0.5f, py1 - 46, D::kSmall * 0.8f,
            T::T("Estilo maestro: da un bonus y su cápsula.", "Master style: gives a bonus and its capsule."), false,
            false, px1 - px0 - 50);
  } else {
    Texto(dl, a, (px0 + px1) * 0.5f, py0 + 240, D::kSmall,
          id < 0 ? std::string(T::T("(los golpes del estilo)", "(the style's own moves)"))
                 : std::string(T::T("Cápsulas propias: ", "Own capsules: ")) + (cara < 0 ? std::string("—") : Num(H::CapsulasMoveset(cara))),
          false, false, px1 - px0 - 60);
    Texto(dl, a, (px0 + px1) * 0.5f, py0 + 290, D::kSmall, T::T("Golpes, combos y cámara:", "Moves, combos and camera:"),
          false, true, px1 - px0 - 60);
    Texto(dl, a, (px0 + px1) * 0.5f, py0 + 320, D::kSmall, T::T("los de este luchador.", "this fighter's."), false, true,
          px1 - px0 - 60);
    const bool aviso = REXCVAR_GET(dbz3_heroe_aviso_formas_moveset) && id >= 0 && id != H::EstiloId();
    Texto(dl, a, (px0 + px1) * 0.5f, py0 + 360, D::kSmall,
          aviso ? T::T("Vida y daño:", "Health and damage:") : T::T("Vida, daño y formas:", "Health, damage and forms:"),
          false, true, px1 - px0 - 60);
    Texto(dl, a, (px0 + px1) * 0.5f, py0 + 390, D::kSmall,
          std::string(T::T("los del estilo (", "the style's (")) + M::Nombre(H::EstiloId()) + ").", false, true,
          px1 - px0 - 60);
    if (aviso)
      Texto(dl, a, (px0 + px1) * 0.5f, py0 + 440, D::kSmall * 0.9f,
            T::T("Si tu cuerpo no es el de\neste luchador, peleas\nsin transformarte.",
                 "If your body is not this\nfighter's, you fight\nwithout transforming."),
            false, true, px1 - px0 - 44);
  }
  Marco(dl, a, gx0, gy1 + 16, px1, gy1 + 74, 200);
  Texto(dl, a, (gx0 + px1) * 0.5f, gy1 + 45, D::kSmall,
        std::string(Num(cur + 1)) + " / " + Num(n) + "   " +
            T::T("Se aplica en el combate siguiente.", "Applies from the next fight."),
        false, false, px1 - gx0 - 70);
  S::HelpLine(dl, a.At(600, 868), 38 * a.s,
              {{"A", T::T("Elegir", "Select")}, {"LB", ""},
               {"RB", T::T("Cambiar lista", "Switch list")}, {"Y", T::T("Técnicas", "Techniques")},
               {"B", T::T("Atrás", "Back")}});
  return Accion::kNada;
}

// ---------------------------------------------------------------------------------------------------------------------
// Fichas de heroe (K): lista de cac.toml, duplicar (X) y archivar (Y). A elige y vuelve a la creacion.
// ---------------------------------------------------------------------------------------------------------------------
namespace {
int g_slot_cur = 0;
}
void AbrirSlots() {
  PrecalentarVistas();
  g_slot_cur = C::SlotActivo();
  REXLOG_INFO("dbz3 heroe: fichas abiertas ({} activas, {} archivadas)", C::NumSlots(), C::NumArchivados());
}
// CAC-12 (dbz3_cac12_pantallas): lista al estilo Z WARRIORS (maqueta 1_lista): «+ Crear», filas con cara, nombre y
// titulo, ficha de resumen; A Editar, X Copiar, Y Quitar, LB Compartir, RB Pegar codigo, B Atras.
bool ModeloZW(const C::Heroe& h) {
  return MO::Habilitado() && !h.mod20.empty() && h.cac100.empty();
}
// Con el motor, también los de piezas de siempre: su tira se dibujó con el otro dibujante.
bool FiguraZWVale(const C::Heroe& h) { return ModeloZW(h) || (MotorMenu() && h.cuerpo < 44); }
// La selección puede ser distinta de la ficha activa. No cambiar el slot para dibujarla.
void FiguraZW(ImDrawList* dl, const S::Area& q, const C::Heroe& h) {
  const auto& banco = MO::Para(h.cuerpo, h.traje);
  const bool valida = !ModeloZW(h) || banco.Admite(h.mod20);
  std::string aviso;
  if (valida) {
    const double ahora = dbz3::RelojT(ImGui::GetTime());
    const std::string args = ArgsVista(h.cuerpo, h.traje, &h), clave = ClaveFicha(args);
    static std::string ultima;
    static double cambio = 0;
    if (clave != ultima) {
      ultima = clave;
      cambio = ahora;
      if (std::getenv("DBZ3_TEST_HEROE_PANTALLA")) REXLOG_INFO("dbz3 heroe: modelo de lista {}: {}", clave, args);
    }
    if (const auto* m = MallaClave(clave, ahora, 0.18)) {
      constexpr float ancho = 500, alto = 660, y0 = 138, cx = 310;
      auto cam = kCams[1];
      cam.dist = 1.05f / std::max(m->alto, 0.01f);
      cam = EncuadreGuardiaB3(*m, cam, ancho / alto, 0.88f, true);
      cam.dist *= 1.025f;
      auto luz = LuzPreviaCombate();
      luz.por_pixel = true;
      g_motor_ficha = &h;
      if (g_motor_vacio && !MotorMenu()) return;
      if (!MotorListo()) v2::Peana(dl, q, cx, y0 + alto * 0.94f, 450);
      dbz3::ps2::PonerLuzCombate(&luz);
      const bool pintado = Pintar3D(dl, *m, q.At(cx - ancho / 2, y0), q.At(cx + ancho / 2, y0 + alto),
                                     0.f, &m->malla, &cam, 0.f, true, true, -1);
      dbz3::ps2::PonerLuzCombate(nullptr);
      if (pintado || g_motor_vacio) return;
    } else if (ahora - cambio >= 0.25 && !Generando2(clave) && !Generando2("ut_" + clave)) {
      GenerarVistaFicha(clave, clave, args, Vistas() / (clave + ".malla"));
    }
    aviso = AvisoModelo(clave);
  }
  if (aviso.empty()) aviso = valida ? T::T("Preparando la vista previa", "Preparing the preview")
                                    : T::T("Falta el proveedor", "Missing provider");
  v2::Caja(dl, q, 46, 409, 572, 477);
  v2::Texto(dl, q, 309, 443, v2::kLetraFila, aviso, 1, 0, false, false, 500);
}
Accion SlotsZW(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  const int ns = C::NumSlots(), crear = C::SlotsLlenos() ? 0 : 1, n = ns + crear;
  static int cur = -1;
  if (cur < 0 || cur >= n) cur = C::SlotActivo() + crear;
  if (p & kUp) cur = (cur + n - 1) % n;
  if (p & kDown) cur = (cur + 1) % n;
  const int slot = cur - crear;   // -1: la fila «+ Crear»
  if (p & kB) return cur = -1, Accion::kVolver;
  if ((p & kA) && slot < 0) {
    const int nuevo = H::NuevaFichaPropia();
    if (nuevo < 0) return Accion::kNada;
    C::ElegirSlot(nuevo);
    REXLOG_INFO("dbz3 heroe: CAC-12: lista: crear (ficha {})", nuevo + 1);
    return cur = -1, Accion::kCrear;
  }
  if (slot >= 0 && (p & (kA | kLb | kRb))) {
    C::ElegirSlot(slot);
    g_lista_pend = (p & kLb) ? 1 : (p & kRb) ? 2 : 0;
    REXLOG_INFO("dbz3 heroe: CAC-12: lista: editar ficha {}", slot + 1);
    return cur = -1, Accion::kCrear;
  }
  if ((p & kX) && slot >= 0 && !C::SlotsLlenos()) {
    C::DuplicarSlot(slot);
    REXLOG_INFO("dbz3 heroe: CAC-12: lista: copia de la ficha {}", slot + 1);
  }
  if ((p & kY) && slot >= 0 && ns > 1) {
    C::ArchivarSlot(slot);
    cur = std::min(cur, C::NumSlots() + crear - 1);
    REXLOG_INFO("dbz3 heroe: CAC-12: lista: ficha {} quitada (archivada)", slot + 1);
  }
  const S::Area q = v2::Lienzo(a);
  const MotorAqui aqui(true, 54);
  if (!MotorListo() && !v2::Fondo(dl, a, v2::kFondoCreador)) FondoSinAnfitrion(dl, a);   // el fondo del creador (maqueta 1_lista)
  v2::Titulo(dl, q, T::T("Tus guerreros", "Your warriors"));
  const int sel = cur - crear;
  if (sel >= 0) {
    const C::Heroe& h = C::Slot(sel);
    if (FiguraZWVale(h)) FiguraZW(dl, q, h);
    else if (const S::Pic tira = Vista(h.cuerpo, h.traje, dbz3::RelojT(ImGui::GetTime())))
      PintarTira(dl, q, tira, 60, 170, 560, 800);
    else Cara(dl, q, h.cuerpo, 312, 480, 260);
  } else if (const C::Heroe& h = C::Slot(C::SlotActivo()); MotorMenu() && FiguraZWVale(h)) g_motor_vacio = true, FiguraZW(dl, q, h);   // «+ Crear»: que no salte el fondo
  const float x0 = v2::kPanX0, x1 = v2::kPanX1, y0 = v2::kPanY0 + 20, fila = 112;
  const float y1 = y0 + 90 + fila * std::max(n - crear, 1) + 100;
  v2::Panel(dl, q, x0, y0, x1, y1);
  float y = y0 + 30;
  if (crear) {
    if (cur == 0) v2::Franja(dl, q, x0 + 10, y - 6, x1 - 10, y + 56, t);
    v2::Texto(dl, q, x0 + 40, y + 24, v2::kLetraTitulo, T::T("+ Crear guerrero", "+ Create warrior"), 0, 2, cur == 0);
    y += 70;
  }
  for (int i = 0; i < ns; ++i, y += fila) {
    const C::Heroe& h = C::Slot(i);
    const bool s = i == sel;
    if (s) v2::Franja(dl, q, x0 + 10, y, x1 - 10, y + fila - 8, t);
    if (ModeloZW(h)) {
      v2::Caja(dl, q, x0 + 39, y + 15, x0 + 121, y + fila - 23);
      v2::Texto(dl, q, x0 + 80, y + fila * 0.5f - 4, v2::kLetraTitulo, Num(i + 1), 1, 2, s);
    } else Cara(dl, q, H::CuerpoPropio(h.cuerpo) ? h.estilo : h.cuerpo, x0 + 80, y + fila * 0.5f - 4, 90, s ? 255 : 170);
    v2::Texto(dl, q, x0 + 145, y + 34, v2::kLetraFila, H::NombreMostrado(h.nombre), 0, 0, s, false, x1 - x0 - 190);
    v2::Texto(dl, q, x0 + 145, y + 74, v2::kLetraPeque, h.titulo.empty() ? std::string(T::T("(sin título)", "(no title)")) : h.titulo, 0, 1, s,
              false, x1 - x0 - 190);
  }
  if (sel >= 0) {
    const C::Heroe& h = C::Slot(sel);
    const int tec = H::TecnicasEnFicha(h);
    v2::Caja(dl, q, x0 + 20, y1 - 86, x1 - 20, y1 - 26);
    v2::Texto(dl, q, x0 + 40, y1 - 56, v2::kLetraPeque,
              std::string(T::T("Cuerpo: ", "Body: ")) +
                  (ModeloZW(h) ? T::T(MO::Para(h.cuerpo, h.traje).Nombre(h.mod20, false), MO::Para(h.cuerpo, h.traje).Nombre(h.mod20, true)) : M::Nombre(h.cuerpo)) +
                  "  ·  " + T::T("Técnicas ", "Skills ") + Num(tec) + "/4  ·  " +
                  T::T("Maestro: ", "Master: ") + M::Nombre(h.estilo) + "  ·  " + T::T("Nv ", "Lv ") + Num(h.nivel),
              0, 0, false, false, x1 - x0 - 80);
  }
  v2::BarraAyuda(dl, q, {{"A", T::T("Editar", "Edit")}, {"X", T::T("Copiar", "Copy")}, {"Y", T::T("Quitar", "Remove")},
                         {"LB", T::T("Compartir", "Share")}, {"RB", T::T("Pegar código", "Paste code")}, {"B", T::T("Atrás", "Back")}});
  return Accion::kNada;
}
Accion SlotsUI(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  if (TituloCac12() && REXCVAR_GET(dbz3_heroe_ui_nueva)) return SlotsZW(dl, a, t, p);
  // C2: selector propio de heroes: kMaxSlots (3) tarjetas; una vacia crea un heroe nuevo con A.
  const int n = std::max(1, C::NumSlots());
  const int total = C::kMaxSlots;
  g_slot_cur = std::clamp(g_slot_cur, 0, total - 1);
  if (p & (kLeft | kLb)) g_slot_cur = (g_slot_cur + total - 1) % total;
  if (p & (kRight | kRb)) g_slot_cur = (g_slot_cur + 1) % total;
  if (p & kB) {
    REXLOG_INFO("dbz3 heroe: fichas: atras");
    return Accion::kVolver;
  }
  if (p & kX) {
    if (g_slot_cur >= n) {
      REXLOG_INFO("dbz3 heroe: fichas: duplicar sobre una ficha vacia: nada");
    } else if (C::SlotsLlenos()) {
      REXLOG_WARN("dbz3 heroe: fichas: maximo {} heroes", C::kMaxSlots);
    } else {
      C::DuplicarSlot(g_slot_cur);
      g_slot_cur = C::NumSlots() - 1;
      REXLOG_INFO("dbz3 heroe: ficha duplicada: ahora {} heroes (activa {})", C::NumSlots(), g_slot_cur + 1);
    }
  }
  if (p & kY) {
    if (g_slot_cur >= n) {
      if (C::NumArchivados() > 0 && !C::SlotsLlenos()) {   // Y sobre una vacia recupera el ultimo archivado
        C::RestaurarArchivado(C::NumArchivados() - 1);
        g_slot_cur = C::NumSlots() - 1;
        REXLOG_INFO("dbz3 heroe: ficha restaurada: {} activas, {} archivadas", C::NumSlots(), C::NumArchivados());
      }
    } else if (C::NumSlots() <= 1) {
      REXLOG_WARN("dbz3 heroe: fichas: no se puede archivar el unico heroe");
    } else {
      C::ArchivarSlot(g_slot_cur);
      g_slot_cur = std::clamp(g_slot_cur, 0, C::NumSlots() - 1);
      REXLOG_INFO("dbz3 heroe: ficha archivada: quedan {} activas, {} archivadas", C::NumSlots(), C::NumArchivados());
    }
  }
  if (p & kA) {
    if (g_slot_cur >= C::NumSlots()) {
      const int nuevo = H::NuevaFichaPropia();
      if (nuevo < 0) {
        REXLOG_WARN("dbz3 heroe: fichas: no se pudo crear (lleno)");
        return Accion::kNada;
      }
      g_slot_cur = nuevo;
      REXLOG_INFO("dbz3 heroe: heroe nuevo en la ficha {}/{}", g_slot_cur + 1, C::kMaxSlots);
      C::ElegirSlot(g_slot_cur);
      return Accion::kCrear;   // "Nueva partida": al crearlo se abre la creacion del heroe
    }
    C::ElegirSlot(g_slot_cur);
    REXLOG_INFO("dbz3 heroe: ficha elegida {}/{}", g_slot_cur + 1, C::NumSlots());
    return Accion::kConfirmar;
  }
  FondoSinAnfitrion(dl, a);
  S::BannerBeta(dl, a, T::T("Tus héroes", "Your heroes"));
  constexpr float gx0 = 40, gx1 = 1130, gy0 = 172, ch = 470;
  const float cw = (gx1 - gx0 - 2 * 20) / total;
  for (int i = 0; i < total; ++i) {
    const float x0 = gx0 + i * (cw + 20), y0 = gy0;
    const float x1 = x0 + cw, y1 = y0 + ch;
    const bool sel = i == g_slot_cur;
    if (i >= C::NumSlots()) {
      // tarjeta "Nueva partida": mismo aro dorado y franja verde (piezas nativas recoloreadas) con un + dentro
      Marco(dl, a, x0, y0, x1, y1, sel ? 235 : 150);
      if (sel) D::Stripe(dl, a, x0 + 2, y0 + 4, x1 - 2, y1 - 4, t);
      const double ahora = dbz3::RelojT(ImGui::GetTime());
      const float cx = (x0 + x1) * 0.5f, cy = y0 + 140;
      if (const S::Pic ag = Arte("agua", ahora))
        S::DrawPic(dl, ag, a.At(x0 + 24, y0 + 246), a.At(x1 - 24, y0 + 296), ImVec4(40, 20, 472, 108),
                   IM_COL32(255, 255, 255, sel ? 235 : 110));
      if (const S::Pic ar = Arte("anillo", ahora))
        S::DrawPic(dl, ar, a.At(cx - 160, cy - 160), a.At(cx + 160, cy + 160), ImVec4(0, 0, 0, 0),
                   IM_COL32(255, 255, 255, sel ? 255 : 120));
      Texto(dl, a, cx, cy, 120, "+", sel, !sel);
      Texto(dl, a, cx, y0 + 271, D::kHead, T::T("Nueva partida", "New game"), sel, !sel, cw - 30);
      Texto(dl, a, cx, y0 + 330, D::kSmall, T::T("Crea tu héroe", "Create your hero"), false, true, cw - 30);
      Texto(dl, a, cx, y0 + 384, D::kSmall, std::string(T::T("Ficha ", "Slot ")) + Num(i + 1) + "/" + Num(total), false, true,
            cw - 30);
      continue;
    }
    const bool act = i == C::SlotActivo();
    Marco(dl, a, x0, y0, x1, y1, sel ? 240 : 200);
    if (sel) D::Stripe(dl, a, x0 + 2, y0 + 4, x1 - 2, y1 - 4, t);
    const C::Heroe& h = C::Slot(i);
    {   // aro dorado (pieza nativa recoloreada) con la cara dentro; la franja verde de agua tras el nombre
      const double ahora = dbz3::RelojT(ImGui::GetTime());
      const float cx = (x0 + x1) * 0.5f, cy = y0 + 140;
      if (const S::Pic ag = Arte("agua", ahora))
        S::DrawPic(dl, ag, a.At(x0 + 24, y0 + 246), a.At(x1 - 24, y0 + 296), ImVec4(40, 20, 472, 108),
                   IM_COL32(255, 255, 255, sel ? 235 : 110));
      if (const S::Pic ar = Arte("anillo", ahora)) {
        const float r = 160;   // el aro visible mide ~64 % de la imagen
        S::DrawPic(dl, ar, a.At(cx - r, cy - r), a.At(cx + r, cy + r), ImVec4(0, 0, 0, 0),
                   IM_COL32(255, 255, 255, sel || act ? 255 : 130));
      }
      // retrato propio: la cara del luchador del cuerpo del heroe; con cuerpo UT (100..105) no hay cara nativa y vale la del
      // estilo (el luchador nativo de quien es su moveset). Nunca una cara fija.
      Cara(dl, a, H::CuerpoPropio(h.cuerpo) ? h.estilo : h.cuerpo, cx, cy, 104, sel || act ? 255 : 170);
    }
    Texto(dl, a, (x0 + x1) * 0.5f, y0 + 270, D::kHead, H::NombreMostrado(h.nombre), sel, !sel, cw - 30);
    Texto(dl, a, (x0 + x1) * 0.5f, y0 + 316, D::kSmall,
          std::string(T::T("Nivel ", "Level ")) + Num(h.nivel) + "  ·  " + std::string(T::T("Saga ", "Saga ")) + Num(h.saga + 1),
          false, true, cw - 30);
    Texto(dl, a, (x0 + x1) * 0.5f, y0 + 350, D::kSmall, M::Nombre(h.cuerpo) + "  ·  " + M::Nombre(h.estilo), false, true,
          cw - 30);
    Texto(dl, a, (x0 + x1) * 0.5f, y0 + 384, D::kSmall,
          std::string(T::T("Ficha ", "Slot ")) + Num(i + 1) + "/" + Num(total), false, true, cw - 30);
    if (act) Texto(dl, a, (x0 + x1) * 0.5f, y0 + 430, D::kSmall, T::T("ACTIVO", "CURRENT"), true, false, cw - 30);
  }
  if (C::ArchivadosPorLimite() > 0)
    Texto(dl, a, 600, 700, D::kSmall,
          std::string(T::T("Tu partida tenía más de 3 héroes: ", "Your save had more than 3 heroes: ")) + Num(C::ArchivadosPorLimite()) +
              T::T(" quedan archivados (Y sobre una ficha vacía los recupera).", " are archived (Y on an empty slot restores them)."),
          true, false, 1000);
  Texto(dl, a, 600, 668, D::kSmall,
        std::string(T::T("Héroes: ", "Heroes: ")) + Num(C::NumSlots()) + "/" + Num(C::kMaxSlots) + "   " +
            T::T("Archivados: ", "Archived: ") + Num(C::NumArchivados()),
        false, false);
  S::HelpLine(dl, a.At(600, 868), 38 * a.s,
              {{"A", T::T("Elegir/crear", "Select/create")}, {"X", T::T("Duplicar", "Duplicate")},
               {"Y", T::T("Archivar/recuperar", "Archive/restore")}, {"B", T::T("Atrás", "Back")}});
  return Accion::kNada;
}

// ---------------------------------------------------------------------------------------------------------------------
// Mapa del mundo (studies 8 fase 2, H5): las sagas como puntos de un mapa propio (dibujado por codigo, sin arte), el
// heroe en 3D (la malla de su ficha, ps2::Escena) vuela de un punto a otro y el radar cuenta las Esferas (una por saga
// completada). A en la saga siguiente la empieza. Es la "alternativa barata" de heroe_pasos.md H5 (no el mapa de DU).
// ---------------------------------------------------------------------------------------------------------------------
namespace {
int g_mapa_cur = 0;
float g_mapa_x = 0, g_mapa_y = 0;   // posicion del heroe (px del area), va hacia el punto del cursor
double g_mapa_t = 0;
std::string g_mapa_aviso;
// Una vista del héroe puede seguir en marcha al confirmar. Terminar esa vista no prepara el combate.
enum class PreparacionMapa { kLibre, kEsperaVista, kMontaje };
PreparacionMapa g_mapa_preparando = PreparacionMapa::kLibre;
constexpr float kMx0 = 40, kMx1 = 820, kMy0 = 172, kMy1 = 760;
// Puntos de las sagas en el mapa (fraccion del panel) [H]: un camino de oeste a este, la ultima en el centro.
constexpr float kPuntos[][2] = {{0.12f, 0.70f}, {0.26f, 0.42f}, {0.38f, 0.72f}, {0.50f, 0.36f}, {0.62f, 0.66f},
                                {0.74f, 0.30f}, {0.86f, 0.58f}, {0.55f, 0.15f}, {0.30f, 0.20f}, {0.80f, 0.85f}};
ImVec2 Punto(int i) {
  const int n = int(std::size(kPuntos));
  const float* p = kPuntos[std::clamp(i, 0, n - 1)];
  return ImVec2(kMx0 + 30 + (kMx1 - kMx0 - 60) * p[0], kMy0 + 30 + (kMy1 - kMy0 - 60) * p[1]);
}
void Tierra(ImDrawList* dl, const S::Area& a) {   // mar, islas y montes (formas fijas) [H]
  dl->AddRectFilledMultiColor(a.At(kMx0 + 12, kMy0 + 12), a.At(kMx1 - 12, kMy1 - 12), IM_COL32(30, 90, 170, 255),
                              IM_COL32(30, 90, 170, 255), IM_COL32(10, 40, 110, 255), IM_COL32(10, 40, 110, 255));
  static const float kIslas[][4] = {{0.20f, 0.60f, 0.20f, 0.30f}, {0.45f, 0.50f, 0.25f, 0.34f},
                                    {0.75f, 0.50f, 0.22f, 0.36f}, {0.40f, 0.18f, 0.24f, 0.13f},
                                    {0.82f, 0.86f, 0.10f, 0.08f}, {0.08f, 0.25f, 0.06f, 0.10f}};
  const float w = kMx1 - kMx0 - 60, h = kMy1 - kMy0 - 60;
  for (const auto& i : kIslas) {
    const ImVec2 c = a.At(kMx0 + 30 + w * i[0], kMy0 + 30 + h * i[1]);
    const ImVec2 r(w * i[2] * 0.5f * a.s, h * i[3] * 0.5f * a.s);
    dl->AddEllipseFilled(c, ImVec2(r.x + 6 * a.s, r.y + 6 * a.s), IM_COL32(225, 205, 140, 255), 0, 40);   // playa
    dl->AddEllipseFilled(c, r, IM_COL32(70, 150, 60, 255), 0, 40);
    dl->AddEllipseFilled(ImVec2(c.x - r.x * 0.2f, c.y - r.y * 0.15f), ImVec2(r.x * 0.5f, r.y * 0.45f),
                         IM_COL32(95, 170, 75, 255), 0, 30);
    for (int m = 0; m < 3; ++m) {   // montes
      const float mx = c.x + r.x * (-0.4f + 0.4f * m), my = c.y + r.y * (m == 1 ? -0.1f : 0.25f), s = 14 * a.s;
      dl->AddTriangleFilled(ImVec2(mx, my - s), ImVec2(mx - s, my + s * 0.6f), ImVec2(mx + s, my + s * 0.6f),
                            IM_COL32(130, 105, 70, 255));
      dl->AddTriangleFilled(ImVec2(mx, my - s), ImVec2(mx - s * 0.35f, my - s * 0.4f), ImVec2(mx + s * 0.35f, my - s * 0.4f),
                            IM_COL32(245, 245, 250, 255));
    }
  }
}
void Esfera(ImDrawList* dl, ImVec2 c, float r, int estrellas, int alfa = 255) {
  dl->AddCircleFilled(c, r, IM_COL32(250, 150, 30, alfa), 20);
  dl->AddCircleFilled(ImVec2(c.x - r * 0.3f, c.y - r * 0.3f), r * 0.35f, IM_COL32(255, 230, 170, alfa), 12);
  dl->AddCircle(c, r, IM_COL32(120, 50, 0, alfa), 20, 1.5f);
  for (int k = 0; k < estrellas; ++k) {
    const float ang = 6.2831853f * k / std::max(estrellas, 1), d = estrellas > 1 ? r * 0.38f : 0;
    dl->AddCircleFilled(ImVec2(c.x + std::cos(ang) * d, c.y + std::sin(ang) * d), r * 0.16f, IM_COL32(200, 20, 20, alfa), 8);
  }
}
}  // namespace

void AbrirMapa() {
  const int total = std::max(1, std::min(H::SagasDelMapa(), int(std::size(kPuntos))));
  const H::rutas::EstadoMapa st = H::rutas::CalcularEstadoMapa(
      H::EtapaRuta(), total, H::VueltaRuta(), H::RutaCompletada(), H::Saga(),
      H::ColeccionVueltasOn() && H::Rutas());
  g_mapa_cur = st.cursor_inicial;   // HM-02 / NHER4: por etapa real de ruta cuando C2+Rutas ON
  const ImVec2 p = Punto(g_mapa_cur);
  g_mapa_x = p.x, g_mapa_y = p.y;
  g_mapa_t = 0;
  g_mapa_aviso.clear();
  g_mapa_preparando = PreparacionMapa::kLibre;
  REXLOG_INFO("dbz3 heroe: mapa abierto ({} sagas, completadas {}, la siguiente {})", H::SagasTotal(),
              std::min(H::Saga(), H::SagasTotal()), H::Saga() + 1);
#ifdef _WIN32
  dbz3::estado::AvisarMapa();
#endif
}

Accion MapaUI(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  heroe_escena3d::Adelantar();
  const int total = std::max(1, std::min(H::SagasDelMapa(), int(std::size(kPuntos))));
  const H::rutas::EstadoMapa st = H::rutas::CalcularEstadoMapa(
      H::EtapaRuta(), total, H::VueltaRuta(), H::RutaCompletada(), H::Saga(),
      H::ColeccionVueltasOn() && H::Rutas());
  const int sig = st.sig;
  const int hechas = st.hechas;
  const int antes = g_mapa_cur;
  if (p & (kRight | kDown)) g_mapa_cur = std::min(g_mapa_cur + 1, total - 1);   // se ven todas; solo empieza la siguiente jugable
  if (p & (kLeft | kUp)) g_mapa_cur = std::max(g_mapa_cur - 1, 0);
  if (REXCVAR_GET(dbz3_heroe_ui_nueva) && (p & (kLb | kRb)))   // HEROE-V05-B: "LB Saga" (maqueta 04): LB la siguiente, RB la
    g_mapa_cur = (g_mapa_cur + ((p & kLb) ? 1 : total - 1)) % total;   // anterior, dando la vuelta
  if (g_mapa_cur != antes) {
    g_mapa_preparando = PreparacionMapa::kLibre;
    g_mapa_aviso.clear();
    REXLOG_INFO("dbz3 heroe: mapa: saga {} ({})", g_mapa_cur + 1, H::NombreSaga(H::TramoDelMapa(g_mapa_cur), true));
  }
  bool automatico = false;   // la historia que se pidió ya está montada: empieza sola, una vez, si el cursor sigue en ella
  if (g_mapa_preparando == PreparacionMapa::kEsperaVista && !HayGenerando()) {
    g_mapa_preparando = PreparacionMapa::kLibre;
    if (g_mapa_cur == sig && !(p & kB)) p |= kA;   // ejecutar la petición que quedó pendiente
  }
  if (g_mapa_preparando == PreparacionMapa::kMontaje && !HayGenerando()) {
    g_mapa_preparando = PreparacionMapa::kLibre;
    automatico = !MontajeFallido() && g_mapa_cur == sig && !(p & kB);
    if (automatico) p |= kA;
    g_mapa_aviso = MontajeFallido() ? T::T("No se pudo preparar la historia. Revisa los datos del juego.", "Story setup failed. Check your game files.")
                                    : T::T("Historia lista. Pulsa A.", "Story ready. Press A.");
    REXLOG_INFO("dbz3 heroe: mapa: preparación terminada, fallo {}", MontajeFallido());
  }
  if (p & kB) {
    g_mapa_preparando = PreparacionMapa::kLibre;
    return Accion::kVolver;
  }
  if (p & kA) {
    if (g_mapa_cur >= H::kSagasJugables) {
      g_mapa_aviso = T::T("En desarrollo: esta saga aún no se puede jugar.", "In development: this saga cannot be played yet.");
      REXLOG_INFO("dbz3 heroe: mapa: la saga {} esta en desarrollo (bloqueada)", g_mapa_cur + 1);
    } else if (g_mapa_cur == sig && FichaUnica() && H::Rutas() && !H::DuDisponible()) {
      // Si cambió el aspecto o el donante, no derivar en silencio a la campaña clásica con otro modelo.
      int estado = 0;
      H::TrajeCombate(&estado);
      if (H::HistoriaMontada() && (estado == 2 || !dbz3::campaigns::HistoriaHeroeCargada(H::CasillaDu()))) {
        g_mapa_aviso = T::T("Reinicia el juego para usar tu héroe en la historia.", "Restart the game to use your hero in Story.");
        dbz3::rpg::PedirReinicio();
      } else if (automatico) {   // montada y aún no disponible: decirlo, sin volver a montarla en bucle
        g_mapa_aviso = T::T("No se pudo preparar la historia. Revisa los datos del juego.", "Story setup failed. Check your game files.");
      } else if (g_mapa_preparando == PreparacionMapa::kLibre) {
        if (HayGenerando()) {
          g_mapa_preparando = PreparacionMapa::kEsperaVista;
          REXLOG_INFO("dbz3 heroe: mapa: montaje en espera de la vista, ficha {}", H::FichaNumero());
        } else {
          PedirCombate();
          g_mapa_preparando = PreparacionMapa::kMontaje;
        }
        g_mapa_aviso = T::T("Preparando la historia. Empezará sola al terminar.", "Preparing Story. It will start by itself when ready.");
      }
      REXLOG_INFO("dbz3 heroe: entrada DU pendiente: ficha {}, estado {}", H::FichaNumero(), estado);
    } else if (g_mapa_cur == sig && H::DuDisponible() && HistoriaEnOtroIdioma() && !HayGenerando()) {
      PedirCombate();
      g_idioma_rehecho = true;
      g_mapa_preparando = PreparacionMapa::kMontaje;
      g_mapa_aviso = T::T("Preparando la historia. Empezará sola al terminar.", "Preparing Story. It will start by itself when ready.");
    } else if (g_mapa_cur == sig) {
      REXLOG_INFO("dbz3 heroe: mapa: empezar la saga {} ({}){}", g_mapa_cur + 1, H::NombreSaga(H::TramoDelMapa(g_mapa_cur), true),
                  st.nueva_vuelta ? ", nueva vuelta " + std::to_string(H::VueltaRuta() + 1)
                  : st.vuelta_idx > 0 ? ", vuelta " + std::to_string(st.vuelta_idx + 1) : std::string());
      return Accion::kConfirmar;
    } else if (st.nueva_vuelta) {
      g_mapa_aviso = T::T("Ruta completada: pulsa A en la saga 1 para empezar una nueva vuelta.",
                          "Route completed: press A on saga 1 to start a new lap.");
    } else if (g_mapa_cur < sig) {
      g_mapa_aviso = T::T("Saga completada: ya tienes su Bola de Dragón.", "Saga cleared: you already have its Dragon Ball.");
      REXLOG_INFO("dbz3 heroe: mapa: la saga {} ya esta completada", g_mapa_cur + 1);
    } else {
      g_mapa_aviso = T::T("Bloqueada: completa antes la saga anterior.", "Locked: clear the previous saga first.");
    }
  }
  if (REXCVAR_GET(dbz3_heroe_ui_nueva)) {   // HEROE-V04/V05-B: maqueta 04 (heroe_v2_mapa.inl); misma entrada, arriba; sin el
    // heroe 3D volando (V05-B: la maqueta pone una marca sobre el combate actual)
    DibujarMapaV2(dl, a, t, total, hechas, g_mapa_cur, ImVec4(kMx0, kMy0, kMx1, kMy1), g_mapa_aviso);
    return Accion::kNada;
  }
  FondoSinAnfitrion(dl, a);
  const int vuelta = st.vuelta_idx + 1;
  std::string titulo = T::T("Mapa del mundo", "World map");
  if (vuelta > 1) titulo += std::string(T::T(" - Vuelta ", " - Lap ")) + std::to_string(vuelta);
  S::BannerBeta(dl, a, titulo.c_str());
  Marco(dl, a, kMx0, kMy0, kMx1, kMy1, 235);
  Tierra(dl, a);
  // camino entre sagas (completado: dorado; por hacer: discontinuo)
  for (int i = 0; i + 1 < total; ++i) {
    const ImVec2 p0 = a.At(Punto(i).x, Punto(i).y), p1 = a.At(Punto(i + 1).x, Punto(i + 1).y);
    if (i < hechas) {
      dl->AddLine(p0, p1, IM_COL32(255, 210, 80, 255), 4 * a.s);
    } else {
      for (int k = 0; k < 12; k += 2)
        dl->AddLine(ImVec2(p0.x + (p1.x - p0.x) * k / 12, p0.y + (p1.y - p0.y) * k / 12),
                    ImVec2(p0.x + (p1.x - p0.x) * (k + 1) / 12, p0.y + (p1.y - p0.y) * (k + 1) / 12),
                    IM_COL32(230, 230, 240, 160), 3 * a.s);
    }
  }
  for (int i = 0; i < total; ++i) {
    const ImVec2 c = a.At(Punto(i).x, Punto(i).y);
    const bool hecha = i < hechas, siguiente = i == sig, sel = i == g_mapa_cur;
    if (sel) dl->AddCircle(c, (26 + 4 * std::sin(t * 6)) * a.s, IM_COL32(255, 255, 255, 230), 32, 3 * a.s);
    if (hecha) {
      Esfera(dl, c, 15 * a.s, i % 7 + 1);
    } else {
      dl->AddCircleFilled(c, 13 * a.s, siguiente && i < H::kSagasJugables ? IM_COL32(220, 40, 40, 255) : IM_COL32(90, 90, 100, 230), 20);
      dl->AddCircle(c, 13 * a.s, IM_COL32(20, 10, 0, 255), 20, 2 * a.s);
    }
    Texto(dl, a, Punto(i).x, Punto(i).y + 30, D::kSmall * 0.8f, Num(i + 1), sel, !sel && !siguiente && !hecha, 60);
  }
  // el heroe vuela hacia el punto del cursor (3D, la malla de su ficha)
  const double ahora = dbz3::RelojT(ImGui::GetTime());
  const float dt = g_mapa_t > 0 ? float(std::min(ahora - g_mapa_t, 0.1)) : 0.0f;
  g_mapa_t = ahora;
  const ImVec2 dest = Punto(g_mapa_cur);
  const float k = 1.0f - std::exp(-4.0f * dt);
  const float dx = dest.x - g_mapa_x;
  g_mapa_x += (dest.x - g_mapa_x) * k;
  g_mapa_y += (dest.y - g_mapa_y) * k;
  const bool vuela = std::abs(dest.x - g_mapa_x) + std::abs(dest.y - g_mapa_y) > 3;
  const float alto = vuela ? 26.0f : 8.0f + 4.0f * std::sin(t * 3);
  const Modelo3D* mf = MallaFicha(H::Cuerpo(), H::Traje(), Ficha(), ahora);
  bool pintada = false;
  if (const Modelo3D* m3 = CuerpoUT() ? nullptr : (mf ? mf : Malla3D(H::Cuerpo(), H::Traje(), ahora))) {
    const float giro = vuela ? (dx >= 0 ? 1.5708f : -1.5708f) : 0.0f;
    pintada = Pintar3D(dl, *m3, a.At(g_mapa_x - 60, g_mapa_y - 150 - alto), a.At(g_mapa_x + 60, g_mapa_y - alto), giro);
    if (pintada) dl->AddEllipseFilled(a.At(g_mapa_x, g_mapa_y - 4), ImVec2(22 * a.s, 6 * a.s), IM_COL32(0, 0, 0, 90));
  }
  if (!pintada) {
    if (CuerpoUT()) {
      if (const auto p = VistaUT(H::Cuerpo(), H::Traje(), ahora)) {
        const float frame = p.h;
        const float kf = vuela ? (dx > 0 ? 3.0f : 9.0f) : 0.0f;   // 12 giros: 90/270 grados
        S::DrawPic(dl, p, a.At(g_mapa_x - 55, g_mapa_y - 130 - alto), a.At(g_mapa_x + 55, g_mapa_y - alto),
                   ImVec4(kf * frame, 0, (kf + 1) * frame, p.h));
        pintada = true;
      }
    }
    if (!pintada) Cara(dl, a, CuerpoUT() ? H::EstiloId() : H::Cuerpo(), g_mapa_x, g_mapa_y - 40 - alto, 64);
  }
  // radar (derecha): una Esfera por saga completada
  constexpr float rx0 = 840, rx1 = 1160;
  Marco(dl, a, rx0, kMy0, rx1, kMy1, 235);
  const ImVec2 rc = a.At((rx0 + rx1) * 0.5f, kMy0 + 130);
  const float rr = 95 * a.s;
  dl->AddCircleFilled(rc, rr, IM_COL32(20, 70, 30, 255), 48);
  for (int g = 1; g <= 3; ++g) dl->AddCircle(rc, rr * g / 3, IM_COL32(90, 220, 110, 160), 48, 1.5f * a.s);
  dl->AddLine(ImVec2(rc.x - rr, rc.y), ImVec2(rc.x + rr, rc.y), IM_COL32(90, 220, 110, 160), 1.5f * a.s);
  dl->AddLine(ImVec2(rc.x, rc.y - rr), ImVec2(rc.x, rc.y + rr), IM_COL32(90, 220, 110, 160), 1.5f * a.s);
  const float barrido = t * 2.0f;
  dl->AddLine(rc, ImVec2(rc.x + std::cos(barrido) * rr, rc.y + std::sin(barrido) * rr), IM_COL32(180, 255, 190, 220),
              2.5f * a.s);
  const int esferas = __builtin_popcount(unsigned(H::Esferas()));
  for (int i = 0; i < 7; ++i) {   // recogidas: en el centro; por recoger: puntos que parpadean donde estan sus sagas
    const float ang = 6.2831853f * i / 7 - 1.5708f;
    if (i < esferas) {
      Esfera(dl, ImVec2(rc.x + std::cos(ang) * rr * 0.32f, rc.y + std::sin(ang) * rr * 0.32f), 9 * a.s, i + 1);
    } else if (std::fmod(t * 2.0f + i * 0.3f, 2.0f) < 1.3f) {
      dl->AddCircleFilled(ImVec2(rc.x + std::cos(ang * 1.7f) * rr * 0.8f, rc.y + std::sin(ang * 1.7f) * rr * 0.8f),
                          5 * a.s, IM_COL32(255, 200, 60, 255), 10);
    }
  }
  Texto(dl, a, (rx0 + rx1) * 0.5f, kMy0 + 250, D::kSmall, std::string(T::T("Bolas de Dragón: ", "Dragon Balls: ")) +
        Num(esferas) + " / 7", true, false, rx1 - rx0 - 40);
  // ficha de la saga del cursor
  const int s = g_mapa_cur, tramo = H::TramoDelMapa(s);
  float y = kMy0 + 300;
  Texto(dl, a, (rx0 + rx1) * 0.5f, y, D::kRow, H::NombreSaga(tramo, true), true, false, rx1 - rx0 - 40);
  y += 40;
  Texto(dl, a, (rx0 + rx1) * 0.5f, y, D::kSmall,
        s < hechas ? T::T("Completada", "Cleared")
        : s >= H::kSagasJugables ? T::T("En desarrollo", "In development")
        : s == sig ? T::T("Siguiente: A para empezar", "Next: A to start") : T::T("Bloqueada", "Locked"), false,
        s < hechas, rx1 - rx0 - 40);
  y += 38;
  const auto combates = H::CombatesDeSaga(tramo, true);
  for (const auto& [rival, esc] : combates) {
    if (y > kMy1 - 70) break;
    Texto(dl, a, (rx0 + rx1) * 0.5f, y, D::kSmall * 0.85f,
          (rival >= 0 ? M::Nombre(rival) : std::string("?")) + "  -  " + dbz3::escenarios::Nombre(esc), false, true,
          rx1 - rx0 - 40);
    y += 28;
  }
  if (const int m = H::MaestroQueEntrena(tramo, true); m >= 0 && y <= kMy1 - 40)
    Texto(dl, a, (rx0 + rx1) * 0.5f, y + 6, D::kSmall * 0.85f, std::string(T::T("Maestro: ", "Master: ")) + M::Nombre(m),
          false, false, rx1 - rx0 - 40);
  if (!g_mapa_aviso.empty())
    Texto(dl, a, (kMx0 + kMx1) * 0.5f, kMy1 + 40, D::kSmall, g_mapa_aviso, true, false, kMx1 - kMx0);
  S::HelpLine(dl, a.At(600, 868), 38 * a.s,
              {{"A", T::T("Empezar", "Start")}, {"B", T::T("Atrás", "Back")}});
  return Accion::kNada;
}

// ---------------------------------------------------------------------------------------------------------------------
// Select Master (H4)
// ---------------------------------------------------------------------------------------------------------------------
namespace {
int g_mcur = 0;
bool g_mretos = false;   // X: retos del maestro en vez de sus datos (dbz3_heroe_retos)
std::string g_maviso;
std::string Pct(int v) { return (v > 0 ? "+" : "") + Num(v) + "%"; }
}  // namespace

void AbrirMaestros() {
  g_mcur = std::max(0, H::MaestroActual());
  g_maviso.clear();
  const int act = H::MaestroActual();
  REXLOG_INFO("dbz3 heroe: Select Master abierto (maestro actual {}, entrenamiento {}%)", act,
              act >= 0 ? H::Maestro(act).entreno : 0);
}

Accion Maestros(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  constexpr int n = H::kMaestros;
  if (p & (kUp | kDown)) g_maviso.clear();
  if (p & kUp) g_mcur = (g_mcur + n - 1) % n;
  if (p & kDown) g_mcur = (g_mcur + 1) % n;
  if (p & kX) g_mretos = !g_mretos;
  if (p & kB) {
    REXLOG_INFO("dbz3 heroe: Select Master: atras");
    return Accion::kVolver;
  }
  if (p & kA) {
    if (H::ElegirMaestro(g_mcur)) {
      return Accion::kConfirmar;
    }
    if (const H::InfoMaestro im = H::Maestro(g_mcur); !im.desbloqueado) g_maviso = H::BloqueoMaestro(g_mcur);
    else if (REXCVAR_GET(dbz3_heroe_motivo_maestro) && im.desbloqueado)
      g_maviso = H::MotivoMaestro(g_mcur);
    else g_maviso = T::T("No se pudo cambiar de maestro.", "The master could not be changed.");
  }
  const int act = H::MaestroActual();
  if (REXCVAR_GET(dbz3_heroe_ui_nueva)) {   // HEROE-V04: maqueta 05 (heroe_v2_maestros.inl); misma entrada, arriba
    DibujarMaestrosV2(dl, a, t, g_mcur, act, g_maviso, g_mretos);
    return Accion::kNada;
  }
  FondoSinAnfitrion(dl, a, "hub/heroe_fondo_maestros");
  S::BannerBeta(dl, a, T::T("Elige maestro", "Select Master"));
  // lista de maestros con su retrato (izquierda)
  constexpr float lx0 = 40, lx1 = 470, ly0 = 172, paso = 76;
  constexpr int vis = 6;
  const int ini = std::clamp(g_mcur - 2, 0, std::max(0, n - vis));
  const float ly1 = ly0 + 2 * D::kPad + paso * vis;
  Marco(dl, a, lx0, ly0, lx1, ly1, 235);
  for (int i = ini; i < std::min(n, ini + vis); ++i) {
    const H::InfoMaestro m = H::Maestro(i);
    const float y = ly0 + D::kPad + paso * (i - ini + 0.5f);
    const bool sel = i == g_mcur;
    if (const S::Pic pm = S::Img("hub/heroe_panel_maestro")) {   // pack Dragon HUB (opcional): placa 1983x793, caja util (28,41)-(1951,706)
      const float y0 = y - paso * 0.5f + 3, y1p = y + paso * 0.5f - 3;
      const ImU32 tin = sel ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 150);
      const float k = (y1p - y0) / 665.0f, cap = 300 * k;   // escala por el alto; tapas izquierda y derecha, centro estirado
      const float x0 = lx0 + 4, x1 = lx1 - 4;
      S::DrawPic(dl, pm, a.At(x0, y0), a.At(x0 + cap, y1p), ImVec4(28, 41, 328, 706), tin);
      S::DrawPic(dl, pm, a.At(x0 + cap, y0), a.At(x1 - cap, y1p), ImVec4(328, 41, 1651, 706), tin);
      S::DrawPic(dl, pm, a.At(x1 - cap, y0), a.At(x1, y1p), ImVec4(1651, 41, 1951, 706), tin);
    } else if (sel) D::Stripe(dl, a, lx0, y - paso * 0.5f + 3, lx1, y + paso * 0.5f - 3, t);
    Cara(dl, a, m.id, lx0 + 78, y, 60, !m.desbloqueado ? 60 : sel ? 255 : 190);   // s9: bloqueado, en sombra
    Texto(dl, a, lx0 + 230, y - 12, D::kRow, m.desbloqueado ? M::Nombre(m.id) : std::string("???"), sel, !sel, 190);
    // barra fina de entrenamiento bajo el nombre
    const float bx0 = lx0 + 140, bx1 = lx0 + 320, by = y + 20;
    dl->AddRectFilled(a.At(bx0, by - 5), a.At(bx1, by + 5), IM_COL32(0, 0, 0, 160), 3 * a.s);
    dl->AddRectFilled(a.At(bx0, by - 5), a.At(bx0 + (bx1 - bx0) * m.entreno / 100.0f, by + 5),
                      m.entrenado ? IM_COL32(255, 200, 40, 255) : IM_COL32(60, 200, 255, 255), 3 * a.s);
    Texto(dl, a, lx1 - 70, y + (i == act ? 10 : 0), D::kSmall, Num(m.entreno) + "%", sel, !sel, 80);
    if (i == act) Texto(dl, a, lx1 - 70, y - 22, 16, T::T("ACTUAL", "CURRENT"), true, false, 90);
  }
  // panel MASTER SKILL (derecha)
  const H::InfoMaestro m = H::Maestro(g_mcur);
  constexpr float px0 = 500, px1 = 1130, py0 = 172, py1 = 700;
  Marco(dl, a, px0, py0, px1, py1, 235);
  Texto(dl, a, (px0 + px1) * 0.5f, py0 + 44, D::kHead, T::T("HABILIDAD DEL MAESTRO", "MASTER SKILL"), true, false, px1 - px0 - 80);
  Cara(dl, a, m.id, px0 + 110, py0 + 140, 120, m.desbloqueado ? 255 : 60);   // s9: bloqueado, sin desvelarlo
  Texto(dl, a, px0 + 380, py0 + 104, D::kHead, m.desbloqueado ? M::Nombre(m.id) : std::string("???"), true, false, 380);
  Texto(dl, a, px0 + 380, py0 + 146, D::kSmall,
        std::string(T::T("Entrenamiento completado: ", "Training Completion: ")) + Num(m.entreno) + "%", false, false, 400);
  {   // barra grande de entrenamiento con la marca del 60 %
    const float bx0 = px0 + 200, bx1 = px1 - 50, by = py0 + 186;
    dl->AddRectFilled(a.At(bx0, by - 9), a.At(bx1, by + 9), IM_COL32(0, 0, 0, 180), 4 * a.s);
    dl->AddRectFilled(a.At(bx0, by - 9), a.At(bx0 + (bx1 - bx0) * m.entreno / 100.0f, by + 9),
                      m.entrenado ? IM_COL32(255, 200, 40, 255) : IM_COL32(60, 200, 255, 255), 4 * a.s);
    const float x60 = bx0 + (bx1 - bx0) * H::EntrenoMinimo() / 100.0f;
    dl->AddLine(a.At(x60, by - 14), a.At(x60, by + 14), IM_COL32(255, 80, 60, 255), 3 * a.s);
    dl->AddRect(a.At(bx0, by - 9), a.At(bx1, by + 9), IM_COL32(255, 190, 70, 255), 4 * a.s, 0, 1.5f * a.s);
  }
  const std::vector<H::InfoReto> retos = H::Retos(g_mcur);
  const bool ver_retos = g_mretos && !retos.empty();
  for (size_t i = 0; ver_retos && i < retos.size(); ++i) {   // en el hueco de Modificadores / Tecnicas
    const H::InfoReto& r = retos[i];
    const float yr = py0 + 236 + 56 * float(i);
    Texto(dl, a, (px0 + px1) * 0.5f, yr, D::kSmall, r.texto, r.n >= r.veces, false, px1 - px0 - 60);
    Texto(dl, a, (px0 + px1) * 0.5f, yr + 24, D::kSmall * 0.85f, r.premio + "   " + Num(r.n) + " / " + Num(r.veces), r.n >= r.veces,
          r.n < r.veces, px1 - px0 - 60);
  }
  if (!ver_retos) {
  // modificadores (los de heroe.cpp kEstilos: los aplica heroe::Reglas)
  std::vector<std::pair<std::string, bool>> mods;   // texto, positivo
  if (m.vida) mods.push_back({std::string(T::T("Vida ", "Health ")) + (m.vida > 0 ? "+" : "") + Num(m.vida), m.vida > 0});
  if (m.dano != 100) mods.push_back({std::string(T::T("Ataque ", "Attack ")) + Pct(m.dano - 100), m.dano > 100});
  if (m.recibido != 100)
    mods.push_back({std::string(T::T("Daño recibido ", "Damage taken ")) + Pct(m.recibido - 100), m.recibido < 100});
  if (m.ki < 0) mods.push_back({T::T("El ki se recarga solo", "Ki recharges by itself"), true});
  float y = py0 + 236;
  Texto(dl, a, (px0 + px1) * 0.5f, y, D::kRow, T::T("Modificadores", "Modifiers"), true, false, px1 - px0 - 80);
  y += 38;
  for (const auto& [s, bueno] : mods) {
    Texto(dl, a, (px0 + px1) * 0.5f, y, D::kSmall, s, bueno, !bueno, px1 - px0 - 80);
    y += 32;
  }
  // tecnicas y capsula que desbloquea
  y += 10;
  Texto(dl, a, (px0 + px1) * 0.5f, y, D::kRow, T::T("Técnicas", "Techniques"), true, false, px1 - px0 - 80);
  y += 36;
  Texto(dl, a, (px0 + px1) * 0.5f, y, D::kSmall, m.tecnicas, false, false, px1 - px0 - 80);
  y += 40;
  if (const S::Pic cap = S::Img("capsulas")) {   // botella de capsula de la Skill Shop (data del juego)
    const float h = 50 * a.s, w = h * 31 / 83;
    const ImVec2 c = a.At(px0 + 90, y);
    S::DrawPic(dl, cap, ImVec2(c.x - w * 0.5f, c.y - h * 0.5f), ImVec2(c.x + w * 0.5f, c.y + h * 0.5f),
               ImVec4(3, 7, 34, 90), m.entrenado ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 90));
  }
  Texto(dl, a, (px0 + px1) * 0.5f + 40, y, D::kSmall,
        H::CapsulaMaestro(g_mcur),
        m.entrenado, !m.entrenado, px1 - px0 - 200);
  }
  // En la vista clasica tambien se ve el dato aunque el maestro ya este abierto.
  Marco(dl, a, px0, py1 + 16, px1, py1 + 78, 200);
  std::string entrena;
  for (int s = 0; s < std::min(H::SagasTotal(), H::kSagasJugables); ++s)
    if (H::MaestroQueEntrena(s) == m.id)
      entrena += std::string(entrena.empty() ? "" : ", ") + H::NombreSaga(s);
  Texto(dl, a, (px0 + px1) * 0.5f, py1 + 31, D::kSmall * 0.85f,
        entrena.empty() ? std::string(T::T("Dragon Universe: sin saga asignada", "Dragon Universe: no assigned saga"))
                        : std::string(T::T("Dragon Universe: ", "Dragon Universe: ")) + entrena,
        false, false, px1 - px0 - 70);
  // el proximo premio o el aviso
  const bool puede = H::PuedeCambiarA(g_mcur);
  if (!m.desbloqueado && g_maviso.empty()) g_maviso = H::BloqueoMaestro(g_mcur);   // s9: maestro aun no desbloqueado
  if (REXCVAR_GET(dbz3_heroe_motivo_maestro) && !puede && m.desbloqueado && g_maviso.empty())
    g_maviso = H::MotivoMaestro(g_mcur);
  std::string regla = g_maviso.empty()
                          ? H::ProximoPremioMaestro(g_mcur)
                          : g_maviso;
  Texto(dl, a, (px0 + px1) * 0.5f, py1 + 60, D::kSmall * 0.85f, regla, !puede && !g_maviso.empty(), false, px1 - px0 - 70);
  // capsulas desbloqueadas de la ficha (cac.toml tecnicas[])
  {
    const C::Heroe& h = C::Slot(C::SlotActivo());
    std::string s = T::T("Desbloqueadas: ", "Unlocked: ");
    int k = 0;
    for (int i = 0; i < n; ++i) {
      const H::InfoMaestro x = H::Maestro(i);
      if (!x.entrenado || !x.capsula) continue;
      s += std::string(k++ ? ", " : "") + x.capsula_n;
    }
    if (!k) s += T::T("ninguna", "none");
    (void)h;
    Marco(dl, a, lx0, ly1 + 16, lx1, ly1 + 74, 200);
    Texto(dl, a, (lx0 + lx1) * 0.5f, ly1 + 45, D::kSmall, s, false, false, lx1 - lx0 - 60);
  }
  std::vector<std::pair<const char*, const char*>> ayuda =
              {{"A", puede              ? T::T("Elegir maestro", "Choose master")
                     : !m.desbloqueado ? T::T("Bloqueado", "Locked")
                                       : T::T("Falta afinidad", "Affinity required")},
               {"B", T::T("Atrás", "Back")}};
  if (!retos.empty()) ayuda.insert(ayuda.begin() + 1, {"X", EtiquetaX(g_mretos)});
  S::HelpLine(dl, a.At(600, 868), 38 * a.s, ayuda);
  return Accion::kNada;
}

// ---------------------------------------------------------------------------------------------------------------------
// Habitacion y Evolucion por raza (rediseno del Modo Heroe; dbz3_heroe_habitacion / dbz3_heroe_evolucion, apagados de serie).
// Entrada y cursor aqui; lo que abre cada entrada lo hace rpg.cpp (kHeroeHabitacion / kHeroeEvolucion) y vuelve.
// ---------------------------------------------------------------------------------------------------------------------
#include "heroe_v2_coleccion.inl"   // HEROE-REC: Coleccion (dbz3_heroe_recompensas); tras CabeceraCarta/AsegurarCartas

bool HabitacionActiva() { return REXCVAR_GET(dbz3_heroe_habitacion); }

void AbrirHabitacion(bool reentrada) {
  if (!reentrada) PrecalentarVistas();
  if (!reentrada) { g_hab_cur = 0; g_hab_receta = -1; }
  g_hab_nuevos = 0;
  if (REXCVAR_GET(dbz3_heroe_premios_visibles) && H::RecompensasActivas()) {
    for (const auto& premio : H::Premios())
      if (premio.nuevo && PestanaPremio(premio.tipo) >= 0) ++g_hab_nuevos;
    REXLOG_INFO("dbz3 heroe: Habitacion: {} premios sin ver", g_hab_nuevos);
  }
  g_hab_aviso.clear();
  PedirVista(H::Cuerpo(), H::Traje());
  REXLOG_INFO("dbz3 heroe: Habitacion abierta (cuerpo {}, traje {}, fila {})", H::Cuerpo(), H::Traje() + 1, g_hab_cur + 1);
  REXLOG_INFO("dbz3 heroe: Habitacion abierta: casa {}", H::CasaActual() == H::CasaHabitacion::kKame ? "kame" : "capsule");
}

Hab Habitacion(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  const double ahora = dbz3::RelojT(ImGui::GetTime());
  static double antes = 0;
  const float dt = float(std::clamp(ahora - antes, 0.0, 0.1));
  antes = ahora;
  // En esta pantalla LB/RB pertenecen al selector de casa; LB no cambia ademas la animacion.
  ControlesVistaV2(a, uint16_t(p & ~(kLb | kRb)), dt, ahora);   // RS / LT-RT / raton: girar al heroe
  if (p & (kUp | kDown)) g_hab_aviso.clear();
  const int fila = g_hab_cur;
  g_hab_cur = std::min(g_hab_cur, NumFilasHab() - 1);   // HEROE-REC: la 6.a fila solo existe con el ajuste
  if (p & kUp) g_hab_cur = (g_hab_cur + NumFilasHab() - 1) % NumFilasHab();
  if (p & kDown) g_hab_cur = (g_hab_cur + 1) % NumFilasHab();
  if (g_hab_cur != fila) REXLOG_INFO("dbz3 heroe: Habitacion: fila {} de {}", g_hab_cur + 1, NumFilasHab());
  Hab r = Hab::kNada;
  if (bool(p & kLb) != bool(p & kRb) || PulsarCasaHabitacion(a)) {
    H::CambiarCasa();
    dbz3::heroe_creador_3d::SalirSala();
    g_hab_aviso.clear();
    // Guardar antes de atender otra accion simultanea (confirmar o volver) en el siguiente cuadro.
    DibujarHabitacionV2(dl, a, t, p, ahora);
    return Hab::kCambio;
  }
  if (const int d = ((p & kRight) ? 1 : 0) - ((p & kLeft) ? 1 : 0)) {
    if (g_hab_cur == 0) {  // CAC-10 vía A: nativos seguidos de los huecos llenos
      const int n = std::max(1, H::NumTrajes());
      const int total = n + C::kMaxRecetas;
      int k = g_hab_receta >= 0 ? n + g_hab_receta : std::clamp(H::Traje(), 0, n - 1);
      do { k = (k + d + total) % total; } while (k >= n && !H::RecetaLlena(k - n));
      g_hab_receta = k < n ? -1 : k - n;
      g_hab_aviso.clear();
      if (k < n && k != H::Traje()) {
        H::PonerTraje(k);
        PedirVista(H::Cuerpo(), H::Traje());
        r = Hab::kCambio;
      }
    } else if (g_hab_cur == 2) {   // Maestros: el siguiente que se pueda elegir (regla del 60 %)
      const int n = H::kMaestros, act = std::max(0, H::MaestroActual());
      for (int k = 1; k < n; ++k) {
        const int j = ((act + d * k) % n + n) % n;
        if (H::Maestro(j).desbloqueado && H::PuedeCambiarA(j) && H::ElegirMaestro(j)) {
          REXLOG_INFO("dbz3 heroe: Habitacion: maestro {}", j);
          r = Hab::kCambio;
          break;
        }
      }
    }
  }
  if (p & kB) {
    REXLOG_INFO("dbz3 heroe: Habitacion: volver");
    return Hab::kVolver;
  }
  if (p & kA) {
    if (g_hab_cur == 0 && g_hab_receta >= 0) {
      if (H::RecetaLlena(g_hab_receta) && !FichaXv2NoDisponible(Ficha().recetas[g_hab_receta].ficha) && H::RecetaAplicar(g_hab_receta)) {
        g_hab_receta = -1;
        PedirVista(H::Cuerpo(), H::Traje());
        PedirCombate();
        return Hab::kCambio;
      }
      g_hab_aviso = T::T("No se puede aplicar este traje.", "This costume cannot be applied.");
      DibujarHabitacionV2(dl, a, t, p, ahora);
      return r;
    }
    static const Hab kDest[kHabFilas] = {Hab::kAspecto, Hab::kEvolucion, Hab::kMaestros, Hab::kTecnicas, Hab::kFicha, Hab::kColeccion};
    if (g_hab_cur == 1 && !H::EvolucionActiva())
      g_hab_aviso = T::T("Evolución está apagada (Ajustes, beta).", "Evolution is off (Settings, beta).");
    else {
      REXLOG_INFO("dbz3 heroe: Habitacion: entra en la fila {}", g_hab_cur + 1);
      g_tecnicas_habitacion = kDest[g_hab_cur] == Hab::kTecnicas && REXCVAR_GET(dbz3_heroe_tecnicas_directas);
      return kDest[g_hab_cur];
    }
  }
  DibujarHabitacionV2(dl, a, t, p, ahora);
  return r;
}

void AbrirTecnicas() {   // la fila Tecnicas de la Habitacion, sin pasar por ella
  g_hab_cur = 3;
  g_tecnicas_habitacion = REXCVAR_GET(dbz3_heroe_tecnicas_directas);
  AbrirMovesets();
}

void AbrirEvolucion() {
  g_evo_raza = H::RazaEvolucion();
  g_evo_cur = -1;   // se coloca en el nodo actual al primer dibujo
  PedirVista(H::Cuerpo(), H::Traje());
  // R23 CAC: la ficha entera en el registro (guion heroe_cac_razas.py: pestana = raza de la ficha)
  REXLOG_INFO("dbz3 heroe: Evolucion abierta (raza {}, {} formas) ficha raza {} cuerpo {} traje {} id propio {}", g_evo_raza,
              H::FormasDeRaza(g_evo_raza).size(), H::RazaHeroe(), H::Cuerpo(), H::Traje() + 1, H::IdPropio());
  for (const H::InfoForma& f : H::FormasDeRaza(g_evo_raza))
    REXLOG_INFO("dbz3 heroe: Evolucion: forma {} estado {} capsula {} combate {}", f.id, f.estado, f.capsula, f.combate);
}

Accion Evolucion(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  if (p & kB) {
    REXLOG_INFO("dbz3 heroe: Evolucion: atras");
    return Accion::kVolver;
  }
  if (p & (kLb | kRb)) {
    g_evo_raza = (g_evo_raza + ((p & kRb) ? 1 : kRazasEvo - 1)) % kRazasEvo;
    g_evo_cur = -1;
    REXLOG_INFO("dbz3 heroe: Evolucion: raza {} ({} formas)", g_evo_raza, H::FormasDeRaza(g_evo_raza).size());
  }
  {
    const std::vector<H::InfoForma> fs = H::FormasDeRaza(g_evo_raza);
    const std::vector<NodoEvo> n = DisponerEvo(fs, g_evo_raza);
    g_evo_cur = AjustarEvo(n, g_evo_cur);
    const float dx = ((p & kRight) ? 1.0f : 0.0f) - ((p & kLeft) ? 1.0f : 0.0f), dy = ((p & kDown) ? 1.0f : 0.0f) - ((p & kUp) ? 1.0f : 0.0f);
    if (dx != 0.0f || dy != 0.0f) {
      if (const int j = VecinoEvo(n, g_evo_cur, dx, dy); j >= 0) {
        g_evo_cur = j;
        REXLOG_INFO("dbz3 heroe: Evolucion: nodo {} ({}, estado {}, combate {})", j, j ? fs[size_t(j - 1)].id : std::string("base"),
                    j ? fs[size_t(j - 1)].estado : 0, j ? fs[size_t(j - 1)].combate : 1);
      }
    }
    if (p & kA)
      REXLOG_INFO("dbz3 heroe: Evolucion: ver forma {} ({})", g_evo_cur, g_evo_cur ? fs[size_t(g_evo_cur - 1)].id : std::string("base"));
  }
  DibujarEvolucionV2(dl, a, t);
  return Accion::kNada;
}

// R23 HER-07: vista previa de Tecnicas = fotograma del propio juego. Al pulsar "Probar" se apunta la carta; cuando el jugador la
// lanza en el Entrenamiento (modos.cpp: gasto de ki de golpe del lado 1) se guarda la ventana 0,7 s despues, recortada a la imagen
// 16:9 del juego y reducida a 640x360, en ingame_ui/heroe_tecnicas/vista_<cap>.png. Nada se embarca: se hace en el PC del jugador.
namespace {
std::mutex g_vista_mu;
int g_vista_cap = 0;
const char* g_vista_clave = nullptr;  // en el catálogo inmutable de la sesión
}
void VistaTecnicaPedir(int cap, const char* clave) {
  std::lock_guard<std::mutex> lk(g_vista_mu);
  g_vista_cap = cap;
  g_vista_clave = clave;
}
void VistaTecnicaLanzada() {
#if defined(_WIN32)
  int cap;
  const char* clave;
  {
    std::lock_guard<std::mutex> lk(g_vista_mu);
    cap = g_vista_cap;
    if (cap <= 0) return;
    clave = g_vista_clave;
    g_vista_cap = 0;
    g_vista_clave = nullptr;
  }
  std::thread([cap, nombre = ArchivoVistaTv(cap, clave)] {
    std::this_thread::sleep_for(std::chrono::milliseconds(700));
    struct Busca {
      DWORD pid;
      HWND h;
      long area;
    } b{GetCurrentProcessId(), nullptr, 0};
    EnumWindows(
        [](HWND h, LPARAM l) -> BOOL {   // la ventana visible mas grande de este proceso = la del juego
          auto* b = reinterpret_cast<Busca*>(l);
          DWORD pid = 0;
          GetWindowThreadProcessId(h, &pid);
          RECT r{};
          if (pid == b->pid && IsWindowVisible(h) && GetClientRect(h, &r) && long(r.right) * r.bottom > b->area) b->h = h, b->area = long(r.right) * r.bottom;
          return TRUE;
        },
        reinterpret_cast<LPARAM>(&b));
    RECT rc{};
    if (!b.h || !GetClientRect(b.h, &rc) || rc.right <= 64 || rc.bottom <= 36) return;
    const int w = rc.right, h = rc.bottom;
    int cw = w, ch = w * 9 / 16;   // la imagen 16:9 centrada (sin franjas)
    if (ch > h) ch = h, cw = h * 16 / 9;
    constexpr int ow = 640, oh = 360;
    HDC pant = GetDC(nullptr), m1 = CreateCompatibleDC(pant), m2 = CreateCompatibleDC(pant);
    HBITMAP b1 = CreateCompatibleBitmap(pant, w, h), b2 = CreateCompatibleBitmap(pant, ow, oh);
    HGDIOBJ v1 = SelectObject(m1, b1), v2_ = SelectObject(m2, b2);
    bool ok = PrintWindow(b.h, m1, 0x3 /*PW_CLIENTONLY | PW_RENDERFULLCONTENT*/) != 0;
    SetStretchBltMode(m2, HALFTONE);
    // como la maqueta 14: la parte izquierda y baja (donde esta el jugador en el Entrenamiento), sin el marcador, 16:9
    const int sx = (w - cw) / 2, sy = (h - ch) / 2 + ch * 2 / 5, sw = cw * 55 / 100, sh = sw * 9 / 16;   // y 40-95 %: sin el marcador
    ok = ok && StretchBlt(m2, 0, 0, ow, oh, m1, sx, sy, sw, sh, SRCCOPY);
    BITMAPINFOHEADER bi{};
    bi.biSize = sizeof bi, bi.biWidth = ow, bi.biHeight = -oh, bi.biPlanes = 1, bi.biBitCount = 24, bi.biCompression = BI_RGB;
    std::vector<uint8_t> px(size_t(ow * 3) * oh);
    SelectObject(m2, v2_);
    ok = ok && GetDIBits(m2, b2, 0, oh, px.data(), reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS) == oh;
    SelectObject(m1, v1), DeleteObject(b1), DeleteObject(b2), DeleteDC(m1), DeleteDC(m2), ReleaseDC(nullptr, pant);
    std::error_code ec;
    const fs::path dir = Juego() / "ingame_ui" / "heroe_tecnicas";
    fs::create_directories(dir, ec);
    const fs::path f = dir / nombre;
    if (ok) {   // PNG sin comprimir (bloques "stored" de deflate): el lector del juego (DecodeImageRGBA) lee PNG
      std::vector<uint8_t> raw;   // filas con su byte de filtro 0, RGB (GDI da BGR)
      raw.reserve(size_t(oh) * (ow * 3 + 1));
      for (int y = 0; y < oh; ++y) {
        raw.push_back(0);
        const uint8_t* r = px.data() + size_t(y) * ow * 3;
        for (int x = 0; x < ow; ++x) raw.insert(raw.end(), {r[x * 3 + 2], r[x * 3 + 1], r[x * 3]});
      }
      auto crc = [](const uint8_t* d, size_t n, uint32_t c = 0xFFFFFFFFu) {
        for (size_t i = 0; i < n; ++i) {
          c ^= d[i];
          for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
        }
        return c;
      };
      auto be = [](std::vector<uint8_t>& v, uint32_t x) { v.insert(v.end(), {uint8_t(x >> 24), uint8_t(x >> 16), uint8_t(x >> 8), uint8_t(x)}); };
      std::vector<uint8_t> z = {0x78, 0x01};
      uint32_t a1 = 1, a2 = 0;
      for (size_t i = 0; i < raw.size(); i += 65535) {
        const size_t n = std::min<size_t>(65535, raw.size() - i);
        z.insert(z.end(), {uint8_t(i + n == raw.size()), uint8_t(n), uint8_t(n >> 8), uint8_t(~n), uint8_t(~n >> 8)});
        z.insert(z.end(), raw.begin() + i, raw.begin() + i + n);
      }
      for (uint8_t c : raw) a1 = (a1 + c) % 65521, a2 = (a2 + a1) % 65521;
      be(z, (a2 << 16) | a1);
      std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
      auto trozo = [&](const char* tipo, const std::vector<uint8_t>& d) {
        be(png, uint32_t(d.size()));
        const size_t ini = png.size();
        png.insert(png.end(), tipo, tipo + 4);
        png.insert(png.end(), d.begin(), d.end());
        be(png, crc(png.data() + ini, png.size() - ini) ^ 0xFFFFFFFFu);
      };
      std::vector<uint8_t> ihdr;
      be(ihdr, ow), be(ihdr, oh);
      ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});
      trozo("IHDR", ihdr), trozo("IDAT", z), trozo("IEND", {});
      std::ofstream o(f, std::ios::binary | std::ios::trunc);
      o.write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));
      ok = bool(o);
    }
    REXLOG_INFO("dbz3 heroe: tecnicas v2: vista previa de la capsula {} {} ({})", cap, ok ? "guardada" : "NO guardada", f.string());
  }).detach();
#endif
}

bool CorrerPython(const std::filesystem::path& script, const std::wstring& opciones,
                  const std::filesystem::path& registro, bool (*pendiente)()) {
  RegistroMontaje turno;
  if (pendiente) {
    if (registro.empty() || !turno.Abrir(registro, std::chrono::minutes(20))) {
      REXLOG_WARN("dbz3: no se pudo reservar el registro del montaje");
      return false;
    }
    if (!pendiente()) {
      REXLOG_INFO("dbz3: montaje completado por la sesión anterior");
      return true;
    }
  }
  for (const std::wstring& py : InterpretesVista()) {
    DWORD code = 1;
    if (Lanzar(py + L" -X utf8 \"" + script.wstring() + L"\" " + opciones, &code, 1200000, registro,
               pendiente ? &turno : nullptr) && code == 0) return true;
  }
  return false;
}

}  // namespace dbz3::heroe_ui

#include "radio.inl"   // comparte únicamente el visor, su exportador y sus ayudantes de dibujo
