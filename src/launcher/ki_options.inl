// Se incluye tras kDonors. Barras de ki por personaje (reglas en ../ki_barras.h); solo combates locales sin conexion.
namespace ki_options {
using inicio::Texto;
namespace reglas = dbz3::ki_barras;
constexpr const char* kGeneral = "dbz3_ki_barras";
constexpr const char* kLista = "dbz3_ki_barras_personajes";

struct Personaje {
  std::string clave, nombre;
};

// Fichas fusionadas del juego: se llega a ellas fusionando en combate o eligiendo su casilla.
constexpr struct { int id; const char* nombre; } kFusionados[] = {
    {64, "Gotenks"}, {68, "Gogeta"}, {70, "Gogeta SSJ4"}, {72, "Vegito"}, {76, "Kibito Shin"}};

// Personajes del juego y de los mods activos. La clave es el numero en los del juego y el nombre en los de mods.
std::vector<Personaje> Todos() {
  std::vector<Personaje> r;
  for (const DonorEntry& d : kDonors) r.push_back({std::to_string(d.id), d.Name()});
  for (const auto& f : kFusionados) r.push_back({std::to_string(f.id), f.nombre});
  const size_t del_juego = r.size();
  for (const auto& mod : dbz3::ListMods(false)) {
    if (!mod.enabled) continue;
    std::ifstream in(dbz3::ModsRoot() / mod.name / "roster.toml", std::ios::binary);
    if (!in) continue;
    try {
      const auto doc = toml::parse(in);
      const auto* personajes = doc["personaje"].as_array();
      if (!personajes) continue;
      for (const auto& nodo : *personajes) {
        const auto* t = nodo.as_table();
        if (!t || (*t)["traje_formas"]) continue;   // trajes extra, no personajes
        const std::string nombre = (*t)["nombre"].value_or(std::string());
        const int64_t id = (*t)["id"].value_or(int64_t(-1));
        const int64_t ficha = (*t)["ficha_nativa"].value_or(int64_t(0));   // pelea como esa ficha del juego
        const bool propio = id >= 0 && std::none_of(r.begin(), r.begin() + del_juego,
                                                    [&](const Personaje& p) { return p.clave == std::to_string(id); });
        if (!propio || nombre.empty() || (ficha >= 64 && ficha < 105)) continue;
        int n = 0;
        const bool limpio = nombre.find_first_of(";=/\"\\") == std::string::npos && !reglas::Numero(nombre, n) &&
                            reglas::Recorta(nombre) == nombre;
        const std::string clave = limpio ? nombre : std::to_string(id);
        if (std::none_of(r.begin(), r.end(), [&](const Personaje& p) { return p.clave == clave; }))
          r.push_back({clave, nombre + " (mod)"});
      }
    } catch (const toml::parse_error&) {
    }   // el arranque del juego ya avisa de un roster.toml roto
  }
  return r;
}

int Reset() {
  int cambios = 0;
  for (const char* clave : {kGeneral, kLista}) {
    if (!rex::cvar::HasNonDefaultValue(clave)) continue;
    rex::cvar::ResetToDefault(clave);
    ++cambios;
  }
  return cambios;
}

// Desplegable `minimo`..7; `libre` es la opcion «sin cambiar» y deja el valor en minimo - 1.
bool Combo(const char* id, int& valor, int minimo, const char* libre, const char* rotulo) {
  bool cambia = false;
  const std::string actual = valor < minimo ? libre : std::to_string(valor);
  ImGui::SetNextItemWidth(110.0f);
  if (ImGui::BeginCombo(id, actual.c_str())) {
    if (ImGui::Selectable(libre, valor < minimo)) valor = minimo - 1, cambia = true;
    for (int n = minimo; n <= reglas::kTope; ++n)
      if (ImGui::Selectable(std::to_string(n).c_str(), valor == n)) valor = n, cambia = true;
    ImGui::EndCombo();
  }
  ui::Tip(rotulo);
  return cambia;
}

void Draw(bool refrescar) {
  if (!rex::cvar::GetFlagInfo(kGeneral)) return;   // compilacion solo-EU: sin fusion.cpp no hay barras
  static std::vector<Personaje> todos;
  static std::string idioma;
  if (refrescar || idioma != i18n::LangCode()) {
    todos = Todos();
    idioma = i18n::LangCode();
  }
  ImGui::Spacing();
  ui::SectionTitle(Texto("Barras de ki (beta)", "Ki bars (beta)", "Jauges de ki (bêta)", "Ki-Leisten (Beta)",
                         "Barre di ki (beta)", "Barras de ki (beta)", "気力ゲージ（ベータ版）"));
  ui::Hint(Texto("Máximo de barras en combates locales sin conexión. El juego admite 7 como mucho.",
                 "Maximum bars in local offline fights. The game allows 7 at most.",
                 "Jauges maximales en combat local hors ligne. Le jeu en admet 7 au plus.",
                 "Maximale Leisten in lokalen Offline-Kämpfen. Das Spiel erlaubt höchstens 7.",
                 "Barre massime nelle lotte locali offline. Il gioco ne ammette al massimo 7.",
                 "Máximo de barras em lutas locais offline. O jogo aceita no máximo 7.",
                 "オフラインの対戦で使える最大ゲージ数。上限は7です。"));
  const char* del_juego = Texto("Del juego", "Game default", "Du jeu", "Wie im Spiel", "Del gioco", "Do jogo", "標準");
  const char* general_txt = Texto("General", "Global", "Général", "Allgemein", "Generale", "Geral", "全体");
  const char* maximo = Texto("Barras máximas", "Maximum bars", "Jauges maximales", "Maximale Leisten", "Barre massime",
                             "Barras máximas", "最大ゲージ");
  const char* base_txt = Texto("Ki base: nivel al que tiende la forma", "Base ki: level the form settles at",
                               "Ki de base : niveau où la forme se stabilise", "Basis-Ki: Ruhewert der Form",
                               "Ki base: livello a cui tende la forma", "Ki base: nível para o qual a forma tende",
                               "基本気力（形態ごとに落ち着く値）");

  bool cambia = false;
  int general = rex::cvar::Query<int32_t>(kGeneral);
  std::vector<reglas::Ajuste> lista = reglas::Lee(rex::cvar::Query<std::string>(kLista));

  ImGui::PushID("ki_barras");
  ui::RowLabel(Texto("Todos los personajes", "All characters", "Tous les personnages", "Alle Figuren",
                     "Tutti i personaggi", "Todos os personagens", "全キャラクター"));
  int tope = reglas::Tope(general);
  if (Combo("##general", tope, 1, del_juego, maximo)) general = tope, cambia = true;

  size_t quitar = lista.size();
  for (size_t i = 0; i < lista.size(); ++i) {
    reglas::Ajuste& a = lista[i];
    ImGui::PushID(int(i));
    const auto p = std::find_if(todos.begin(), todos.end(), [&](const Personaje& q) { return q.clave == a.clave; });
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(p != todos.end() ? p->nombre.c_str() : a.clave.c_str());
    cambia |= Combo("##max", a.max, 1, general_txt, maximo);
    ImGui::SameLine();
    cambia |= Combo("##base", a.base, 0, del_juego, base_txt);
    ImGui::SameLine();
    if (ImGui::Button(Texto("Quitar", "Remove", "Retirer", "Entfernen", "Rimuovi", "Remover", "削除"))) quitar = i;
    ImGui::PopID();
  }
  if (quitar < lista.size()) lista.erase(lista.begin() + std::ptrdiff_t(quitar)), cambia = true;

  ImGui::SetNextItemWidth(260.0f);
  if (ImGui::BeginCombo("##anadir", Texto("Añadir personaje…", "Add character…", "Ajouter un personnage…",
                                          "Figur hinzufügen…", "Aggiungi personaggio…", "Adicionar personagem…",
                                          "キャラクターを追加…"))) {
    for (const Personaje& p : todos) {
      if (std::any_of(lista.begin(), lista.end(), [&](const reglas::Ajuste& a) { return a.clave == p.clave; })) continue;
      ImGui::PushID(p.clave.c_str());
      if (ImGui::Selectable(p.nombre.c_str())) lista.push_back({p.clave, 0, -1}), cambia = true;
      ImGui::PopID();
    }
    ImGui::EndCombo();
  }
  ui::Hint(Texto("Con menos barras de las que pide una transformación o fusión, no podrás usarla.",
                 "With fewer bars than a transformation or fusion needs, you cannot use it.",
                 "Avec moins de jauges qu’il n’en faut, la transformation ou la fusion est impossible.",
                 "Mit weniger Leisten als nötig ist die Verwandlung oder Fusion nicht möglich.",
                 "Con meno barre del necessario, la trasformazione o la fusione non si può usare.",
                 "Com menos barras que o necessário, a transformação ou fusão fica indisponível.",
                 "変身や合体に必要な数より少ないと使えません。"));
  if (ImGui::Button(Texto("Restaurar barras por defecto", "Reset ki bars", "Rétablir les jauges",
                          "Leisten zurücksetzen", "Ripristina le barre", "Restaurar as barras", "ゲージ設定を初期化"))) {
    Reset();
    dbz3::settings::SaveUserSettings();
  } else if (cambia) {
    rex::cvar::SetFlagByName(kGeneral, std::to_string(general));
    rex::cvar::SetFlagByName(kLista, reglas::Escribe(lista));
    dbz3::settings::SaveUserSettings();
  }
  ImGui::PopID();
}
}  // namespace ki_options
