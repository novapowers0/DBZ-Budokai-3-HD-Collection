// Shared footer entry, including F4 (where disk changes must be refused).
void LauncherDialog::DrawSaveUnlock() {
  auto button = [](const char* label, const char* id, ImVec2 size = ImVec2(0, 0)) {
    const bool pressed = ImGui::Button((std::string(label) + "###unlock_" + id).c_str(), size);
    if (std::getenv("DBZ3_TEST_SAVE100_UI")) {
      // Test reads real widget positions, then clicks through SDL/ImGui. No auto-confirm path.
      static std::map<std::string, ImVec2> positions;
      const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      const ImVec2 p((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
      if (!positions.contains(id) || positions[id].x != p.x || positions[id].y != p.y) {
        positions[id] = p;
        REXLOG_INFO("dbz3: save_100 widget {} at {},{}", id, int(p.x), int(p.y));
      }
    }
    return pressed;
  };
  const bool inicio_abierto = tab_index_ == inicio::kInicio;
  const char* titulo = inicio::GestionarPartida();
  const std::string entrada = std::string(ICON_SAVE "  ") + titulo;
  const ImVec2 tam(inicio::AnchoPartida(), inicio_abierto ? inicio::AltoJugar() : 38.0f);
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.24f, 0.36f, 1));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.32f, 0.48f, 1));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.10f, 0.18f, 0.29f, 1));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f);
  const bool abrir = button(entrada.c_str(), "open", tam);
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(3);
  if (abrir) {
    save100_ok_ = dbz3::Save100Available();
    native_mods_status_.clear();
    ImGui::OpenPopup("###save_unlock");
  }
  const auto display = ImGui::GetIO().DisplaySize;
  const float ancho = std::min(670.0f, display.x - 36.0f);
  ImGui::SetNextWindowSizeConstraints(ImVec2(ancho, 0), ImVec2(ancho, display.y - 36.0f));
  if (!ImGui::BeginPopupModal((std::string(titulo) + "###save_unlock").c_str(),
                             nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
  ImGui::PushTextWrapPos(0.0f);
  ui::SectionTitle(inicio::Texto("Partida completa",
        "Complete save",
        "Sauvegarde compl\u00e8te",
        "Kompletter Spielstand",
        "Salvataggio completo",
        "Partida completa",
        "\u5b8c\u5168\u30af\u30ea\u30a2\u30c7\u30fc\u30bf"));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::kCard);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
  ImGui::BeginChild("##save100_included", ImVec2(0, 0),
                    ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
  ui::SectionTitle(inicio::Texto("Qu\u00e9 incluye", "Included", "Contenu", "Enthalten", "Contenuto", "Inclui", "\u5185\u5bb9"));
  ImGui::TextWrapped("%s  %s", ICON_OK, inicio::Texto(
      "Personajes, trajes, c\u00e1psulas y modos de Budokai 3 (USA y Europa).",
      "Budokai 3 characters, costumes, capsules and modes (US and Europe).",
      "Personnages, tenues, capsules et modes de Budokai 3 (\u00c9tats-Unis et Europe).",
      "Figuren, Kost\u00fcme, Kapseln und Modi von Budokai 3 (USA und Europa).",
      "Personaggi, costumi, capsule e modalit\u00e0 di Budokai 3 (USA ed Europa).",
      "Personagens, trajes, c\u00e1psulas e modos de Budokai 3 (EUA e Europa).",
      "\u30ad\u30e3\u30e9\u30af\u30bf\u30fc\u3001\u30b3\u30b9\u30c1\u30e5\u30fc\u30e0\u3001\u30ab\u30d7\u30bb\u30eb\u3001\u30e2\u30fc\u30c9\uff08\u7c73\u56fd\u7248\u30fb\u6b27\u5dde\u7248\uff09"));
  ImGui::TextWrapped("%s  %s", ICON_OK, inicio::Texto(
      "Premios de H\u00e9roe disponibles sin conexi\u00f3n; el progreso de H\u00e9roe y Tag Team se conserva.",
      "Hero rewards available offline; your Hero and Tag Team progress is preserved.",
      "R\u00e9compenses du mode H\u00e9ros disponibles hors ligne ; votre progression H\u00e9ros et Tag Team est conserv\u00e9e.",
      "Held-Belohnungen offline verf\u00fcgbar; dein Fortschritt in Held und Tag Team bleibt erhalten.",
      "Ricompense Eroe disponibili offline; i progressi in Eroe e Tag Team restano invariati.",
      "Premios de Heroi disponiveis offline; seu progresso em Heroi e Tag Team e mantido.",
      "\u30d2\u30fc\u30ed\u30fc\u30e2\u30fc\u30c9\u306e\u5831\u916c\u306f\u30aa\u30d5\u30e9\u30a4\u30f3\u3067\u5229\u7528\u53ef\u80fd\u3002\u30bb\u30fc\u30d6\u30c7\u30fc\u30bf\u306f\u4fdd\u6301\u3055\u308c\u307e\u3059\u3002"));
  ImGui::EndChild();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
  ImGui::Spacing();
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::kCard);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
  ImGui::BeginChild("##save100_backup", ImVec2(0, 0),
                    ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::TextColored(kGold, "%s  %s", ICON_SAVE, inicio::Texto(
      "Copia de seguridad antes del cambio", "Backup before changes", "Sauvegarde avant modification",
      "Sicherung vor der \u00c4nderung", "Backup prima della modifica", "C\u00f3pia antes da altera\u00e7\u00e3o", "\u5909\u66f4\u524d\u306b\u30d0\u30c3\u30af\u30a2\u30c3\u30d7"));
  ImGui::TextWrapped("%s", inicio::Texto(
      "Tu partida actual se guarda aparte. Puedes recuperarla con Restaurar mi partida. Al restaurar tambien se respalda la partida actual.",
      "Your current save is kept separately. Restore it with Restore my save. The current save is backed up too.",
      "Votre partie actuelle est conservee a part. Recuperez-la avec Restaurer ma sauvegarde. La partie actuelle sera aussi sauvegardee.",
      "Dein aktueller Spielstand wird separat gesichert. Mit Meinen Spielstand wiederherstellen kannst du ihn zurueckholen; auch der aktuelle Stand wird gesichert.",
      "Il salvataggio attuale viene conservato a parte. Puoi ripristinarlo con Ripristina il mio salvataggio; anche quello attuale viene salvato.",
      "Seu jogo atual fica guardado a parte. Restaure com Restaurar minha partida; a partida atual tamb\u00e9m ser\u00e1 salva.",
      "\u73fe\u5728\u306e\u30bb\u30fc\u30d6\u30c7\u30fc\u30bf\u306f\u5225\u306b\u4fdd\u5b58\u3002\u5143\u306e\u30bb\u30fc\u30d6\u3092\u5fa9\u5143\u3067\u623b\u305b\u307e\u3059\u3002\u5fa9\u5143\u6642\u3082\u73fe\u5728\u306e\u30c7\u30fc\u30bf\u306f\u5225\u306b\u4fdd\u5b58\u3055\u308c\u307e\u3059\u3002"));
  ImGui::EndChild();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
  ImGui::Spacing();
  if (in_game_) ImGui::TextColored(kWarn, "%s", i18n::T("Cierra el juego y las otras ventanas de dbz3 antes de cambiar la partida. No se ha cambiado nada.", "Close the game and other dbz3 windows before changing the save. Nothing was changed."));
  if (!save100_ok_) {
    ImGui::TextColored(kGold, "%s", i18n::T("Falta la partida al 100%. Descarga «Herramientas y datos de conversión» en Nova's Mods.", "The 100% save is missing. Download \"Conversion tools and data\" in Nova's Mods."));
    if (!in_game_ && button(i18n::T("Ver Nova's Mods", "Open Nova's Mods"), "nova", ImVec2(-1, 34))) {
      request_tab_ = 3;
      ImGui::CloseCurrentPopup();
    }
  }
  // No se cambia la partida al abrir. Se conservan las comprobaciones y la confirmación originales.
  if (button(inicio::Texto("Usar partida completa",
        "Use complete save",
        "Utiliser la sauvegarde complète",
        "Kompletten Spielstand nutzen",
        "Usa salvataggio completo",
        "Usar partida completa",
        "完全クリアデータを使う"), "apply", ImVec2(-1, ImGui::GetFrameHeight()))) {
    save_unlock_ok_ = dbz3::ApplySave100(native_mods_status_, in_game_);
    saves_loaded_ = false;
  }
  ImGui::Separator();
  ImGui::TextUnformatted(i18n::T("Recupera la partida de Budokai 3 anterior al último desbloqueo. Los premios de Héroe siguen abiertos.", "Returns to your Budokai 3 save from before the last unlock. Hero rewards stay unlocked."));
  const char* restaurar = inicio::Texto("Restaurar mi partida",
        "Restore my save",
        "Restaurer ma sauvegarde",
        "Meinen Spielstand wiederherstellen",
        "Ripristina il mio salvataggio",
        "Restaurar minha partida",
        "元のセーブデータを復元");
  if (button(restaurar, "restore", ImVec2(-1, ImGui::GetFrameHeight())))
    ImGui::OpenPopup("###save_unlock_restore");
  if (ConfirmModal((std::string(restaurar) + "###save_unlock_restore").c_str(),
                   i18n::T("¿Recuperar la partida anterior al último desbloqueo? Primero se guarda aparte la partida actual. Los premios de Héroe siguen abiertos.", "Restore the save from before the last unlock? Your current save is backed up separately first. Hero rewards stay unlocked."), i18n::T("Sí, restaurar", "Yes, restore"))) {
    save_unlock_ok_ = dbz3::RestoreLastSaveBackup(native_mods_status_, in_game_);
    saves_loaded_ = false;
  }
  if (!native_mods_status_.empty()) {
    ImGui::Spacing();
    ImGui::TextColored(save_unlock_ok_ ? kOk : kWarn, "%s", native_mods_status_.c_str());
  }
  ImGui::PopTextWrapPos();
  ImGui::Spacing();
  const char* cerrar = !native_mods_status_.empty() ? i18n::T("Cerrar", "Close") : inicio::Texto("Conservar mi partida",
        "Keep my save",
        "Garder ma sauvegarde",
        "Spielstand behalten",
        "Mantieni il salvataggio",
        "Manter minha partida",
        "現在のデータを保持");
  if (button(cerrar, "close", ImVec2(-1, ImGui::GetFrameHeight())) || CloseKeyPressed())
    ImGui::CloseCurrentPopup();
  ImGui::SetItemDefaultFocus();  // Un segundo toque de A o Intro cierra sin escribir.
  ImGui::EndPopup();
}
