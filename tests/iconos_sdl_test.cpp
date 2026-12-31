// Conexión en caliente con los dispositivos virtuales de SDL. No necesita pantalla ni datos de juego.
#include "../src/ingame/iconos_mando.h"
#include "../src/ingame/iconos_sdl.h"
#include <cstdio>
#include <cstdlib>

namespace {
void comprobar(bool ok, int linea) {
  if (ok) return;
  std::fprintf(stderr, "iconos_sdl_test:%d: %s\n", linea, SDL_GetError());
  std::exit(1);
}
#define EXIGIR(expr) comprobar(bool(expr), __LINE__)

struct Virtual {
  SDL_JoystickID id;
  SDL_Gamepad* mando;
  Virtual(Uint16 fabricante, Uint16 producto, const char* nombre) {
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.vendor_id = fabricante;
    desc.product_id = producto;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name = nombre;
    id = SDL_AttachVirtualJoystick(&desc);
    EXIGIR(id);
    mando = SDL_OpenGamepad(id);
    EXIGIR(mando);
    SDL_UpdateJoysticks();
  }
  void Pulsar(bool activo) {
    EXIGIR(SDL_SetJoystickVirtualButton(SDL_GetGamepadJoystick(mando), SDL_GAMEPAD_BUTTON_SOUTH, activo));
    SDL_UpdateJoysticks();
  }
  void Mover(Sint16 valor) {
    EXIGIR(SDL_SetJoystickVirtualAxis(SDL_GetGamepadJoystick(mando), SDL_GAMEPAD_AXIS_LEFTX, valor));
    SDL_UpdateJoysticks();
  }
  ~Virtual() {
    SDL_CloseGamepad(mando);
    EXIGIR(SDL_DetachVirtualJoystick(id));
    SDL_UpdateJoysticks();
  }
};
}  // namespace

int main() {
  using namespace dbz3::iconos;
  LectorSDL lector;
  EXIGIR(lector.Leer(0).familia == FamiliaSDL::ninguna);
  // Prueba aislada. No sondear periféricos reales ni esperar a sus controladores.
  SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0");
#ifdef _WIN32
  SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");
  SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");
  SDL_SetHint(SDL_HINT_JOYSTICK_WGI, "0");
  SDL_SetHint(SDL_HINT_XINPUT_ENABLED, "0");
  SDL_SetHint(SDL_HINT_WINDOWS_GAMEINPUT, "0");
#endif
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  std::puts("SDL: init");
  std::fflush(stdout);
  EXIGIR(SDL_Init(SDL_INIT_GAMEPAD));
  std::puts("SDL: virtual");
  std::fflush(stdout);
  auto estado = lector.Leer(1);
  EXIGIR(estado.familia == FamiliaSDL::ninguna && estado.Teclado(false, true, false));
  EXIGIR(!estado.Teclado(true, false, false));
  {
    Virtual sony(0x054c, 0x0268, "PS3 Controller");
    estado = lector.Leer(501);
    EXIGIR(estado.Nombre() == "playstation" && !estado.tocado);
    EXIGIR(estado.Teclado(false, true, true));
    sony.Pulsar(true);
    estado = lector.Leer(502);
    EXIGIR(estado.tocado && !estado.Teclado(true, true, false));
    EXIGIR(Resolver("auto", false, estado.Nombre()) == "playstation");
    EXIGIR(Resolver("xbox", false, estado.Nombre()) == "xbox");
    EXIGIR(Resolver("auto", estado.Teclado(false, true, true), estado.Nombre()) == "keyboard");
    sony.Pulsar(false);
    {
      Virtual pro(0x057e, 0x2009, "Nintendo Switch Pro Controller");
      EXIGIR(lector.Leer(1002).Nombre() == "playstation");
      pro.Mover(3000);
      EXIGIR(!lector.Leer(1003).tocado);
      pro.Mover(-25000);
      estado = lector.Leer(1004);
      EXIGIR(estado.tocado && estado.Nombre() == "switch");
      pro.Mover(0);
      estado = lector.Leer(1005);
      EXIGIR(!estado.tocado && estado.Nombre() == "switch");
      sony.Pulsar(true);
      EXIGIR(lector.Leer(1006).Nombre() == "playstation");
      // Una tecla mantenida en el primer mando no oculta la acción del segundo.
      pro.Pulsar(true);
      EXIGIR(lector.Leer(1007).Nombre() == "switch");
      sony.Pulsar(false);
    }
    EXIGIR(lector.Leer(1008).Nombre() == "playstation");
  }
  EXIGIR(lector.Leer(1009).familia == FamiliaSDL::ninguna);
  {
    Virtual xbox(0x045e, 0x028e, "Xbox 360 Controller");
    xbox.Pulsar(true);
    estado = lector.Leer(1600);
    EXIGIR(estado.Nombre() == "xbox" && estado.tocado && !estado.Teclado(true, true, false));
  }
  SDL_Quit();
  EXIGIR(lector.Leer(1700).familia == FamiliaSDL::ninguna);
  std::puts("SDL: PlayStation, Switch, Xbox, teclado y reconexion OK");
}
