// Result of the last PS2 stage conversion, also used after restarting the launcher.
#pragma once

#include <algorithm>
#include <string>
#include <string_view>

namespace dbz3::launcher {

struct StageReport {
  int created = 0;
  int failed = 0;
  bool ran = false;
  bool up_to_date = false;
  std::string reason;
};

// campos_iw.py reports missing *optional* games even on success. A player with
// only Budokai 2 can build its stages without either of the other two discs.
inline StageReport ParseStageReport(std::string_view output, int installed, int exit_code) {
  StageReport result;
  result.ran = true;
  int made = 0;
  bool pending_iw = false;
  bool no_iw = false, no_b1 = false, no_b2 = false;
  auto fail = [&](std::string_view why) {
    ++result.failed;
    if (result.reason.empty()) result.reason.assign(why);
  };
  const bool empty = output.empty();
  while (!output.empty()) {
    const auto end = output.find('\n');
    auto line = output.substr(0, end);
    output.remove_prefix(end == std::string_view::npos ? output.size() : end + 1);
    if (line.ends_with('\r')) line.remove_suffix(1);
    constexpr std::string_view prefix = "escenarios: ";
    if (!line.starts_with(prefix)) continue;
    const auto msg = line.substr(prefix.size());
    if (msg.starts_with("creado ")) {
      ++made;
    } else if (msg.starts_with("sin Infinite World en ")) {
      no_iw = true;
    } else if (msg.starts_with("sin Budokai en ")) {
      no_b1 = true;
    } else if (msg.starts_with("sin Budokai 2 en ")) {
      no_b2 = true;
    } else if (msg.starts_with("aviso: no se pueden preparar los campos de IW") ||
               msg.starts_with("sin tareas nuevas; IW pendiente")) {
      if (!pending_iw) fail(msg);
      pending_iw = true;
    } else if (msg.starts_with("fallo ") || msg.starts_with("sin ") || msg.ends_with("omitido, fallo conocido")) {
      fail(msg);
    } else if (msg.starts_with("al dia")) {
      result.up_to_date = true;
    }
  }
  result.created = std::max(installed, made);
  if (!result.failed && exit_code != 0) {
    fail("el conversor termino con error (codigo " + std::to_string(exit_code) + ")");
  } else if (!result.failed && empty) {
    fail("sin salida del conversor (revisa el registro)");
  } else if (!result.failed && no_iw && no_b1 && no_b2 && !made) {
    fail("no se ha encontrado ninguna ISO compatible de B1, B2 o IW");
  }
  if (result.failed) result.up_to_date = false;
  if (result.reason.size() > 180) result.reason.resize(180);
  return result;
}

}  // namespace dbz3::launcher
