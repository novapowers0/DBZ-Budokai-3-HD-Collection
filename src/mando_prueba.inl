// B_HERR_MANDO: dos dispositivos de la capa InputSystem, solo en una corrida del arnés.
#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <locale>
#include <sstream>
#include <string_view>
#include <rex/cvar.h>
#include <rex/input/input_driver.h>
#include <rex/input/input_system.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/logging.h>

REXCVAR_DEFINE_BOOL(dbz3_mando_prueba, false, "DBZ3/Dev", "Replay local de dos mandos (solo arnés)");

namespace dbz3::mando_prueba {
namespace {
using namespace rex;
using namespace rex::input;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

constexpr DeviceId kId[] = {DeviceId(0xDB23000000000001ull), DeviceId(0xDB23000000000002ull)};

struct Paso {
  int ms{};
  std::array<X_INPUT_GAMEPAD, 2> pad{};
};

// Formato v1: una línea por tramo, ms y siete enteros decimales por puerto.
bool Leer(std::istream& archivo, std::vector<Paso>& pasos) {
  int total = 0;
  std::string linea;
  while (std::getline(archivo, linea)) {
    std::istringstream fila(linea);
    fila.imbue(std::locale::classic());
    Paso p;
    if (!(fila >> p.ms) || p.ms < 50 || p.ms > 20000 || pasos.size() >= 512) return false;
    for (auto& pad : p.pad) {
      int b, lt, rt, lx, ly, rx, ry;
      if (!(fila >> b >> lt >> rt >> lx >> ly >> rx >> ry) || b < 0 || b > 65535 ||
          lt < 0 || lt > 255 || rt < 0 || rt > 255) return false;
      for (int v : {lx, ly, rx, ry}) if (v < -32768 || v > 32767) return false;
      pad = {uint16_t(b), uint8_t(lt), uint8_t(rt), int16_t(lx), int16_t(ly), int16_t(rx), int16_t(ry)};
    }
    if ((fila >> std::ws).peek() != std::char_traits<char>::eof()) return false;
    total += p.ms;
    if (total > 120000) return false;
    pasos.push_back(p);
  }
  return archivo.eof() && !archivo.bad() && !pasos.empty();
}

class Mandos final : public InputDriver {
 public:
  explicit Mandos(fs::path dir) : InputDriver(nullptr, 0), dir_(std::move(dir)) {}
  X_STATUS Setup() override { return X_STATUS_SUCCESS; }
  void EnumerateDevices(std::vector<DeviceInfo>& out) override {
    // Dos slots reales a ojos del juego, con MnK (sintético) todavía en P1.
    out.push_back({kId[0], 0, "Replay P1", {}, false});
    out.push_back({kId[1], 0, "Replay P2", {}, false});
  }
  X_RESULT GetDeviceState(DeviceId id, X_INPUT_STATE* out) override {
    if (id != kId[0] && id != kId[1]) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (!out) return X_ERROR_SUCCESS;
    // El InputSystem serializa GetDeviceState (guest/UI) con su propio mutex.
    Avanzar();
    const unsigned puerto = id == kId[0] ? 0 : 1;
    const X_INPUT_GAMEPAD pad = pasos_.empty() ? X_INPUT_GAMEPAD{} : pasos_[paso_].pad[puerto];
    out->packet_number = paquete_;
    out->gamepad = pad;
    if (numero_ && !vistos_[puerto]) {
      vistos_[puerto] = true;
      REXLOG_INFO("mando_prueba: lee req={} paso={} puerto={} b={:04X} lt={} rt={} lx={} ly={} rx={} ry={}",
                  numero_, pasos_.empty() ? 0 : paso_ + 1, puerto, uint16_t(pad.buttons),
                  pad.left_trigger, pad.right_trigger, int16_t(pad.thumb_lx), int16_t(pad.thumb_ly),
                  int16_t(pad.thumb_rx), int16_t(pad.thumb_ry));
    }
    return X_ERROR_SUCCESS;
  }
  X_RESULT GetDeviceCapabilities(DeviceId id, uint32_t, X_INPUT_CAPABILITIES* out) override {
    if ((id != kId[0] && id != kId[1]) || !out) return X_ERROR_DEVICE_NOT_CONNECTED;
    *out = {};
    out->type = XINPUT_DEVTYPE_GAMEPAD;
    out->sub_type = 1;
    out->gamepad = {uint16_t(0xF3FF), 255, 255, -64, -64, -64, -64};
    return X_ERROR_SUCCESS;
  }
  X_RESULT SetDeviceVibration(DeviceId, X_INPUT_VIBRATION*) override { return X_ERROR_SUCCESS; }
  X_RESULT GetDeviceKeystroke(DeviceId, uint32_t, X_INPUT_KEYSTROKE*) override { return X_ERROR_EMPTY; }

 private:
  void Avanzar() {
    const auto now = Clock::now();
    if (!pasos_.empty()) {
      const auto anterior = paso_;
      while (paso_ < pasos_.size() && now >= fin_) {
        if (++paso_ < pasos_.size()) fin_ += std::chrono::milliseconds(pasos_[paso_].ms);
      }
      if (anterior != paso_) {
        ++paquete_;
        vistos_ = {};
      }
      if (paso_ < pasos_.size()) return;
      REXLOG_INFO("mando_prueba: fin req={}", numero_);
      pasos_.clear();
      // Devolver al menos un estado final neutro antes de admitir otro fichero.
      sondeo_ = now + std::chrono::milliseconds(100);
      return;
    }
    if (now < sondeo_) return;
    sondeo_ = now + std::chrono::milliseconds(25);
    const auto ruta = dir_ / ("mando_" + std::to_string(numero_ + 1) + ".req");
    std::error_code ec;
    if (!fs::is_regular_file(fs::symlink_status(ruta, ec))) return;
    ++numero_;  // incluso una solicitud incorrecta queda identificada y no se repite
    std::ifstream archivo(ruta, std::ios::binary);
    std::vector<Paso> nuevos;
    if (fs::file_size(ruta, ec) > 65536 || ec || !archivo || !Leer(archivo, nuevos)) {
      REXLOG_WARN("mando_prueba: rechazo req={}", numero_);
      return;
    }
    pasos_ = std::move(nuevos);
    paso_ = 0;
    fin_ = Clock::now() + std::chrono::milliseconds(pasos_[0].ms);
    ++paquete_;
    vistos_ = {};
    REXLOG_INFO("mando_prueba: acepta req={} pasos={}", numero_, pasos_.size());
  }

  fs::path dir_;
  Clock::time_point fin_{}, sondeo_{};
  std::vector<Paso> pasos_;
  size_t paso_{};
  uint32_t numero_{}, paquete_{};
  std::array<bool, 2> vistos_{};
};

std::unique_ptr<InputSystem> Crear(bool herramienta) {
  if (!herramienta && REXCVAR_GET(dbz3_mando_prueba)) {
    const char* arnes = std::getenv("DBZ3_NO_DIALOGS");
    const char* dir = std::getenv("DBZ3_TEST_MANDO_DIR");
    if (arnes && std::string_view(arnes) == "1" && dir && *dir) {
      std::error_code ec;
      const auto copia = fs::current_path(ec);
      const auto entrada = fs::u8path(dir);
      const auto ruta = !ec && entrada.is_absolute() ? fs::canonical(entrada, ec) : fs::path{};
      if (!ec && fs::is_directory(ruta, ec) &&
          fs::equivalent(ruta.parent_path(), copia.parent_path() / "_pruebas", ec)) {
        // Sin SDL/XInput físicos en este proceso. Se mantiene MnK para el arranque y el arnés legado.
        // El factory en modo herramienta no abre SDL ni XInput. No cambiar
        // input_backend: la cvar solo admite esos dos valores.
        auto sistema = CreateDefaultInputSystem(true);
        sistema->AddDriver(std::make_unique<Mandos>(ruta));
        auto teclado = std::make_unique<mnk::MnkInputDriver>(nullptr, 0);
        if (teclado->Setup() == X_STATUS_SUCCESS) sistema->AddDriver(std::move(teclado));
        REXLOG_INFO("mando_prueba: armado puertos=0,1 en {}", ruta.string());
        return sistema;
      }
    }
    REXLOG_WARN("mando_prueba: no armado (falta directorio de corrida del arnés)");
  }
  return CreateDefaultInputSystem(herramienta);
}
}  // namespace
}  // namespace dbz3::mando_prueba
