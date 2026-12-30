// dbz3 - Model swap pipeline integration (project-side, no SDK changes).
//
// Wraps the validated Python swap script (mod center hd/swap_b3.py) so the
// launcher can scan the B3 character catalog and run model swaps (B3 HD ->
// B3 HD) from the UI. Python is invoked asynchronously; output is captured.

#pragma once

#include <atomic>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "i18n.h"

namespace dbz3::launcher {

// --- X2: version de los mods frente al runtime --------------------------------
// Deteccion en SOLO LECTURA: no borra ni modifica ningun archivo del jugador.
// Marca los mods cuyo manifiesto/.dbz3_version declara otra version del juego,
// los que piden una version minima mas nueva o los de un formato de manifiesto
// posterior al que entiende este runtime.
namespace mod_version {

inline constexpr int kManifestFormatSupported = 1;

enum class Compatibility {
  kUndeclared,             // sin version declarada (mod antiguo): no se avisa
  kCompatible,
  kOtherVersion,           // .dbz3_version / dbz3_version de otra version
  kRequiresNewerRuntime,   // min_version / dbz3_min_version / requires_version > runtime
  kUnsupportedManifest,    // mod_format / manifest_version > kManifestFormatSupported
};

struct Warning {
  std::string mod;
  std::string made_for;
  std::string required;
  std::string format;
  std::string runtime;
  Compatibility kind = Compatibility::kUndeclared;
  bool enabled = true;
};

inline std::string Trim(std::string s) {
  size_t b = 0;
  while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
  size_t e = s.size();
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
  return s.substr(b, e - b);
}

inline std::string Utf8Name(const std::filesystem::path& p) {
  const std::u8string u = p.generic_u8string();
  return std::string(reinterpret_cast<const char*>(u.data()), u.size());
}

inline std::filesystem::path PathFromUtf8(const std::string& s) {
  return std::filesystem::path(std::u8string(s.begin(), s.end()));
}

inline bool ParseRuntimeVersion(std::string_view s, int out[4]) {
  for (int i = 0; i < 4; ++i) out[i] = 0;
  if (s.empty()) return false;
  size_t pos = 0;
  int part = 0;
  while (pos < s.size() && part < 4) {
    if (s[pos] < '0' || s[pos] > '9') return false;
    int v = 0;
    size_t digits = 0;
    while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') {
      if (++digits > 6) return false;
      v = v * 10 + (s[pos] - '0');
      ++pos;
    }
    out[part++] = v;
    if (pos >= s.size()) break;
    if (s[pos] == '.') {
      ++pos;
      if (pos >= s.size()) return false;
      continue;
    }
    break;   // sufijo tipo "-EX": se ignora tras los numeros
  }
  return part > 0;
}

// Compara major.minor.patch (el 4.o numero de repack no cuenta), como el
// launcher con las DLL. Devuelve -1/0/1; 0 si alguna version no es valida.
inline int CompareRuntimeVersion(std::string_view a, std::string_view b) {
  int va[4], vb[4];
  if (!ParseRuntimeVersion(a, va) || !ParseRuntimeVersion(b, vb)) return 0;
  for (int i = 0; i < 3; ++i) {
    if (va[i] != vb[i]) return va[i] < vb[i] ? -1 : 1;
  }
  return 0;
}

inline bool ParseSmallInt(const std::string& v, int& out) {
  const std::string t = Trim(v);
  if (t.empty() || t.size() > 6) return false;
  int n = 0;
  for (char c : t) {
    if (c < '0' || c > '9') return false;
    n = n * 10 + (c - '0');
  }
  out = n;
  return true;
}

inline std::vector<Warning> ScanVersionWarnings(const std::filesystem::path& mods_root,
                                                const std::string& runtime_version) {
  std::vector<Warning> out;
  int rt[4];
  if (!ParseRuntimeVersion(runtime_version, rt)) return out;
  std::error_code ec;
  if (!std::filesystem::is_directory(mods_root, ec)) return out;
  for (std::filesystem::directory_iterator it(mods_root, std::filesystem::directory_options::skip_permission_denied, ec), end;
       !ec && it != end; it.increment(ec)) {
    if (!it->is_directory(ec)) continue;
    const std::string raw = Utf8Name(it->path().filename());
    if (raw.empty() || raw[0] == '.' || raw[0] == '_') continue;
    const std::string suffix = ".disabled";
    const bool suffix_disabled = raw.size() > suffix.size() &&
                                 raw.compare(raw.size() - suffix.size(), suffix.size(), suffix) == 0;
    const std::string name = suffix_disabled ? raw.substr(0, raw.size() - suffix.size()) : raw;
    if (suffix_disabled && std::filesystem::exists(mods_root / PathFromUtf8(name), ec)) continue;
    const std::filesystem::path dir = it->path();
    std::string made_for, min_ver, fmt_ver;
    {
      std::ifstream in(dir / "manifest.txt", std::ios::binary);
      std::string line;
      while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = Trim(line.substr(0, eq));
        const std::string value = Trim(line.substr(eq + 1));
        if (key == "dbz3_version") made_for = value;
        else if (key == "min_version" || key == "dbz3_min_version" || key == "requires_version") min_ver = value;
        else if (key == "mod_format" || key == "manifest_version") fmt_ver = value;
      }
    }
    {
      std::ifstream ver(dir / ".dbz3_version", std::ios::binary);
      std::string line;
      if (ver && std::getline(ver, line)) made_for = Trim(line);
    }
    Warning w;
    w.mod = name;
    w.runtime = runtime_version;
    w.enabled = !suffix_disabled && !std::filesystem::exists(dir / ".disabled", ec);
    if (!fmt_ver.empty()) {
      int f = 0;
      if (ParseSmallInt(fmt_ver, f) && f > kManifestFormatSupported) {
        w.kind = Compatibility::kUnsupportedManifest;
        w.format = fmt_ver;
        w.made_for = made_for;
        out.push_back(std::move(w));
        continue;
      }
    }
    if (!min_ver.empty() && CompareRuntimeVersion(min_ver, runtime_version) > 0) {
      w.kind = Compatibility::kRequiresNewerRuntime;
      w.required = min_ver;
      w.made_for = made_for;
      out.push_back(std::move(w));
      continue;
    }
    if (!made_for.empty()) {
      w.made_for = made_for;
      int mv[4];
      if (!ParseRuntimeVersion(made_for, mv) || CompareRuntimeVersion(made_for, runtime_version) != 0) {
        w.kind = Compatibility::kOtherVersion;
        out.push_back(std::move(w));
      }
    }
  }
  return out;
}

// Texto legible en el idioma activo (7 idiomas via i18n::T).
inline std::string WarningText(const Warning& w) {
  char buf[640];
  switch (w.kind) {
    case Compatibility::kRequiresNewerRuntime:
      std::snprintf(buf, sizeof(buf),
                    i18n::T("Este mod pide la version %s o mas nueva y este juego es la %s.",
                            "This mod requires version %s or newer and this game is %s."),
                    w.required.c_str(), w.runtime.c_str());
      return buf;
    case Compatibility::kUnsupportedManifest:
      std::snprintf(buf, sizeof(buf),
                    i18n::T("Este mod usa un manifiesto mas nuevo (%s) y este juego no lo admite.",
                            "This mod uses a newer manifest (%s) and this game does not support it."),
                    w.format.c_str());
      return buf;
    case Compatibility::kOtherVersion:
      std::snprintf(buf, sizeof(buf),
                    i18n::T("Este mod se hizo con la version %s y este juego es la %s.",
                            "This mod was made for version %s and this game is %s."),
                    w.made_for.c_str(), w.runtime.c_str());
      return buf;
    default:
      return {};
  }
}

inline std::string SummaryText(const std::vector<Warning>& warnings) {
  int count = 0;
  for (const auto& w : warnings)
    if (w.kind != Compatibility::kUndeclared && w.kind != Compatibility::kCompatible) ++count;
  if (count == 0) return {};
  char buf[640];
  std::snprintf(buf, sizeof(buf),
                i18n::T("Aviso: hay mods de otra version (%d) que pueden ser incompatibles con este juego. "
                        "Desactivalos si algo falla; no se ha borrado nada.",
                        "Warning: some mods are from another version (%d) and may not work with this game. "
                        "Disable them if something fails; nothing has been deleted."),
                count);
  return buf;
}

}  // namespace mod_version

// Escanea los mods instalados (ModsRoot) frente a la version actual del juego.
// Solo lectura; no borra ni toca archivos.
std::vector<mod_version::Warning> InstalledModVersionWarnings();

// One character entry from the B3 catalog (catalog_b3.cat).
struct B3Char {
  int bin = 0;        // AFS entry (bin) of the model
  std::string label;  // e.g. "XGTN_BODY"
  std::string name;   // friendly name, e.g. "Goten"
  std::string variant;  // outfit/transformation ("" for main)
  bool playable = true;
  std::string note;

  std::string DisplayName() const {
    if (variant.empty()) return name;
    return name + " (" + variant + ")";
  }
};

// Ejecuta un guion con el Python del juego y espera (llamar desde un hilo propio): cada linea de su salida va a
// `linea`. `cancelar` = true lo corta; si el launcher se cierra, tambien. Devuelve su codigo, o -1. Solo Windows.
int EjecutarGuion(const std::filesystem::path& script, const std::vector<std::string>& args,
                  const std::function<void(const std::string&)>& linea, const std::atomic<bool>* cancelar);

class ModPipeline {
 public:
  // Reads the cached B3 catalog from disk. Returns false if missing.
  bool LoadCatalog();

  const std::vector<B3Char>& B3() const { return b3_; }
  bool CatalogLoaded() const { return loaded_; }

  // Asynchronous operation. Poll IsRunning() to know when done; read the
  // output via Output().
  void SwapB3ToB3(const B3Char& src, const B3Char& dst);

  // Texture mod pipeline (texture_b3.py): extract a character's textures as
  // editable PNGs into mods/<mod>/textures/, then rebuild the mod from the
  // edited PNGs. Both are asynchronous.
  void ExtractTextures(const B3Char& src, const std::string& mod_name,
                       const std::string& dir = "");
  void BuildTextures(const std::string& mod_name, int dest_slot = -1,
                     const std::string& dir = "");
  // "Texturas faciles": convierte las capturas del juego (DDS + index.jsonl) a PNG con el
  // nombre que reconoce un pack (<hash>_<WxH>_<formato>.png), por tamano, solo las nuevas.
  void ConvertTextureCaptures(const std::string& dump_dir, const std::string& out_dir);

  // New characters (mod center hd/roster_build.py): creates a source mod
  // (mods/<mod>/personaje.toml + models + face images) and builds the combined
  // generated mod "_roster" (IDs, appended data_cmn entries, select icons/names/
  // portraits, select framing) that the runtime reads. Both are asynchronous.
  struct NewCharacter {
    std::string mod;           // folder name under mods/
    std::string name;          // select name banner
    int donor = 21;            // character ID whose moveset/techniques it uses
    int after = -1;            // character ID after which its wheel cell goes (-1 = donor)
    int forms_per_costume = 1;
    int slot = -1;             // requested free ID (22-26, 31); -1 = first free
    std::vector<std::string> models;  // one per costume (x forms): PS2 #AMB, HD #AMB or LZX
    // Select images are rendered from the model by default; optional own art:
    std::string face;          // face art for the wheel icon (official ring/background added)
    std::string portrait;      // art for the P1/P2 portraits
  };
  void CreateCharacter(const NewCharacter& c);
  // Regenerates the select previews of a source mod (roster_build.py vista), with
  // extra args (adjustments, --guardar to persist them, --solo icono|retrato).
  void PreviewCharacter(const std::string& mod, const std::vector<std::string>& extra);
  void BuildRoster(bool force = false);
  // Escenarios nuevos desde los juegos de PS2 del jugador (campos de IW y escenarios de B1/B2): los que falten o
  // cuya ISO cambio, en mods/ (mod center hd/campos_iw.py auto). Se genera en su equipo: nada del juego viaja.
  // force = boton "Reparar escenarios": los rehace todos (los actuales van a mods/_respaldo_escenarios).
  void BuildStages(bool force = false);
  // Resultado del ultimo paso de escenarios (visible en la pestana Mods). `created` = escenarios completos en
  // mods/; `failed` = tareas que fallaron en la ultima pasada y `reason` = primer motivo (sin prefijo).
  struct StageReport {
    int created = 0;
    int failed = 0;
    bool ran = false;          // hay un resultado (de esta sesion o del registro guardado)
    bool up_to_date = false;   // la ultima pasada dijo "al dia"
    std::string reason;
  };
  StageReport StagesReport();
  // Registro de la ultima pasada (mods/_escenarios_ps2.txt): sobrevive al reinicio del launcher.
  static std::filesystem::path StagesRegistryPath();
  // Capsules (skills) of a source mod: roster_build.py capsulas (--anadir NOMBRE TIPO
  // [FORMA] | --quitar N | --renombrar N NOMBRE | --subir N); edits personaje.toml.
  void EditCapsules(const std::string& mod, const std::vector<std::string>& extra);
  // Character importer (mod center hd/importar.py). Queries print TAB lines in
  // Output(): "fuentes" -> "fuente	ID	NAME	STATE	PATH	NOTE", "lista ID" ->
  // "personaje	KEY	NAME	DONOR	NOTE". ImportCharacter creates the source mod.
  void ImporterQuery(const std::vector<std::string>& args);
  // nova_recetas.py (lista / construir): mods de Nova's Mods hechos con las ISO del jugador. Antes de JUGAR, en mods/.
  void NovaRecetas(const std::vector<std::string>& args);
  struct ImportRequest {
    std::string source;  // b1, b2, b3, iw...
    std::string key;     // character key from "lista"
    std::string mod;     // folder under mods/
    std::string name;    // select name banner
    int donor = -1;      // -1 = the importer's suggestion
    std::string preset;  // presets_importar.toml (original | solo_modelos)
    std::vector<std::string> options;  // --opcion clave=valor
  };
  void ImportCharacter(const ImportRequest& r);
  // Pack de Infinite World (Nova's Mods): crea con importar.py "oficial" las recetas de `install` (con la copia de
  // IW del jugador: no se reparte nada del juego) y aparta a mods_respaldo/ las de `remove` (activas o desactivadas;
  // nunca se borra). Con un trabajo en curso no hace nada.
  void RunOfficialPorts(const std::vector<std::string>& install, const std::vector<std::string>& remove);
  // Musica de Tenkaichi 3 (Nova's Mods): crea mods/t3_musica con t3_audio.py desde la ISO de T3 del jugador (no se
  // reparte nada del juego) o la aparta a mods_respaldo/. Con un trabajo en curso no hace nada.
  void RunDlcB1(const std::filesystem::path& iso, bool install);
  static bool DlcB1Available();
  static bool DlcB1HasSources();
  void RunT3Music(bool install);
  static bool T3MusicInstalled();
  // Tag Team: equipo de 2-4 personajes de B3 (roster_build.py equipo -> mods/equipo_*).
  void CreateTeam(const std::vector<int>& members, const std::string& name);
  void ClearOutput();
  // The modding kit (mod center hd/ with the importer) is next to the game.
  // roster_build.py presente (kit de modding instalado).
  static bool RosterToolAvailable();
  static bool StagesToolAvailable();
  static bool ToolsInstalled();
  static bool Xv2PrepareAvailable();
  void PrepareXv2(const std::string& cpk);   // catalogo local; no activa el interruptor
  // Abre el Kit (mod center hd/modkit_gui.py) en un proceso aparte, sin esperarlo: Python se busca en un hilo
  // suelto y la interfaz no se para. ModKitState() dice como fue el ultimo intento.
  enum class KitLaunch { kIdle, kOpening, kOpened, kNoKit, kNoPython, kFailed };
  static void LaunchModKit(const char* lang);
  static KitLaunch ModKitState();
  static bool ModKitAlive();   // true mientras el Kit lanzado siga abierto (Windows)
  // Blocks until the current async run (if any) finishes.
  void Wait();
  // True if any enabled mod declares a new character (mods/*/personaje.toml).
  static bool HasCharacterSources();
  // dsSAIBAMAN: deja las fuentes `traje.toml` del recolor del Saibaman de B2 (una vez; no duplica
  // trajes del jugador). El modelo se genera al montar el roster desde los datos del juego.
  static bool EnsureSaibamanCostumes();
  static std::filesystem::path ModsDir();

  // Path to the data_cmn.afs to operate on (the model source/destination).
  // Auto-detected by default; the launcher can override it if the user picks
  // a custom location.
  void SetAfsPath(const std::string& path);
  std::string AfsPath() const;

  // -1: pendiente o fallo de infraestructura; 0: proceso terminado correctamente.
  int ExitCode() const { return exit_code_.load(); }
  // A4: estado del ultimo trabajo, sin la ambiguedad de ExitCode()==-1. kRunning se fija antes
  // de lanzar el hilo; al terminar por cualquier camino queda kOk (exit 0) o kFailed.
  enum class JobState { kIdle, kRunning, kOk, kFailed };
  JobState State() const { return state_.load(); }
  // _roster publicado y completo (roster.toml, manifest.txt y build.hash); sin fuentes de
  // personaje activas no hace falta ninguno.
  static bool RosterArtifactsOk();
  bool IsRunning() const { return running_.load(); }
  std::string Output() const;
  // Last "@progreso k/n text" line printed by the running tool (roster_build): 0..1,
  // or -1 if none yet. `what` gets the text (the character being built).
  float Progress(std::string* what = nullptr) const;

  // Monotonic counter bumped each time an async run finishes; the launcher uses
  // it to refresh its cached mod list when a new mod appears on disk.
  int Generation() const { return generation_.load(); }

  // Joins the worker on destruction. A finished-but-unjoined std::thread is
  // still joinable, and destroying a joinable thread calls std::terminate();
  // this prevents a crash when the launcher closes right after a swap/build.
  ~ModPipeline();

 private:
  void RunAsync(const std::filesystem::path& script,
                const std::vector<std::string>& args, const std::string& bootstrap = "",
                bool allow_prebuilt_roster = false);
  void AppendOutput(const std::string& text);
  // G11: aparta a mods_respaldo/ las carpetas de escenario auto-generadas (origen.txt) incompletas, para que
  // campos_iw.py las vuelva a crear en vez de darlas por buenas con el sello viejo.
  int PruneIncompleteStages();
  void SetStagesReport(int created, int failed, const std::string& reason);
  void ParseStagesOutputLocked();
  void WriteStagesRegistryLocked(const StageReport& report);
  void LoadStagesRegistryLocked();
  // us/ folder next to the selected data_cmn.afs ("" = let the script auto-detect).
  std::string UsDir() const;
  std::vector<std::string> SwapArgs(const B3Char& src, const B3Char& dst,
                                    const std::string& mod) const;
  std::vector<std::string> TextureArgs(const B3Char& src,
                                       const std::string& mod,
                                       const std::string& dir) const;
  std::vector<std::string> BuildTextureArgs(const std::string& mod,
                                          int dest_slot,
                                          const std::string& dir) const;

  std::vector<B3Char> b3_;
  bool loaded_ = false;
  std::atomic<int> exit_code_{-1};
  std::atomic<JobState> state_{JobState::kIdle};
  std::atomic<bool> running_{false};
  std::atomic<int> generation_{0};
  mutable std::mutex mutex_;
  std::string output_;
  std::string afs_path_;
  std::thread worker_;
  // G11: solo se interpreta la salida de un trabajo de escenarios (no la del roster/swap).
  bool stages_run_pending_ = false;
  bool last_job_stages_ = false;
  bool stages_parsed_ = false;
  bool stages_report_loaded_ = false;
  std::string stages_parsed_output_;
  StageReport stages_report_;
};

}  // namespace dbz3::launcher
