#include "../src/registro_montaje.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

using dbz3::heroe_ui::RegistroMontaje;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

void Check(bool ok) {
  if (!ok) throw std::runtime_error("Registro de montaje incorrecto");
}

int main() {
  const auto dir = fs::temp_directory_path() /
      ("dbz3-montaje-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  Check(fs::create_directory(dir));
  const auto registro = dir / "whatif.log";
  const auto otro = dir / "otro.log";
  { std::ofstream(registro) << "completado"; }
  {
    RegistroMontaje primero, ocupado, distinto;
    Check(primero.Abrir(registro, 0ms));
    Check(!ocupado.Abrir(registro, 0ms));
    Check(distinto.Abrir(otro, 0ms));
  }
  std::string anterior;
  std::ifstream(registro) >> anterior;
  Check(anterior == "completado");
#ifdef _WIN32
  // El hijo conserva la salida heredada al desaparecer la ventana del juego.
  HANDLE hijo;
  {
    RegistroMontaje padre;
    Check(padre.Abrir(registro, 0ms));
    hijo = padre.SalidaHeredable();
    Check(hijo != INVALID_HANDLE_VALUE);
  }
  {
    RegistroMontaje otra_ventana;
    Check(!otra_ventana.Abrir(registro, 0ms));
    Check(CloseHandle(hijo));
  }
  const auto antiguo = CreateFileW(registro.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  Check(antiguo != INVALID_HANDLE_VALUE);
  {
    RegistroMontaje nueva_version;
    Check(!nueva_version.Abrir(registro, 0ms));
  }
  Check(CloseHandle(antiguo));
#endif
  {
    RegistroMontaje reabierto;
    Check(reabierto.Abrir(registro, 0ms));
  }
  Check(fs::remove(registro));
  Check(fs::remove(otro));
  Check(fs::remove(dir));
  std::cout << "What-If writer exclusion OK\n";
}
