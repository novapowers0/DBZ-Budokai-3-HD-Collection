// En Linux y macOS el SDK ya abre los mandos. Solo observamos esos dispositivos.
// No abrirlos otra vez, cambiar sus asignaciones ni consumir eventos del juego.
#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <cstdint>
#include <string_view>

namespace dbz3::iconos {
enum class FamiliaSDL : uint8_t { ninguna, xbox, sony, nintendo };

struct LecturaSDL {
  FamiliaSDL familia = FamiliaSDL::ninguna;
  bool tocado = false;

  std::string_view Nombre() const {
    if (familia == FamiliaSDL::sony) return "playstation";
    if (familia == FamiliaSDL::nintendo) return "switch";
    return "xbox";
  }

  bool Teclado(bool anterior, bool habilitado, bool tecla) const {
    return habilitado && (tecla || familia == FamiliaSDL::ninguna || (!tocado && anterior));
  }
};

inline FamiliaSDL FamiliaDe(SDL_Gamepad* mando) {
  switch (SDL_GetGamepadType(mando)) {
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5: return FamiliaSDL::sony;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return FamiliaSDL::nintendo;
    case SDL_GAMEPAD_TYPE_XBOX360:
    case SDL_GAMEPAD_TYPE_XBOXONE: return FamiliaSDL::xbox;
    default: break;
  }
  switch (SDL_GetGamepadVendor(mando)) {
    case 0x054c: return FamiliaSDL::sony;
    case 0x057e: return FamiliaSDL::nintendo;
    default: return FamiliaSDL::xbox;
  }
}

class LectorSDL {
 public:
  LecturaSDL Leer(Uint64 ahora) {
    if (!SDL_WasInit(SDL_INIT_GAMEPAD)) {
      *this = {};
      return {};
    }
    SDL_LockJoysticks();
    if (ahora >= proxima_) {
      // SDL_GetGamepads reserva memoria. Entre consultas basta con comprobar
      // los identificadores, que dejan de ser válidos al retirar el mando.
      int n = 0;
      SDL_JoystickID* ids = SDL_GetGamepads(&n);
      ids_ = {};
      size_t usados = 0;
      for (int i = 0; ids && i < n && usados < ids_.size(); ++i)
        if (SDL_GetGamepadFromID(ids[i])) ids_[usados++] = ids[i];
      SDL_free(ids);
      proxima_ = ahora + 500;
    }
    SDL_JoystickID primero = 0, pulsado = 0, nuevo = 0;
    bool sigue = false;
    for (size_t i = 0; i < ids_.size(); ++i) {
      const auto id = ids_[i];
      if (!id) break;
      SDL_Gamepad* mando = SDL_GetGamepadFromID(id);
      if (!mando || !SDL_GamepadConnected(mando)) continue;
      if (!primero) primero = id;
      sigue |= id == ultimo_;
      const bool toca = Tocado(mando);
      if (toca && (!pulsado || id == ultimo_)) pulsado = id;
      if (toca && pulsados_[i] != id) nuevo = id;
      pulsados_[i] = toca ? id : 0;
    }
    if (nuevo) ultimo_ = nuevo;
    else if (pulsado) ultimo_ = pulsado;
    else if (!sigue) ultimo_ = primero;
    LecturaSDL lectura;
    if (ultimo_) {
      lectura.familia = FamiliaDe(SDL_GetGamepadFromID(ultimo_));
      lectura.tocado = pulsado != 0;
    }
    SDL_UnlockJoysticks();
    return lectura;
  }

 private:
  static bool Tocado(SDL_Gamepad* mando) {
    for (int i = 0; i <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT; ++i)
      if (SDL_GetGamepadButton(mando, static_cast<SDL_GamepadButton>(i))) return true;
    const auto x = SDL_GetGamepadAxis(mando, SDL_GAMEPAD_AXIS_LEFTX);
    const auto y = SDL_GetGamepadAxis(mando, SDL_GAMEPAD_AXIS_LEFTY);
    return x < -12000 || x > 12000 || y < -12000 || y > 12000 ||
           SDL_GetGamepadAxis(mando, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 3840 ||
           SDL_GetGamepadAxis(mando, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 3840;
  }
  Uint64 proxima_ = 0;
  std::array<SDL_JoystickID, 4> ids_{}, pulsados_{};
  SDL_JoystickID ultimo_ = 0;
};
}  // namespace dbz3::iconos
