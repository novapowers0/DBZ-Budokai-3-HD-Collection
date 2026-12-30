// B5: el menu de pausa de B3 lo pinta el juego y queda DEBAJO de la capa del Infinite World. Mientras esta abierto, lo que
// pinte esta capa se recorta alrededor de su panel y sus efectos no avanzan. Uno por OnDraw, vivo mientras se pinta.
#pragma once
#include "ingame/game_style.h"
#include "ingame/online_panel.h"   // GameScreen
#include "iw_ame.h"
#include "iw_gs_traductor.h"       // PausaB3
#include <algorithm>
#include <imgui.h>

namespace dbz3::iwtrad {
ImVec2 MarcoPausaB3();   // ancho y alto con que el juego dibujo por ultima vez el marco del menu (206x190 menu, 550x410 habilidades)
struct TrasPausaB3 {
  explicit TrasPausaB3(const ImGuiIO& io) : activo(dbz3::ingame::GameScreen() == 25 && PausaB3()) {
    iwame::ame::g_quieto = dbz3::ingame::GameScreen() == 25 && PausaIW();
    if (!activo) return;
    const auto a = dbz3::ingame::style::GameArea(io);
    // panel centrado, 1,6 px de 1280x720 por unidad (medido: menu 330x304 y habilidades 880x656). At es 1200x900.
    const ImVec2 m = MarcoPausaB3();
    p0 = a.At(600.0f - 0.75f * m.x, 450.0f - m.y), p1 = a.At(600.0f + 0.75f * m.x, 450.0f + m.y);
    dl[0] = ImGui::GetBackgroundDrawList(), dl[1] = ImGui::GetForegroundDrawList();
    for (int i = 0; i < 2; ++i) dl[i]->AddDrawCmd(), desde[i] = dl[i]->CmdBuffer.Size - 1;
  }
  ~TrasPausaB3() {
    iwame::ame::g_quieto = false;
    if (activo) for (int i = 0; i < 2; ++i) Recortar(*dl[i], desde[i], p0, p1);
  }
  TrasPausaB3(const TrasPausaB3&) = delete;

  static void Recortar(ImDrawList& l, int desde, ImVec2 r0, ImVec2 r1) {
    ImVector<ImDrawCmd> sal;
    for (int i = 0; i < l.CmdBuffer.Size; ++i) {
      const ImDrawCmd& c = l.CmdBuffer[i];
      const ImVec4 k = c.ClipRect;
      if (i < desde || c.UserCallback) { sal.push_back(c); continue; }
      if (!c.ElemCount) continue;
      if (k.z <= r0.x || k.x >= r1.x || k.w <= r0.y || k.y >= r1.y) { sal.push_back(c); continue; }
      auto trozo = [&](float x0, float y0, float x1, float y1) {
        if (x1 <= x0 || y1 <= y0) return;
        ImDrawCmd t = c;
        t.ClipRect = ImVec4(x0, y0, x1, y1);
        sal.push_back(t);
      };
      const float y0 = std::max(k.y, r0.y), y1 = std::min(k.w, r1.y);
      trozo(k.x, k.y, k.z, y0);
      trozo(k.x, y0, std::min(k.z, r0.x), y1);
      trozo(std::max(k.x, r1.x), y0, k.z, y1);
      trozo(k.x, y1, k.z, k.w);
    }
    l.CmdBuffer.swap(sal);
    l.AddDrawCmd();
  }

 private:
  bool activo;
  ImDrawList* dl[2] = {};
  int desde[2] = {};
  ImVec2 p0, p1;
};
}  // namespace dbz3::iwtrad
