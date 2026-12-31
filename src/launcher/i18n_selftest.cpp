// Comprobacion de i18n::T: tildes del espanol y cobertura real de los 7 idiomas
// (es, en, it, de, fr, pt, ja) en kTable, kFullTable y kNovedadesPtJa. No entra en el build del juego.
//   clang++ -std=c++23 -I. -Isrc -isystem rexglue/include -I rexglue-sdk-0.10/thirdparty/tomlplusplus/include \
//     -o i18n_selftest.exe src/launcher/i18n_selftest.cpp && i18n_selftest
#include "i18n.cpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

// Stubs de enlace para compilar este test suelto (i18n.cpp los referencia).
namespace dbz3 {
std::filesystem::path ModsRoot() { return std::filesystem::path("mods_selftest"); }
namespace settings {
int g_ui_lang_selftest = 1;
int32_t UiLanguage() { return g_ui_lang_selftest; }
}  // namespace settings
}  // namespace dbz3

int main() {
  using dbz3::i18n::T;
  dbz3::i18n::SetLanguage(5);
  struct Case { const char* in; const char* want; };
  Case cases[] = {
      {"Reparar instalacion", "Reparar instalación"},
      {"Carpeta extraida", "Carpeta extraída"},
      {"Restablecer todos los ajustes? Se perderan tus teclas y se desactivaran los mods.",
       "¿Restablecer todos los ajustes? Se perderán tus teclas y se desactivarán los mods."},
      {"Si, restablecer", "Sí, restablecer"},
      {"Ya esta en el equipo", "Ya está en el equipo"},
      {"Quitar esta capsula del personaje?", "¿Quitar esta cápsula del personaje?"},
      {"Tu partida se sustituira por esta. Antes se hace una copia. Continuar?",
       "Tu partida se sustituirá por esta. Antes se hace una copia. ¿Continuar?"},
      {"MENU PRINCIPAL", "MENÚ PRINCIPAL"},
      {"Ultima version", "Última versión"},
      {"HD Collection - ReXGlue", "HD Collection - ReXGlue"},
      {"dbz3_region y la region", "dbz3_region y la región"},
      {"%d mod(s) con problemas: pulsa la pestana", "%d mod(s) con problemas: pulsa la pestaña"},
      {"Goku (nino)", "Goku (niño)"},
      {"Selector de transformacion (beta)", "Selector de transformación (beta)"},
      {"SELECT cambia al compañero.", "SELECT cambia al compañero."},
      {"esta partida", "esta partida"},
      {"Deja las opciones de esta lista", "Deja las opciones de esta lista"},
      {"El audio esta silenciado.", "El audio está silenciado."},
      {"estas en modo disco", "estás en modo disco"},
      {"Espanol", "Español"},
      {"Tamano no valido en ", "Tamaño no válido en "},
      {"Actualizacion rechazada: el archivo no coincide con su SHA-256.",
       "Actualización rechazada: el archivo no coincide con su SHA-256."},
  };
  int bad = 0;
  for (const auto& c : cases) {
    const char* got = T(c.in, "en");
    if (std::strcmp(got, c.want) != 0) {
      std::printf("MAL: '%s' -> '%s' (esperado '%s')\n", c.in, got, c.want);
      ++bad;
    }
  }
  // mismo puntero en la segunda llamada (cache) y el texto sin cambios devuelve el original
  const char* plain = "Video";
  assert(T(plain, "Video") == plain);
  assert(T("Reparar instalacion", "x") == T("Reparar instalacion", "y"));
  dbz3::i18n::SetLanguage(6);
  assert(std::strcmp(T("Instalar", "Install"), "Installa") == 0);
  assert(std::strcmp(T("no existe en la tabla", "fallback"), "fallback") == 0);

  // Integridad de las tablas propias: ninguna traduccion vacia en ningun idioma.
  int filas = 0;
  for (const auto& e : dbz3::i18n::kTable) {
    ++filas;
    if (!e.es || !*e.es) { std::printf("kTable sin clave espanola\n"); ++bad; }
    if (e.es && std::strcmp(e.es, "s") == 0) continue;   // sufijo plural neutro (it sin sufijo)
    if (!e.it || !*e.it || !e.de || !*e.de || !e.fr || !*e.fr) {
      std::printf("kTable incompleta: %s\n", e.es ? e.es : "?");
      ++bad;
    }
  }
  for (const auto& e : dbz3::i18n::kFullTable) {
    ++filas;
    if (!e.es || !*e.es || !e.it || !*e.it || !e.de || !*e.de || !e.fr || !*e.fr || !e.pt || !*e.pt ||
        !e.ja || !*e.ja) {
      std::printf("kFullTable incompleta: %s\n", e.es ? e.es : "?");
      ++bad;
    }
  }
  for (const auto& e : dbz3::i18n::kNovedadesPtJa) {
    ++filas;
    if (!e.es || !*e.es || !e.pt || !*e.pt || !e.ja || !*e.ja) {
      std::printf("kNovedadesPtJa incompleta: %s\n", e.es ? e.es : "?");
      ++bad;
    }
  }
  if (filas < 1500) {
    std::printf("tablas i18n demasiado pequenas: %d filas\n", filas);
    ++bad;
  }

  // Muestras de las opciones recientes y de los avisos X2: traducidas en los 7 idiomas.
  struct Sample { const char* es; const char* en; };
  struct Lang { int id; const char* code; };
  const Lang langs[] = {{5, "es"}, {1, "en"}, {6, "it"}, {3, "de"}, {4, "fr"}, {9, "pt"}, {2, "ja"}};
  const Sample samples[] = {
      {"Habitación", "Room"},
      {"Elige personajes", "Select Characters"},
      {"Gohan del Futuro", "Gohan del Futuro"},
      {"Xenoverse 2 · Modo Héroe", "Xenoverse 2 · Modo Héroe"},
      {"Competitivo", "Competitive"},
      {"Filtros", "Filters"},
      {"Rejilla de personajes", "Fighter grid"},
      {"Duelo local", "Local Duel"},
      {"Elegir guerrero", "Choose a warrior"},
      {"Traje del donante", "Donor costume"},
      {"Pulsa G justo antes de tocar el suelo. Haz 3 recuperaciones sin dirección y 3 con dirección en 180 s.",
       "Tap G just before landing. Recover 3 times without a direction and 3 with a direction in 180 s."},
      {"Actualizacion verificada.", "Update verified."},
      {"Actualizacion rechazada: el archivo no coincide con su SHA-256.",
       "Update rejected: the file does not match its SHA-256."},
      {"Actualizacion rechazada: falta el SHA-256 en el manifiesto.",
       "Update rejected: the manifest has no SHA-256."},
      {"Copia de seguridad creada antes de actualizar: ", "Backup created before updating: "},
      {"No se pudo crear la copia de seguridad; no se instala la actualizacion.",
       "Could not create the backup; the update is not installed."},
      {"Partida y mods restaurados desde la copia de seguridad.",
       "Save and mods restored from the backup."},
      {"Aviso: hay mods de otra version (%d) que pueden ser incompatibles con este juego. "
       "Desactivalos si algo falla; no se ha borrado nada.",
       "Warning: some mods are from another version (%d) and may not work with this game. "
       "Disable them if something fails; nothing has been deleted."},
      {"Este mod pide la version %s o mas nueva y este juego es la %s.",
       "This mod requires version %s or newer and this game is %s."},
      {"Este mod usa un manifiesto mas nuevo (%s) y este juego no lo admite.",
       "This mod uses a newer manifest (%s) and this game does not support it."},
      {"Este mod se hizo con la version %s y este juego es la %s.",
       "This mod was made for version %s and this game is %s."},
      {"Mi música", "My music"},
      {"A otra vez: probar el traje. RB para guardar.", "A again: try it on. RB to save."},
      {"/ RB Página", "/ RB Page"},
      {"Técnicas ", "Skills "},
      {"No se han guardado los ajustes. Comprueba el espacio libre, los permisos y si otra aplicación usa el archivo.", "Settings were not saved. Check free space, permissions and whether another app is using the file."},
      {"Guarda la partida antes de salir. Se perderá el progreso sin guardar.", "Save your game before quitting. Unsaved progress will be lost."},
      {"Lista", "List"},
  };
  for (const Lang& l : langs) {
    dbz3::i18n::SetLanguage(l.id);
    if (std::strcmp(dbz3::i18n::LangCode(), l.code) != 0) {
      std::printf("LangCode MAL para %d: %s (esperado %s)\n", l.id, dbz3::i18n::LangCode(), l.code);
      ++bad;
    }
    for (const auto& s : samples) {
      const char* got = T(s.es, s.en);
      if (!got || !*got) {
        std::printf("Hueco i18n [%s]: %s\n", l.code, s.es);
        ++bad;
      } else if (std::strcmp(l.code, "en") == 0 && std::strcmp(got, s.en) != 0) {
        std::printf("Ingles MAL [%s]: %s -> %s\n", l.code, s.es, got);
        ++bad;
      } else if (std::strcmp(l.code, "es") != 0 && std::strcmp(l.code, "en") != 0 &&
                 std::strcmp(got, s.en) == 0) {
        // Algunas traducciones coinciden legitimamente con el ingles; solo se avisa de frases largas.
        if (std::strlen(s.en) > 24 && std::strcmp(s.en, s.es) != 0) {
          std::printf("Sin traducir [%s]: %s -> %s\n", l.code, s.es, got);
          ++bad;
        }
      }
    }
  }

  // Portugues via dbz3_ui_language=9 con dbz3_language=1 (XGetLanguage en ingles).
  dbz3::settings::g_ui_lang_selftest = 9;
  dbz3::i18n::SetLanguage(1);
  if (std::strcmp(dbz3::i18n::LangCode(), "pt") != 0 ||
      std::strcmp(T("Filtros", "Filters"), "Filtros") != 0) {
    std::printf("Portugues MAL: %s / %s\n", dbz3::i18n::LangCode(), T("Filtros", "Filters"));
    ++bad;
  }
  dbz3::settings::g_ui_lang_selftest = 1;
  dbz3::i18n::SetLanguage(1);
  if (std::strcmp(dbz3::i18n::LangCode(), "en") != 0) {
    std::printf("Ingles MAL tras volver: %s\n", dbz3::i18n::LangCode());
    ++bad;
  }

  std::printf(bad ? "%d fallos\n" : "OK\n", bad);
  return bad != 0;
}
