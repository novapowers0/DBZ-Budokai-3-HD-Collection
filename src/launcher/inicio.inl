// Vista de inicio. Se incluye dentro de dbz3::launcher, después de los controles comunes.
namespace inicio {
constexpr int kInicio = kLauncherTabCount;  // 0..10 siguen siendo las pestañas de siempre.

int Siguiente(int actual, bool atras, bool en_partida) {
  const int total = kLauncherTabCount + (en_partida ? 0 : 1);
  return (actual + (atras ? total - 1 : 1)) % total;
}

bool PuedeJugar(bool datos, bool preparando, bool iso, bool importando, bool ocupado) {
  return datos && !preparando && !iso && !importando && !ocupado;
}

// Textos nuevos locales a esta vista. La selección sigue el idioma de la interfaz, incluido PT.
const char* Texto(const char* es, const char* en, const char* fr, const char* de,
                  const char* it, const char* pt, const char* ja) {
  const std::string_view lang = i18n::LangCode();
  if (lang == "es") return es;
  if (lang == "fr") return fr;
  if (lang == "de") return de;
  if (lang == "it") return it;
  if (lang == "pt") return pt;
  if (lang == "ja") return ja;
  return en;
}

const char* GestionarPartida() {
  return Texto("Gestionar partida",
        "Manage save",
        "Gérer la sauvegarde",
        "Spielstand verwalten",
        "Gestisci salvataggio",
        "Gerenciar partida",
        "セーブデータ管理");
}

float AnchoPartida() {
  const std::string label = std::string(ICON_SAVE "  ") + GestionarPartida();
  return ImGui::CalcTextSize(label.c_str()).x + 2.0f * ImGui::GetStyle().FramePadding.x;
}

float AltoJugar() {
  return std::max(48.0f, ImGui::GetFrameHeight());
}

const char* Volver() {
  return Texto("Inicio", "Back to start", "Accueil", "Startseite", "Inizio", "Início", "ホーム");
}
const char* FaltaCopia() {
  return Texto("Elige tu copia de Budokai 3 HD para jugar.", "Choose your copy of Budokai 3 HD to play.",
               "Choisis ta copie de Budokai 3 HD pour jouer.", "Wähle deine Kopie von Budokai 3 HD zum Spielen.",
               "Scegli la tua copia di Budokai 3 HD per giocare.", "Escolha sua cópia de Budokai 3 HD para jogar.",
               "プレイするには Budokai 3 HD を選んでください。");
}

const char* ElegirCopia() {
  return Texto("Elige la ISO de Xbox 360 o la carpeta que contiene DBZ3.",
               "Choose the Xbox 360 ISO or the folder containing DBZ3.",
               "Choisis l’ISO Xbox 360 ou le dossier contenant DBZ3.",
               "Wähle die Xbox 360-ISO oder den Ordner mit DBZ3.",
               "Scegli la ISO Xbox 360 o la cartella che contiene DBZ3.",
               "Escolha a ISO de Xbox 360 ou a pasta que contém DBZ3.",
               "Xbox 360 の ISO または DBZ3 が入ったフォルダーを選んでください。");
}

void Perfil(bool leido, int activos) {
  ui::SectionTitle(Texto("Perfil de mods", "Mod profile", "Profil de mods", "Mod-Profil",
                         "Profilo mod", "Perfil de mods", "MOD プロフィール"));
  const auto perfil = dbz3::settings::ModProfile();
  const bool temporal = dbz3::VanillaSession();
  const char* nombre = temporal
      ? Texto("Sin mods esta vez", "No mods this time", "Sans mods cette fois", "Diesmal ohne Mods",
              "Senza mod questa volta", "Sem mods desta vez", "今回は MOD なし")
      : (perfil.empty() || perfil == "vanilla")
          ? Texto("Predeterminado", "Default", "Par défaut", "Standard", "Predefinito", "Padrão", "デフォルト")
          : perfil.c_str();
  ImGui::TextWrapped("%s", nombre);
  if (!temporal && leido) {
    ImGui::TextWrapped("%s  %d", Texto("Mods activos", "Active mods", "Mods actifs", "Aktive Mods",
                                     "Mod attive", "Mods ativos", "有効な MOD"), activos);
  }
  if (ImGui::TreeNode(Texto("Partidas y ajustes", "Saves and settings", "Sauvegardes et réglages",
                            "Spielstände und Einstellungen", "Salvataggi e impostazioni",
                            "Jogos salvos e configurações", "セーブデータと設定"))) {
    // Los ajustes suelen estar junto al ejecutable. Consultar la ruta al desplegar evita
    // comprobar los permisos de escritura del directorio en cada fotograma.
    static std::string archivo;
    if (archivo.empty() || ImGui::IsItemToggledOpen())
      archivo = rex::path_to_utf8(dbz3::settings::UserSettingsPath());
    ImGui::TextWrapped("%s", Texto("Carpeta de partidas", "Save folder", "Dossier des sauvegardes",
                                  "Spielstandordner", "Cartella dei salvataggi", "Pasta de jogos salvos",
                                  "セーブデータのフォルダー"));
    ImGui::TextWrapped("%s", rex::path_to_utf8(dbz3::settings::UserDataRoot()).c_str());
    ImGui::TextWrapped("%s", Texto("Archivo de ajustes", "Settings file", "Fichier de réglages",
                                  "Einstellungsdatei", "File delle impostazioni", "Arquivo de configurações",
                                  "設定ファイル"));
    ImGui::TextWrapped("%s", archivo.c_str());
    ImGui::TreePop();
  }
}

void Etiqueta(const char* titulo) {
  ImGui::TextWrapped("%s", titulo);
  ImGui::SetNextItemWidth(-1);
}

void Ajustes(int& destino) {
  namespace s = dbz3::settings;
  ui::SectionTitle(Texto("Ajustes rápidos", "Quick settings", "Réglages rapides", "Schnelleinstellungen",
                         "Impostazioni rapide", "Ajustes rápidos", "クイック設定"));
  int idioma = 0;
  for (int i = 0; i < int(std::size(kLanguageIds)); ++i)
    if (s::UiLanguage() == kLanguageIds[i]) idioma = i;
  Etiqueta(i18n::T("Idioma", "Language"));
  if (ImGui::Combo("##inicio_idioma", &idioma, kLanguageItems, int(std::size(kLanguageItems)))) {
    s::SetLanguage(kLanguageIds[idioma]);
    s::SaveUserSettings();
  }
  if (s::UiLanguage() == 9) ui::Hint("Textos do jogo em inglês.");

  const char* modos[] = {i18n::T("Ventana", "Windowed"), i18n::T("Sin bordes", "Borderless"),
                         i18n::T("Pantalla completa exclusiva", "Exclusive Fullscreen")};
  const auto modo = s::FullscreenMode();
  int pantalla = modo == "exclusive" ? 2 : modo == "borderless" ? 1 : 0;
  Etiqueta(i18n::T("Modo de pantalla", "Fullscreen mode"));
  if (ImGui::Combo("##inicio_pantalla", &pantalla, modos, 3))
    s::SetFullscreenMode(pantalla == 0 ? "windowed" : pantalla == 1 ? "borderless" : "exclusive");

  const char* calidades[] = {i18n::T("Automatico (recomendado)", "Automatic (recommended)"),
                             i18n::T("Rendimiento", "Performance"), i18n::T("Equilibrado", "Balanced"),
                             i18n::T("Calidad", "Quality"), i18n::T("Personalizado", "Custom")};
  constexpr const char* claves[] = {"auto", "performance", "balanced", "quality", "manual"};
  const auto preset = s::QualityPreset();
  int calidad = 0;
  for (int i = 0; i < int(std::size(claves)); ++i)
    if (preset == claves[i]) calidad = i;
  Etiqueta(i18n::T("Calidad de imagen", "Image Quality"));
  if (ImGui::Combo("##inicio_calidad", &calidad, calidades, int(std::size(claves)))) {
    s::SetQualityPreset(claves[calidad]);
    s::ApplyQualityPreset();
    s::SaveUserSettings();
  }

  double volumen = s::MasterVolume() * 100.0;
  Etiqueta(i18n::T("Volumen general", "Master volume"));
  if (SliderD("##inicio_volumen", &volumen, 0.0, 100.0, "%.0f %%")) {
    s::SetMasterVolume(std::clamp(volumen, 0.0, 100.0) / 100.0);
    s::ApplyRuntimeSettingsToSdk(false);
  }
  bool silencio = s::AudioMute();
  if (ImGui::Checkbox(i18n::T("Silenciar todo el audio", "Mute all audio"), &silencio)) {
    s::SetAudioMute(silencio);
    s::ApplyRuntimeSettingsToSdk(false);
  }
  ImGui::Spacing();
  const float alto = ImGui::GetFrameHeight() + 10;
  if (ui::IconButton(ICON_INPUT, i18n::T("Mando o teclado", "Controller or keyboard"), ImVec2(-1, alto)))
    destino = 3;
  ImGui::PushStyleColor(ImGuiCol_Button, ui::kAccentSoft);
  if (ui::IconButton(ICON_VIDEO, Texto("Todos los ajustes", "All settings", "Tous les réglages",
      "Alle Einstellungen", "Tutte le impostazioni", "Todas as configurações", "すべての設定"), ImVec2(-1, alto)))
    destino = 0;
  ImGui::PopStyleColor();
}

void Atajos(bool mando, bool listo, bool mostrar_guardado) {
  if (!listo) {
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(kGold, "%s", FaltaCopia());
    ImGui::PopTextWrapPos();
    return;
  }
  const auto& tipo = dbz3::ingame::style::IconosMando();
  const char* elegir = mando ? (tipo == "playstation" ? "Cross" : tipo == "switch" ? "B" : "A") : "Enter";
  const char* jugar = mando ? (tipo == "playstation" ? "START" : tipo == "switch" ? "+" : "START") : "F5";
  if (mando && tipo == "playstation") {   // la cruz va dibujada, no escrita
    ImGui::Text("↑ ↓  %s     ", i18n::T("Moverse", "Move"));
    ImGui::SameLine(0, 0);
    const float alto = ImGui::GetTextLineHeight();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = dbz3::ingame::style::Glyph(ImGui::GetWindowDrawList(), "A", ImVec2(p.x, p.y + alto * 0.5f), alto * 1.4f);
    ImGui::Dummy(ImVec2(w, alto));
    ImGui::SameLine(0, 6);
    ImGui::Text("%s     %s  %s", i18n::T("Elegir", "Select"), jugar, i18n::T("Jugar", "Play"));
  } else {
    ImGui::TextWrapped("%s  %s     %s  %s     %s  %s", mando ? "↑ ↓" : "Tab", i18n::T("Moverse", "Move"),
                       elegir, i18n::T("Elegir", "Select"), jugar, i18n::T("Jugar", "Play"));
  }
  if (mostrar_guardado) ui::Hint(i18n::T("Los ajustes también se guardan solos al pulsar JUGAR o al cerrar.",
                   "Settings are also saved automatically when you press PLAY or close."));
}
}  // namespace inicio
