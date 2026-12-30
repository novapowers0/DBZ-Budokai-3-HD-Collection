#pragma once
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <memory>
#include <vector>

// El SDK antiguo no interpreta VtxOffset. ImGui divide los índices en el momento
// de PrimReserve. Después de Render traducimos sólo la lista del héroe en listas
// contiguas, en su sitio original (fondo, figura y rótulos conservan el orden).
namespace dbz3::heroe::tandas {
struct Lotes {
  std::vector<ImDrawList*> activas;
  std::vector<std::unique_ptr<ImDrawList>> pool;
  std::vector<ImDrawList*> salida;
  int cuadro = -1;

  void Dividir(ImDrawData& datos) {
    salida.clear();
    size_t usados = 0;
    for (ImDrawList* lista : datos.CmdLists) {
      auto& cmds = lista->CmdBuffer;
      if (std::find(activas.begin(), activas.end(), lista) == activas.end() ||
          !std::any_of(cmds.begin(), cmds.end(), [](const auto& c) { return c.VtxOffset != 0; })) {
        salida.push_back(lista);
        continue;
      }
      // Los canales pueden reordenar rangos. Un rango sólo se copia hasta el
      // siguiente origen de vértices, no hasta el siguiente comando de dibujo.
      std::vector<unsigned> bases;
      for (const auto& c : cmds) bases.push_back(c.VtxOffset);
      bases.push_back(unsigned(lista->VtxBuffer.Size));
      std::sort(bases.begin(), bases.end());
      for (int i = 0; i < cmds.Size;) {
        const unsigned base = cmds[i].VtxOffset;
        const unsigned inicio = cmds[i].IdxOffset;
        const auto fin = std::upper_bound(bases.begin(), bases.end(), base);
        const unsigned nv = fin == bases.end() ? 0u : *fin - base;
        if (usados == pool.size()) pool.emplace_back(std::make_unique<ImDrawList>(nullptr));
        auto& dst = *pool[usados++];
        dst.CmdBuffer.resize(0);
        unsigned ni = 0;
        do {
          ImDrawCmd cmd = cmds[i++];
          cmd.VtxOffset = 0;
          cmd.IdxOffset -= inicio;
          ni = std::max(ni, cmd.IdxOffset + cmd.ElemCount);
          dst.CmdBuffer.push_back(cmd);
        } while (i < cmds.Size && cmds[i].VtxOffset == base);
        dst.VtxBuffer.resize(int(nv));
        dst.IdxBuffer.resize(int(ni));
        if (nv) std::copy_n(lista->VtxBuffer.Data + base, nv, dst.VtxBuffer.Data);
        if (ni) std::copy_n(lista->IdxBuffer.Data + inicio, ni, dst.IdxBuffer.Data);
        salida.push_back(&dst);
      }
    }
    datos.CmdLists.resize(int(salida.size()));
    datos.CmdListsCount = int(salida.size());
    datos.TotalVtxCount = datos.TotalIdxCount = 0;
    for (int i = 0; i < datos.CmdListsCount; ++i) {
      datos.CmdLists[i] = salida[i];
      datos.TotalVtxCount += salida[i]->VtxBuffer.Size;
      datos.TotalIdxCount += salida[i]->IdxBuffer.Size;
    }
  }

  static void AlRenderizar(ImGuiContext* ctx, ImGuiContextHook* hook) {
    auto* lotes = static_cast<Lotes*>(hook->UserData);
    if (lotes->cuadro == ctx->FrameCount)
      if (auto* datos = ImGui::GetDrawData()) lotes->Dividir(*datos);
  }
  static void AlCerrar(ImGuiContext*, ImGuiContextHook* hook) {
    delete static_cast<Lotes*>(hook->UserData);
  }
};

inline void Preparar(ImDrawList* dl) {
  if (sizeof(ImDrawIdx) != 2 || (dl->Flags & ImDrawListFlags_AllowVtxOffset)) return;
  auto* ctx = ImGui::GetCurrentContext();
  Lotes* lotes = nullptr;
  for (const auto& h : ctx->Hooks)
    if (h.Callback == Lotes::AlRenderizar) lotes = static_cast<Lotes*>(h.UserData);
  if (!lotes) {
    ImGuiContextHook hook;
    hook.UserData = lotes = new Lotes;
    hook.Type = ImGuiContextHookType_RenderPost;
    hook.Callback = Lotes::AlRenderizar;
    ImGui::AddContextHook(ctx, &hook);
    hook.Type = ImGuiContextHookType_Shutdown;
    hook.Callback = Lotes::AlCerrar;
    ImGui::AddContextHook(ctx, &hook);
  }
  if (lotes->cuadro != ctx->FrameCount) {
    lotes->cuadro = ctx->FrameCount;
    lotes->activas.clear();
  }
  lotes->activas.push_back(dl);
  dl->Flags |= ImDrawListFlags_AllowVtxOffset;   // se restablece en NewFrame
}
}  // namespace dbz3::heroe::tandas
