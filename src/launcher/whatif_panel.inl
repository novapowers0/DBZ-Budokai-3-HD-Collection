// Historias What-If desde el lanzador: «Anadir historia» o arrastrar el paquete, ver que trae, instalar, apagar y quitar.
// Las reglas del paquete (y la validacion) viven en mod center hd/whatif_paquete.py, el mismo que usa el Kit; aqui solo
// se ensena. Incluido por launcher_state.cpp dentro de dbz3::launcher.

const char* NombreLuchador(int id);   // definido junto a kDonors
static bool CloseKeyPressed();         // y los dos avisos comunes, mas abajo en el mismo archivo
static bool ConfirmModal(const char* id, const char* text, const char* yes);

namespace whatif {

using inicio::Texto;

struct Historia {
  std::string nombre, titulo, jugador, portada;
  std::vector<std::string> falta;
  bool activa = true, instalada = false, montada = false;
};
enum class Paso { kNada, kMirando, kFicha, kInstalando, kAviso };

inline Paso g_paso = Paso::kNada;
inline std::atomic<bool> g_listo{false};   // el hilo de la orden ha terminado
inline std::filesystem::path g_paquete;
inline Historia g_ficha;
inline std::string g_autor, g_descripcion, g_aviso, g_quitar;
inline int g_combates = 0;
inline std::vector<Historia> g_lista;
inline bool g_releer = true;   // la lista se relee en su hilo cuando cambia algo
inline bool g_leyendo = false;
inline std::atomic<bool> g_leida{false};

inline bool Ocupado() { return g_paso == Paso::kInstalando; }   // JUGAR espera: el juego montaria la misma historia a la vez

inline std::filesystem::path Raiz() { return dbz3::ModsRoot().parent_path(); }
inline std::filesystem::path Temporal(const char* n) {
  std::error_code ec;
  const auto d = std::filesystem::temp_directory_path(ec) / "dbz3_whatif";
  std::filesystem::create_directories(d, ec);
  return d / n;
}

// El ZIP trae un whatif_*.toml? Solo lee su indice; lo demas lo mira whatif_paquete.py.
inline bool EsPaquete(const std::filesystem::path& zip) {
  std::ifstream f(zip, std::ios::binary | std::ios::ate);
  if (!f) return false;
  const int64_t largo = int64_t(f.tellg()), cola = std::min<int64_t>(largo, 65557);
  if (cola < 22) return false;
  std::string b(size_t(cola), 0);
  f.seekg(largo - cola);
  f.read(b.data(), cola);
  const size_t fin = b.rfind("PK\x05\x06");
  if (!f || fin == std::string::npos || fin + 22 > b.size()) return false;
  const auto u16 = [](const std::string& s, size_t p) { return uint32_t(uint8_t(s[p])) | uint32_t(uint8_t(s[p + 1])) << 8; };
  const auto u32 = [&](const std::string& s, size_t p) { return u16(s, p) | u16(s, p + 2) << 16; };
  const uint32_t tam = u32(b, fin + 12), ini = u32(b, fin + 16);
  if (tam > (4u << 20) || int64_t(ini) + tam > largo) return false;
  std::string d(tam, 0);
  f.seekg(ini);
  f.read(d.data(), tam);
  for (size_t p = 0; f && p + 46 <= d.size() && d.compare(p, 4, "PK\x01\x02") == 0;) {
    const size_t n = u16(d, p + 28), e = u16(d, p + 30), c = u16(d, p + 32);
    if (p + 46 + n > d.size()) break;
    std::string base = d.substr(p + 46, n);
    base = base.substr(base.find_last_of('/') + 1);
    if (base.rfind("whatif_", 0) == 0 && base.ends_with(".toml")) return true;
    p += 46 + n + e + c;
  }
  return false;
}

// Ejecuta una orden del modulo (en el hilo que llama) y devuelve su resultado; vacio = no hay Python.
inline toml::table Orden(const std::wstring& orden, const std::filesystem::path& salida) {
  std::error_code ec;
  std::filesystem::remove(salida, ec);   // resultado temporal nuestro
  const auto raiz = dbz3::HostDataRoot();
  std::filesystem::create_directories(Raiz() / "logs", ec);
  dbz3::heroe_ui::CorrerPython(Raiz() / "mod center hd" / "whatif_paquete.py",
      L"--mods \"" + dbz3::ModsRoot().wstring() + L"\" --us \"" + (raiz / dbz3::settings::ResolveRegion(raiz)).wstring() +
      L"\" --salida \"" + salida.wstring() + L"\" " + orden, Raiz() / "logs" / "whatif_paquete.log");
  std::ifstream f(salida, std::ios::binary);
  if (!f) return {};
  try {
    return toml::parse(f);
  } catch (const toml::parse_error&) {
    return {};
  }
}

inline std::string Idioma(const toml::table& t, const char* clave) {
  const auto* m = t[clave].as_table();
  if (!m) return {};
  for (const char* l : {dbz3::i18n::LangCode(), "en", "es"})
    if (const auto v = (*m)[l].value<std::string>(); v && !v->empty()) return *v;
  return {};
}

inline Historia Leer(const toml::table& t) {
  Historia h;
  h.nombre = t["nombre"].value_or(std::string());
  h.titulo = Idioma(t, "titulo");
  if (h.titulo.empty()) h.titulo = h.nombre;
  h.jugador = t["jugador"].value_or(std::string());
  if (h.jugador.empty()) h.jugador = NombreLuchador(t["jugador_id"].value_or(-1));
  h.portada = t["portada"].value_or(std::string());
  if (const auto* a = t["falta"].as_array())
    for (const auto& n : *a) h.falta.push_back(n.value_or(std::string()));
  h.activa = t["activa"].value_or(true), h.instalada = t["instalada"].value_or(false), h.montada = t["montada"].value_or(false);
  return h;
}

inline std::string Error(const toml::table& r) {
  if (r.empty())
    return Texto("No se pudo preparar: falta Python. Copia el Kit de modding junto al juego.",
                 "Could not prepare it: Python is missing. Copy the modding kit next to the game.",
                 "Préparation impossible : Python manque. Copiez le kit de modding à côté du jeu.",
                 "Nicht möglich: Python fehlt. Kopiere das Modding-Kit neben das Spiel.",
                 "Impossibile prepararla: manca Python. Copia il kit di modding accanto al gioco.",
                 "Não foi possível: falta o Python. Copie o kit de modding para junto do jogo.",
                 "Python がありません。Modding Kit をゲームの隣にコピーしてください。");
  const std::string c = r["codigo"].value_or(std::string()), d = r["detalle"].value_or(std::string());
  std::string t;
  if (c == "de_serie")
    t = Texto("Esa historia ya viene con el juego.", "That story already comes with the game.",
              "Cette histoire est déjà incluse dans le jeu.", "Diese Geschichte gehört schon zum Spiel.",
              "Questa storia è già inclusa nel gioco.", "Essa história já vem com o jogo.", "この物語はゲームに含まれています。");
  else if (c == "choque")
    t = Texto("Choca con otro mod activo y juntos cerrarían el juego. Desactiva primero: ",
              "It clashes with another enabled mod and together they would crash the game. Turn this off first: ",
              "Conflit avec un autre mod actif (le jeu planterait). Désactivez d'abord : ",
              "Konflikt mit einem anderen aktiven Mod (das Spiel würde abstürzen). Zuerst abschalten: ",
              "Conflitto con un altro mod attivo (il gioco si chiuderebbe). Disattiva prima: ",
              "Conflito com outro mod ativo (o jogo fecharia). Desative primeiro: ",
              "有効な別の MOD と競合し、ゲームが終了します。先に無効にしてください: ");
  else if (c == "sin_juego")
    t = Texto("Faltan los datos del juego: pulsa JUGAR una vez y vuelve a probar.",
              "Game data is missing: press PLAY once and try again.",
              "Données du jeu absentes : appuyez une fois sur JOUER et réessayez.",
              "Spieldaten fehlen: drücke einmal SPIELEN und versuche es erneut.",
              "Mancano i dati del gioco: premi GIOCA una volta e riprova.",
              "Faltam os dados do jogo: carregue em JOGAR uma vez e tente de novo.",
              "ゲームデータがありません。一度プレイしてからやり直してください。");
  else if (c == "montaje")
    t = Texto("No se pudo preparar la historia. No se ha cambiado nada.",
              "The story could not be prepared. Nothing was changed.",
              "Impossible de préparer l'histoire. Rien n'a été modifié.",
              "Die Geschichte konnte nicht vorbereitet werden. Nichts wurde geändert.",
              "Impossibile preparare la storia. Nulla è stato modificato.",
              "Não foi possível preparar a história. Nada foi alterado.",
              "物語を準備できませんでした。何も変更されていません。");
  else
    t = Texto("El paquete está dañado o no es seguro y no se ha instalado.",
              "The package is damaged or unsafe and was not installed.",
              "Le paquet est endommagé ou dangereux : il n'a pas été installé.",
              "Das Paket ist beschädigt oder unsicher und wurde nicht installiert.",
              "Il pacchetto è danneggiato o non sicuro: non è stato installato.",
              "O pacote está danificado ou não é seguro e não foi instalado.",
              "パッケージが壊れているか安全でないため、インストールしませんでした。");
  return d.empty() || c == "sin_juego" || c == "de_serie" ? t : t + "\n\n" + d;
}

inline toml::table g_respuesta;   // la escribe el hilo antes de g_listo

inline void Lanzar(Paso paso, std::wstring orden) {
  g_paso = paso;
  g_listo = false;
  std::thread([orden = std::move(orden)] {
    g_respuesta = Orden(orden, Temporal("resultado.toml"));
    g_listo = true;
  }).detach();
}

// Un paquete soltado o elegido. false = no es una historia: que siga como un mod cualquiera.
inline bool Recibir(const std::filesystem::path& zip) {
  if (!EsPaquete(zip)) return false;
  if (g_paso != Paso::kNada && g_paso != Paso::kAviso) return true;   // uno a la vez
  g_paquete = zip;
  Lanzar(Paso::kMirando, L"ver \"" + zip.wstring() + L"\"");
  return true;
}

inline void RefrescarLista() {
  if (g_releer && !g_leyendo) {
    g_releer = false, g_leyendo = true, g_leida = false;
    static toml::table leido;
    std::thread([] {
      leido = Orden(L"lista", Temporal("lista.toml"));
      g_leida = true;
    }).detach();
    return;
  }
  if (g_leyendo && g_leida) {
    g_leyendo = false;
    g_lista.clear();
    std::ifstream f(Temporal("lista.toml"), std::ios::binary);
    try {
      if (const toml::table t = toml::parse(f); const auto* a = t["historia"].as_array())
        for (const auto& n : *a)
          if (const auto* h = n.as_table()) g_lista.push_back(Leer(*h));
    } catch (const toml::parse_error&) {
    }
  }
}

inline std::string Falta(const Historia& h) {
  std::string s;
  for (const auto& f : h.falta) s += (s.empty() ? "" : ", ") + f;
  return s;
}

// Seccion de la pestana Mods. anadir() abre el selector de archivo; cambiado() avisa de que la lista de mods cambio.
template <class Anadir, class Cambiado>
void Seccion(bool bloqueado, Anadir anadir, Cambiado cambiado) {
  RefrescarLista();
  ui::SectionTitle(Texto("Historias What-If", "What-If stories", "Histoires What-If", "What-If-Geschichten",
                         "Storie What-If", "Histórias What-If", "What-If ストーリー"));
  ImGui::BeginDisabled(bloqueado || g_paso != Paso::kNada);
  if (ui::IconButton(ICON_DOWNLOAD, Texto("Añadir historia", "Add story", "Ajouter une histoire", "Geschichte hinzufügen",
                                          "Aggiungi storia", "Adicionar história", "ストーリーを追加"), ImVec2(230, 0)))
    anadir();
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  ImGui::TextDisabled("%s", Texto("o arrastra su ZIP a esta ventana. Se juegan en Universo Dragón > What-If.",
      "or drop its ZIP on this window. Play them in Dragon Universe > What-If.",
      "ou glissez son ZIP sur la fenêtre. À jouer dans Univers Dragon > What-If.",
      "oder zieh die ZIP ins Fenster. Spielbar unter Dragon Universe > What-If.",
      "o trascina il suo ZIP qui. Si giocano in Universo Drago > What-If.",
      "ou arraste o ZIP para a janela. Jogue em Universo Dragão > What-If.",
      "ZIP をここにドロップ。ドラゴンユニバース > What-If で遊べます。"));
  if (g_lista.empty()) return;
  if (!ImGui::BeginTable("##whatifs", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) return;
  ImGui::TableSetupColumn("h", ImGuiTableColumnFlags_WidthStretch, 3.0f);
  ImGui::TableSetupColumn("e", ImGuiTableColumnFlags_WidthStretch, 2.0f);
  ImGui::TableSetupColumn("q", ImGuiTableColumnFlags_WidthFixed);
  for (auto& h : g_lista) {
    ImGui::PushID(h.nombre.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::BeginDisabled(bloqueado);
    bool activa = h.activa;
    if (ImGui::Checkbox("##activa", &activa)) {
      dbz3::SetModEnabled(h.nombre, activa);
      h.activa = activa;
      cambiado();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted((h.titulo + (h.jugador.empty() ? "" : "  ·  " + h.jugador)).c_str());
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    if (!h.activa)
      ImGui::TextDisabled("%s", Texto("Desactivada", "Off", "Désactivée", "Aus", "Disattivata", "Desativada", "無効"));
    else if (!h.falta.empty())
      ImGui::TextColored(ui::kWarn, "%s %s", Texto("Falta:", "Missing:", "Manque :", "Fehlt:", "Manca:", "Falta:", "不足:"),
                         Falta(h).c_str());
    else if (!h.montada)
      ImGui::TextColored(ui::kTextDim, "%s", Texto("Se prepara al jugar", "Prepared when you play", "Préparée au lancement",
          "Wird beim Spielen vorbereitet", "Pronta al primo avvio", "Preparada ao jogar", "起動時に準備します"));
    else
      ImGui::TextColored(ui::kOk, "%s", Texto("Lista", "Ready", "Prête", "Bereit", "Pronta", "Pronta", "準備完了"));
    ImGui::TableNextColumn();
    if (h.instalada) {
      ImGui::BeginDisabled(bloqueado || g_paso != Paso::kNada);
      if (ImGui::Button(Texto("Quitar", "Remove", "Retirer", "Entfernen", "Rimuovi", "Remover", "削除"))) g_quitar = h.nombre;
      ImGui::EndDisabled();
    }
    ImGui::PopID();
  }
  ImGui::EndTable();
}

// La ventana de «instalar», «preparando» y los avisos. Una vez por fotograma, desde cualquier pestana.
template <class Imagen, class Cambiado>
void Ventanas(Imagen imagen, Cambiado cambiado) {
  if (g_paso == Paso::kMirando && g_listo) {
    const toml::table& r = g_respuesta;
    if (r["ok"].value_or(false)) {
      g_ficha = Leer(r);
      g_autor = r["autor"].value_or(std::string()), g_descripcion = Idioma(r, "descripcion");
      g_combates = r["combates"].value_or(0);
      g_paso = Paso::kFicha;
    } else {
      g_aviso = Error(r), g_paso = Paso::kAviso;
    }
  }
  if (g_paso == Paso::kInstalando && g_listo) {
    const toml::table& r = g_respuesta;
    if (r["ok"].value_or(false)) {
      dbz3::StampModVersion(g_ficha.nombre, dbz3::launcher::CurrentVersion());
      g_aviso = std::string(Texto("Historia instalada. La tienes en Universo Dragón > What-If.",
                                  "Story installed. Find it in Dragon Universe > What-If.",
                                  "Histoire installée : Univers Dragon > What-If.",
                                  "Geschichte installiert: Dragon Universe > What-If.",
                                  "Storia installata: Universo Drago > What-If.",
                                  "História instalada: Universo Dragão > What-If.",
                                  "インストールしました。ドラゴンユニバース > What-If にあります。"));
      if (const Historia h = Leer(r); !h.falta.empty())
        g_aviso += "\n\n" + std::string(Texto("Se verá bloqueada hasta tener: ", "It stays locked until you have: ",
            "Verrouillée tant qu'il manque : ", "Gesperrt, bis vorhanden: ", "Bloccata finché manca: ",
            "Fica bloqueada até ter: ", "次が揃うまでロックされます: ")) + Falta(h);
    } else {
      g_aviso = Error(r);
    }
    g_paso = Paso::kAviso;
    g_releer = true;
    cambiado();
  }

  const bool abrir = !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
  const ImVec2 centro = ImGui::GetMainViewport()->GetCenter();
  const std::string titulo = std::string(Texto("Historia What-If", "What-If story", "Histoire What-If", "What-If-Geschichte",
                                               "Storia What-If", "História What-If", "What-If ストーリー")) + "###whatif_paso";
  if (g_paso != Paso::kNada && abrir) ImGui::OpenPopup("###whatif_paso");
  // Centrada siempre: nace como barra de progreso y la ficha, mas alta, sacaba los botones por abajo a 720p.
  ImGui::SetNextWindowPos(centro, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  if (ImGui::BeginPopupModal(titulo.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    const float ancho = std::min(ImGui::GetFontSize() * 32.0f, ImGui::GetMainViewport()->Size.x - 80.0f);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ancho);
    // Mismo popup para todos los pasos: SetItemDefaultFocus solo vale al abrirse, y entonces aun no hay botones.
    // Sin foco visible, Enter y el boton A del mando no activan nada.
    static Paso visto = Paso::kNada;
    const bool nuevo = std::exchange(visto, g_paso) != g_paso;
    auto enfocar = [nuevo] {
      if (!nuevo) return;
      ImGui::SetKeyboardFocusHere();
      ImGui::SetNavCursorVisible(true);
    };
    if (g_paso == Paso::kNada) {
      ImGui::CloseCurrentPopup();
    } else if (g_paso == Paso::kMirando || g_paso == Paso::kInstalando) {
      ImGui::TextUnformatted(g_paso == Paso::kMirando
          ? Texto("Mirando el paquete…", "Checking the package…", "Vérification du paquet…", "Paket wird geprüft…",
                  "Controllo del pacchetto…", "A verificar o pacote…", "パッケージを確認中…")
          : Texto("Preparando la historia con tu copia del juego. Puede tardar un par de minutos.",
                  "Preparing the story with your copy of the game. This may take a couple of minutes.",
                  "Préparation avec votre copie du jeu. Cela peut prendre quelques minutes.",
                  "Wird mit deiner Spielkopie vorbereitet. Das kann ein paar Minuten dauern.",
                  "Preparazione con la tua copia del gioco. Può richiedere qualche minuto.",
                  "A preparar com a sua cópia do jogo. Pode demorar alguns minutos.",
                  "ゲームデータから準備しています。数分かかることがあります。"));
      ImGui::ProgressBar(-1.0f * float(ImGui::GetTime()), ImVec2(ancho, 0), "");
    } else if (g_paso == Paso::kFicha) {
      if (!g_ficha.portada.empty()) imagen(std::filesystem::u8path(g_ficha.portada));
      ImGui::TextColored(ui::kBlue, "%s", g_ficha.titulo.c_str());
      if (!g_descripcion.empty()) ImGui::TextUnformatted(g_descripcion.c_str());
      ImGui::Spacing();
      ImGui::Text("%s %s", Texto("Juegas con:", "You play as:", "Vous jouez :", "Du spielst:", "Giochi con:", "Você joga com:",
                                 "使用キャラ:"), g_ficha.jugador.c_str());
      ImGui::Text("%s %d", Texto("Combates:", "Fights:", "Combats :", "Kämpfe:", "Scontri:", "Lutas:", "戦闘数:"), g_combates);
      if (!g_autor.empty())
        ImGui::Text("%s %s", Texto("Autor:", "Author:", "Auteur :", "Autor:", "Autore:", "Autor:", "作者:"), g_autor.c_str());
      if (!g_ficha.falta.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(ui::kWarn, "%s %s", Texto("Para jugarla te falta:", "To play it you are missing:",
            "Il vous manque :", "Dir fehlt:", "Ti manca:", "Falta:", "プレイに必要:"), Falta(g_ficha).c_str());
        ImGui::BeginDisabled();   // sitio reservado: todavia no hay descargas
        ImGui::Button(Texto("Descargar (aún no disponible)", "Download (not available yet)", "Télécharger (pas encore)",
            "Herunterladen (noch nicht)", "Scarica (non ancora)", "Transferir (ainda não)", "ダウンロード（未対応）"));
        ImGui::EndDisabled();
      }
      ImGui::Spacing();
      ImGui::Separator();
      enfocar();
      if (ImGui::Button(g_ficha.instalada
              ? Texto("Actualizar", "Update", "Mettre à jour", "Aktualisieren", "Aggiorna", "Atualizar", "更新")
              : Texto("Instalar", "Install", "Installer", "Installieren", "Installa", "Instalar", "インストール"),
              ImVec2(200, 0)))
        Lanzar(Paso::kInstalando, L"instalar \"" + g_paquete.wstring() + L"\"");
      ImGui::SameLine();
      if (ImGui::Button(dbz3::i18n::T("Cancelar", "Cancel"), ImVec2(160, 0)) || CloseKeyPressed())
        g_paso = Paso::kNada;
    } else {
      ImGui::TextUnformatted(g_aviso.c_str());
      ImGui::Spacing();
      enfocar();
      if (ImGui::Button("OK", ImVec2(160, 0)) || CloseKeyPressed()) g_paso = Paso::kNada;
    }
    ImGui::PopTextWrapPos();
    ImGui::EndPopup();
  }

  if (!g_quitar.empty() && abrir) ImGui::OpenPopup("###whatif_quitar");
  const std::string quitar = std::string(Texto("Quitar historia", "Remove story", "Retirer l'histoire", "Geschichte entfernen",
                                               "Rimuovi storia", "Remover história", "ストーリーを削除")) + "###whatif_quitar";
  ImGui::SetNextWindowPos(centro, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  if (ConfirmModal(quitar.c_str(), Texto("La historia se guarda en mods_respaldo. Tu partida y tu avance no se tocan.",
          "The story is kept in mods_respaldo. Your saves and progress are not touched.",
          "L'histoire est conservée dans mods_respaldo. Sauvegardes et progression intactes.",
          "Die Geschichte bleibt in mods_respaldo. Spielstände und Fortschritt bleiben erhalten.",
          "La storia resta in mods_respaldo. Salvataggi e progressi non vengono toccati.",
          "A história fica em mods_respaldo. Saves e progresso não são alterados.",
          "ストーリーは mods_respaldo に保管されます。セーブと進行状況はそのままです。"),
          Texto("Quitar", "Remove", "Retirer", "Entfernen", "Rimuovi", "Remover", "削除"))) {
    // son dos cambios de nombre de carpeta: rapido, se hace aqui mismo
    const toml::table r = Orden(L"quitar " + std::filesystem::u8path(g_quitar).wstring(), Temporal("resultado.toml"));
    if (!r["ok"].value_or(false)) g_aviso = Error(r), g_paso = Paso::kAviso;
    g_releer = true;
    cambiado();
  }
  if (!ImGui::IsPopupOpen(quitar.c_str())) g_quitar.clear();
}

}  // namespace whatif
