// dbz3 - Launcher UI localization.

#pragma once

#include <cstdint>
#include <string>

namespace dbz3::i18n {

// Sets the launcher UI language to follow the game's selected text language
// (dbz3_language, Xbox XGetLanguage id: 1=EN, 3=DE, 4=FR, 5=ES, 6=IT;
// anything else, e.g. 2=Japanese, falls back to English).
// Cheap; call once per launcher frame (the Language combo is hot-swappable).
void SetLanguage(int32_t xbox_language_id);

// Returns `es` when the launcher UI language is Spanish, the German/French/
// Italian translation when one of those is selected (table lookup keyed by the
// exact Spanish runtime string), and `en` otherwise. Every user-facing launcher
// string goes through this so the whole UI switches with the "Language"
// selector instead of being a hardcoded mix ("spanglish").
// format_arg(1): the returned string IS the Spanish format string (i18n::T
// substitutes nothing), so callers may pass extra printf args and the compiler
// checks them against the format specifiers without -Wformat-security noise.
[[gnu::format_arg(1)]] const char* T(const char* es, const char* en);

// UI language as "es", "it", "de", "fr", "pt", "ja" or "en" (for data that carries its own texts).
const char* LangCode();

// Portugues / japones: la traduccion del texto ingles `en` (ingame_ui/i18n_modos.toml), o nullptr si no la hay o el
// idioma es otro. Para las tablas propias de 5 idiomas (es, en, fr, de, it), que no tienen columna pt/ja.
const char* Otro(const char* en);

// Nombre de una tecnica (clave: el ingles) en el idioma del juego; si no esta en la tabla, el mismo texto.
const char* Tecnica(const char* en);

// Todos los textos japoneses de las tablas de i18n.cpp seguidos: LoadFonts solo hornea las letras que se usan.
std::string TextosJa();

}  // namespace dbz3::i18n