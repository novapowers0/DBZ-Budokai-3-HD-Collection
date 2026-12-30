// Se incluye tras inicio.inl. Estas opciones pertenecen al lanzador, nunca a una partida.
namespace hero_options {
using inicio::Texto;
constexpr const char* kScreens = "dbz3_cac100_pantallas";
constexpr const char* kParts = "dbz3_cac_modular20";
constexpr const char* kNimba = "dbz3_cac_nimba21";
constexpr const char* kPartner = "dbz3_heroe_acompanante";
constexpr const char* kNative = "dbz3_heroe_acompanante_nativo";   // no hace nada sin kPartner
constexpr const char* kStory = "dbz3_historia_companero";   // campañas oficiales y de mod: 0, 1 o 2

constexpr const char* kForma = "dbz3_mapa_transformacion";   // vuelo transformado en el mapa: 0-4

bool Owns(std::string_view key) {
  return key == kScreens || key == kParts || key == kNimba || key == kPartner || key == kNative || key == kStory || key == kForma;
}

int Reset() {
  int changes = 0;
  for (const char* key : {kScreens, kParts, kNimba, kPartner, kNative, kStory, kForma}) {
    if (!rex::cvar::HasNonDefaultValue(key)) continue;
    rex::cvar::ResetToDefault(key);
    ++changes;
  }
  return changes;
}

bool HasFile(const std::filesystem::path& path) {
  std::error_code ec;
  return std::filesystem::is_regular_file(path, ec) && std::filesystem::file_size(path, ec) > 0 && !ec;
}

bool CatalogReady(const std::filesystem::path& root) {
  const auto kit = root / "mod center hd";
  if (!HasFile(kit / "cac/modular20.py") || !HasFile(kit / "nimba_editor21.py") ||
      !HasFile(kit / "nimba_curvas21.json") || !HasFile(root / "res/heroe/mod20/nimba/combate21.gz")) return false;
  for (int body : {0, 10, 11, 27, 29, 34, 35, 38})
    if (!dbz3::cac::mod20::Cargar(root, body, Sha256File)) return false;
  return true;
}

bool RoutesReady(const std::filesystem::path& root) {
  if (!HasFile(root / "mod center hd/heroe_sagas_a_du.py")) return false;
  auto path = dbz3::settings::UserDataRoot() / "heroe/sagas.toml";
  if (!HasFile(path)) path = root / "res/heroe/sagas.toml";
  std::ifstream input(path, std::ios::binary);
  if (!input) return false;
  try {
    const auto doc = toml::parse(input);
    if (const auto* routes = doc["saga"].as_array()) {
      for (const auto& node : *routes) {
        if (!node.is_table()) continue;
        const auto& route = *node.as_table();
        const auto role = route["acompanante"].value_or(std::string());
        if ((role == "apoyo" || role == "maestro") && route["planeta"].value_or(1) == 0 &&
            route["relevo"].value_or(-1) < 0 && route["combate"].is_array()) return true;
      }
    }
  } catch (const toml::parse_error&) {}
  return false;
}

struct Resources {
  bool creator = false, partner = false;
};

Resources Check() {
  const auto root = dbz3::ModsRoot().parent_path();
  const auto data = dbz3::HostDataRoot();
  if (root.empty() || data.empty() || !HasFile(data / "us/data_cmn.afs") ||
      !HasFile(root / "mod center hd/roster_build.py") || !HasFile(root / "mod center hd/cac/vista_heroe.py")) return {};
  return {CatalogReady(root), RoutesReady(root)};
}

void DrawHeroOptions(bool us, bool in_game, bool refresh) {
  // Validar al entrar y al activar, sin leer los bancos cada fotograma.
  static Resources files;
  static bool previous_us = false;
  if (us && (refresh || !previous_us)) files = Check();
  previous_us = us;
  ui::SectionTitle(Texto("Modo Héroe (beta)", "Hero Mode (beta)", "Mode Héros (bêta)", "Heldenmodus (Beta)",
                         "Modalità Eroe (beta)", "Modo Herói (beta)", "ヒーローモード（ベータ版）"));
  if (in_game || !us)
    ui::Hint(Texto("Configura estas opciones antes de jugar con la versión US.", "Set these options before playing the US version.",
                   "Règle ces options avant de lancer la version US.", "Vor dem Start der US-Version einstellen.",
                   "Configura prima di avviare la versione USA.", "Configure antes de iniciar a versão dos EUA.",
                   "米国版の起動前に設定してください。"));

  bool creator = rex::cvar::Query<bool>(kScreens) && rex::cvar::Query<bool>(kParts);
  const bool editor = rex::cvar::Query<bool>("dbz3_heroe_ui_nueva");
  // El catálogo de piezas viene en el kit. Los modelos del taller son opcionales.
  if (creator || files.creator) {
  ImGui::BeginDisabled(in_game || (!creator && !(us && editor && files.creator)));
  if (ImGui::Checkbox(Texto("Creador por piezas", "Build with parts", "Création par pièces", "Baukasten",
                            "Creazione a pezzi", "Criação por peças", "パーツで作成"), &creator)) {
    if (creator) files = Check();
    if (!creator || files.creator) {
      rex::cvar::SetFlagByName(kScreens, creator ? "true" : "false");
      rex::cvar::SetFlagByName(kParts, creator ? "true" : "false");
      // Conservar el perfil de Nimba que el jugador ya había elegido.
      dbz3::settings::SaveUserSettings();
    }
  }
  ImGui::EndDisabled();
  ui::Hint(Texto("En Aspecto, elige Modelo con el primer traje. Incluye Nimba. No necesitas XV2.",
                 "In Appearance, choose Model with the first outfit. Includes Nimba. No XV2 needed.",
                 "Dans Apparence, choisis Modèle avec la première tenue. Nimba incluse. XV2 facultatif.",
                 "Unter Aussehen mit dem ersten Outfit Modell wählen. Mit Nimba. XV2 ist optional.",
                 "In Aspetto scegli Modello con il primo abito. Nimba inclusa. XV2 facoltativo.",
                 "Em Aparência, escolha Modelo com a primeira roupa. Inclui Nimba. Dispensa XV2.",
                 "最初の衣装で外見の「モデル」を選択。ニンバも使えます。XV2 は不要です。"));
  if (us && (!files.creator || !editor))
    ui::Hint(Texto("Se necesitan el editor nuevo y el kit de Héroe completo.", "Requires the new editor and the full Hero kit.",
                   "Requiert le nouvel éditeur et le kit Héros complet.", "Neuer Editor und vollständiges Heldenpaket nötig.",
                   "Servono il nuovo editor e il kit Eroe completo.", "Requer o novo editor e o kit completo do Herói.",
                   "新しいエディターとヒーロー用キット一式が必要です。"));
  }

  bool partner = rex::cvar::Query<bool>(kPartner);
  const bool routes = rex::cvar::Query<bool>("dbz3_heroe_rutas");
  ImGui::BeginDisabled(in_game || (!partner && !(us && routes && files.partner)));
  if (ImGui::Checkbox(Texto("Acompañante de ruta", "Route companion", "Compagnon de route", "Wegbegleiter",
                            "Compagno di viaggio", "Companheiro de rota", "ルートの仲間"), &partner)) {
    if (partner) files = Check();
    if (!partner || files.partner) {
      rex::cvar::SetFlagByName(kPartner, partner ? "true" : "false");
      if (!partner) rex::cvar::SetFlagByName(kNative, "false");   // sin acompañante no tendría efecto
      dbz3::settings::SaveUserSettings();
    }
  }
  ImGui::EndDisabled();
  ui::Hint(Texto("Uno o dos aliados te ayudan en ciertos combates de la Tierra en Universo Dragón.",
                 "One or two allies join you in some battles on Earth in Dragon Universe.",
                 "Un ou deux alliés t’aident dans certains combats sur Terre dans Univers Dragon.",
                 "Ein oder zwei Verbündete helfen dir in manchen Kämpfen auf der Erde im Dragon Universe.",
                 "Uno o due alleati ti aiutano in alcune lotte sulla Terra in Universo del Drago.",
                 "Um ou dois aliados ajudam em algumas lutas na Terra no Universo Dragon.",
                 "ドラゴンユニバースで地球の一部の戦闘に仲間が一人か二人加わります。"));
  if (us && (!files.partner || !routes))
    ui::Hint(Texto("Se necesitan las rutas de Héroe con aliados.", "Requires Hero routes with allies.",
                   "Nécessite des routes avec alliés.", "Erfordert Heldenrouten mit Verbündeten.",
                   "Servono percorsi con alleati.", "Requer rotas com aliados.", "仲間のいるルートが必要です。"));

  // La figura nativa depende del acompañante: encenderla enciende los dos.
  partner = rex::cvar::Query<bool>(kPartner);
  bool native = rex::cvar::Query<bool>(kNative);
  ImGui::BeginDisabled(in_game || (!native && !partner && !(us && routes && files.partner)));
  if (ImGui::Checkbox(Texto("Acompañante en 3D del juego (beta)", "In-game 3D companion (beta)",
                            "Compagnon en 3D du jeu (bêta)", "Begleiter als 3D-Figur des Spiels (Beta)",
                            "Compagno in 3D del gioco (beta)", "Companheiro em 3D do jogo (beta)",
                            "ゲーム内3Dの仲間（ベータ版）"), &native)) {
    if (native && !partner) files = Check();
    if (!native || partner || files.partner) {
      rex::cvar::SetFlagByName(kNative, native ? "true" : "false");
      if (native) rex::cvar::SetFlagByName(kPartner, "true");
      dbz3::settings::SaveUserSettings();
    }
  }
  ImGui::EndDisabled();
  if (rex::cvar::Query<bool>(kNative) && !rex::cvar::Query<bool>(kPartner))   // ajustes editados a mano
    ui::Hint(Texto("No tiene efecto: activa también Acompañante de ruta.", "No effect: turn on Route companion too.",
                   "Sans effet : active aussi Compagnon de route.", "Ohne Wirkung: auch Wegbegleiter einschalten.",
                   "Nessun effetto: attiva anche Compagno di viaggio.", "Sem efeito: ative também Companheiro de rota.",
                   "効果がありません。「ルートの仲間」も有効にしてください。"));
  else
    ui::Hint(Texto("En el mapa vuela con la misma luz y contorno que tu héroe. Activa también Acompañante de ruta.",
                   "Flies on the map with the same light and outline as your hero. Also turns on Route companion.",
                   "Vole sur la carte avec la même lumière et le même contour que ton héros. Active aussi Compagnon de route.",
                   "Fliegt auf der Karte mit Licht und Kontur deines Helden. Schaltet auch Wegbegleiter ein.",
                   "Vola sulla mappa con la stessa luce e lo stesso contorno del tuo eroe. Attiva anche Compagno di viaggio.",
                   "Voa no mapa com a mesma luz e contorno do seu herói. Também ativa Companheiro de rota.",
                   "マップ上でヒーローと同じ光と輪郭で飛びます。「ルートの仲間」も有効になります。"));
  const int story = std::clamp(rex::cvar::Query<int32_t>(kStory), 0, 2);
  const char* modes[] = {
      Texto("No", "Off", "Non", "Aus", "No", "Não", "なし"),
      Texto("Solo vuela contigo", "Only flies with you", "Vole avec toi seulement", "Fliegt nur mit",
            "Vola soltanto con te", "Apenas voa com você", "一緒に飛ぶだけ"),
      Texto("También combate (Tag Team, beta)", "Also fights (Tag Team, beta)", "Combat aussi (Tag Team, bêta)",
            "Kämpft auch (Tag Team, Beta)", "Combatte anche (Tag Team, beta)", "Também luta (Tag Team, beta)",
            "戦闘にも参加（タッグチーム、ベータ版）")};
  int choice = story;
  ImGui::BeginDisabled(in_game || (!story && !us));
  if (ImGui::Combo(Texto("Compañero en la historia (beta)", "Story companion (beta)", "Compagnon d’histoire (bêta)",
                         "Story-Begleiter (Beta)", "Compagno nella storia (beta)",
                         "Parceiro na história (beta)", "物語の仲間（beta）"), &choice, modes, 3)) {
    rex::cvar::SetFlagByName(kStory, choice == 2 ? "2" : choice == 1 ? "1" : "0");
    dbz3::settings::SaveUserSettings();
  }
  ImGui::EndDisabled();
  ui::Hint(Texto("Universo Dragón: te acompaña quien estaba contigo en ese momento de la historia. En algunos combates sois tres. En los demás tramos vas solo.",
                 "Dragon Universe: whoever was with you at that point of the story comes along. Some battles let you bring two. Otherwise you go alone.",
                 "Univers Dragon : celui qui était avec toi à ce moment de l’histoire t’accompagne. Certains combats se jouent à trois. Sinon, tu pars seul.",
                 "Dragon Universe: Dich begleitet, wer an dieser Stelle der Geschichte dabei war. Manche Kämpfe bestreitet ihr zu dritt. Sonst fliegst du allein.",
                 "Universo del Drago: ti accompagna chi era con te in quel punto della storia. In alcune lotte siete in tre. Altrimenti vai da solo.",
                 "Universo Dragon: quem estava com você naquele momento da história o acompanha. Em algumas lutas vão três. Senão, vai sozinho.",
                 "ドラゴンユニバース：物語のその場面で一緒にいた仲間が同行します。三人で戦う場面もあります。それ以外は一人です。"));
  ImGui::Spacing();
  const char* formas[] = {
      Texto("Normal", "Normal", "Normale", "Normal", "Normale", "Normal", "通常"),
      Texto("Primera transformación", "First transformation", "Première transformation", "Erste Verwandlung",
            "Prima trasformazione", "Primeira transformação", "1段階目の変身"),
      Texto("Segunda transformación", "Second transformation", "Deuxième transformation", "Zweite Verwandlung",
            "Seconda trasformazione", "Segunda transformação", "2段階目の変身"),
      Texto("Tercera transformación", "Third transformation", "Troisième transformation", "Dritte Verwandlung",
            "Terza trasformazione", "Terceira transformação", "3段階目の変身"),
      Texto("La más alta", "Highest", "La plus puissante", "Höchste", "La più alta", "A mais alta", "最終段階")};
  int forma = std::clamp(rex::cvar::Query<int32_t>(kForma), 0, 4);
  if (ImGui::Combo(Texto("Forma en el mapa", "Map form", "Forme sur la carte", "Form auf der Karte",
                         "Forma sulla mappa", "Forma no mapa", "マップでの姿"), &forma, formas, 5)) {
    rex::cvar::SetFlagByName(kForma, std::to_string(forma));
    dbz3::settings::SaveUserSettings();
  }
  ui::Hint(Texto("Universo Dragón: vuela transformado por el mapa. Los combates y la partida no cambian. Si tu personaje tiene menos transformaciones, usa la última.",
                 "Dragon Universe: fly around the map transformed. Battles and your save do not change. If your fighter has fewer transformations, the last one is used.",
                 "Univers Dragon : vole transformé sur la carte. Les combats et la sauvegarde ne changent pas. Si ton personnage a moins de transformations, la dernière est utilisée.",
                 "Dragon Universe: Fliege verwandelt über die Karte. Kämpfe und Spielstand bleiben gleich. Hat deine Figur weniger Verwandlungen, gilt die letzte.",
                 "Universo del Drago: vola trasformato sulla mappa. Lotte e salvataggio non cambiano. Se il personaggio ha meno trasformazioni, si usa l’ultima.",
                 "Universo Dragon: voe transformado pelo mapa. As lutas e o save não mudam. Se o personagem tiver menos transformações, usa a última.",
                 "ドラゴンユニバース：変身した姿でマップを飛びます。戦闘とセーブデータは変わりません。変身の数が少ない場合は最後の姿になります。"));
  ImGui::Spacing();
}
}  // namespace hero_options
