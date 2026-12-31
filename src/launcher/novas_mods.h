// dbz3 - "Nova's Mods": official mods downloaded from the project's private mods
// repository (GitHub contents API, read-only key in <exe>/novas_mods.key).
//
// The repository holds catalogo.toml ([[mod]] id, version, zip, size, tipo,
// nombre_<lang>, descripcion_<lang>, and optional autor, enlaces = ["https://..."],
// partes = [asset ids], sha256 = "<hex>") and the zips. A zip over GitHub's file limits (the HD texture
// pack) is uploaded as release assets in parts that are downloaded and joined in order.
// A download must have a positive size and a matching full-archive SHA-256.
// A download replaces the installed copy, which is moved to <exe>/mods_respaldo first
// (never deleted).

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace dbz3::launcher {

struct NovaMod {
  std::string id;       // folder under mods/
  std::string version;
  std::string zip;      // path inside the repository
  std::string tipo;     // personaje, campana, ...
  std::string name;     // in the launcher language (falls back to English)
  std::string description;
  long long size = 0;
  std::string autor;                  // credit shown on the card (optional)
  std::vector<std::string> enlaces;   // author's https:// pages, clickable on the card
  std::vector<long long> partes;      // release asset ids of a split zip (empty = `zip`)
  std::string sha256;                 // Required SHA-256 of the entire ZIP, including multipart downloads.
  std::vector<std::string> excluye;   // ids that are the same mod in another version (pack HD V1/V2): installing
                                      // this one moves them to mods_respaldo, so only one is active
};

enum class NovaState { kNoKey, kLoading, kReady, kFailed, kInvalidConfig, kUnsupported };

// Verification uses BCrypt and the installer shipped in the Windows package.
#ifdef _WIN32
inline constexpr bool kNovaDownloads = true;
#else
inline constexpr bool kNovaDownloads = false;
#endif

// Fetches the catalog once (background thread). Safe every frame.
void StartNovaCatalog();
void RefreshNovaCatalog();
NovaState GetNovaState();
std::vector<NovaMod> NovaCatalog();

// Installed version of a catalog mod ("" = not installed).
std::string NovaInstalledVersion(const std::string& id);

// Downloads and installs (or updates) one mod on a background thread.
void InstallNovaMod(const NovaMod& mod);
bool NovaBusy(const std::string& id);
// Last result line for the status bar ("" = nothing new).
std::string NovaStatus();

// Videos HD de SSGPrinceVegeta (opening y final): descarga opcional, fuera del zip. Lista en videos_hd.toml en
// dbz3_videos_hd_url (por defecto, el repositorio de Nova's Mods); los ficheros van a <exe>/videos_hd/.
struct VideosHdEstado {
  bool lista = false;        // videos_hd.toml leido
  bool fallo_lista = false;
  bool instalados = false;   // todos los de la lista (o, sin lista, alguno en disco)
  bool hay_nueva = false;    // instalados, pero alguno no mide lo que dice la lista: hay otra version
  bool trabajando = false;
  long long total = 0, hecho = 0;   // bytes de la lista / ya descargados
  long long en_disco = 0;
  std::string mensaje;
};
VideosHdEstado GetVideosHd();
void VideosHdLeerLista();    // una vez; no bloquea
void VideosHdInstalar();     // descarga lo que falte (sigue los trozos), comprueba SHA-256 y coloca
void VideosHdDesinstalar();  // aparta la carpeta a mods_respaldo

// Paquetes aparte (paquetes.inl): personajes de Heroes y Another Road. Un catalogo, un archivo por personaje.
struct Paquete {
  std::string id, nombre, saga, sha256;
  long long asset = 0, size = 0, instalado = 0;   // asset de la release; bytes a bajar / colocados
};
struct PaquetesSaga {
  std::string id, es, en;
};
struct PaquetesCatalogo {
  std::vector<PaquetesSaga> sagas;
  std::vector<Paquete> paquetes;   // "another_road" va aqui, sin saga
};
struct PaquetesEstado {
  NovaState catalogo = NovaState::kLoading;
  bool leyendo = false, trabajando = false, cancelando = false;
  bool another_road = false;   // el trabajo (o el ultimo mensaje) es de esa tarjeta
  bool conversion = false;     // muestra el progreso en Herramientas, no en Personajes
  bool ok = false;
  int k = 0, n = 0;            // paquete actual / cuantos
  long long hecho = 0, total = 0;
  int generacion = 0;          // cambia al instalar o quitar: hay que volver a mirar la carpeta
  std::string paso, mensaje;
  std::string codigo;          // por que fallo: espacio, danado, red, ocupado, disco u otro
  long long pide = 0;          // MB libres que hacen falta (espacio)
};
// ponytail: la compresion de Windows deja los personajes en un 53 % (medido); es una estimacion para el aviso.
inline long long PaqueteEnDisco(const Paquete& p) { return p.id == "another_road" ? p.instalado : p.instalado * 53 / 100; }
void PaquetesLeerCatalogo(bool otra_vez = false);   // no bloquea
std::shared_ptr<const PaquetesCatalogo> PaquetesLista();
PaquetesEstado GetPaquetes();
std::map<std::string, std::string> PaquetesInstalados();   // id -> sha256 del paquete ("" = puesto a mano)
void PaquetesInstalar(const std::vector<std::string>& ids);
void PaquetesInstalarArchivo(const std::string& zip);      // el paquete unico bajado a mano
void PaquetesQuitar(const std::vector<std::string>& ids);
void PaquetesCancelar();
// Recursos de What-If: catálogo de Nova o descargas.toml si la instalación tiene su propio catálogo.
// Si falta algún recurso en el catálogo, no se ofrece una descarga parcial.
std::vector<Paquete> DescargasHistoria(const std::vector<std::string>& ids);
void DescargasHistoriaInstalar(const std::vector<std::string>& ids);   // GetPaquetes cuenta como va
void CompactarRoster();        // comprime mods/_roster en segundo plano (paquetes.py compactar)
bool AnotherRoadInstalado();
bool ConversionInstalada();    // conversores de otros juegos y sus datos (paquete «conversion»)
bool PedirAnotherRoad();       // el modo se elige sin tenerlo: abre el launcher en su tarjeta. true = faltaba
bool TomarPedidoAnotherRoad();
void SetAbrirLauncher(std::function<void()> abrir);

}  // namespace dbz3::launcher
