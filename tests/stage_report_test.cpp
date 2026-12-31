// Test the converter's text protocol without any game files.
#include "../src/launcher/stage_report.h"

#include <cstdio>
#include <string>

#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #test); return 1; } } while (0)

int main() {
  using dbz3::launcher::ParseStageReport;
  // With only B2 selected there is a separate "sin Budokai" line for each B1 stage.
  const std::string b2 =
      "escenarios: sin Infinite World en PS2 (campos de IW: nada que hacer)\r\n"
      "escenarios: sin Budokai en PS2\r\nescenarios: sin Budokai en PS2\r\n";
  auto made = ParseStageReport(b2 + "escenarios: creado Calle de la ciudad B2 (7330592 B)\r\n", 8, 0);
  CHECK(made.ran && made.created == 8 && made.failed == 0 && made.reason.empty());
  auto current = ParseStageReport(b2 + "escenarios: al dia", 8, 0);
  CHECK(current.up_to_date && current.created == 8 && current.failed == 0);
  auto none = ParseStageReport(b2 + "escenarios: sin Budokai 2 en PS2\nescenarios: al dia\n", 0, 0);
  CHECK(none.failed == 1 && !none.up_to_date && !none.reason.empty());
  auto iw = ParseStageReport("escenarios: sin Budokai en PS2\nescenarios: sin Budokai 2 en PS2\n"
                             "escenarios: creado Campo IW 900\n", 1, 0);
  CHECK(iw.failed == 0 && iw.created == 1);
  auto partial = ParseStageReport(b2 + "escenarios: fallo b2 7: espacio\nescenarios: fallo b2 8: datos\n", 6, 0);
  CHECK(partial.failed == 2 && partial.reason == "fallo b2 7: espacio" && partial.created == 6);
  auto pending = ParseStageReport("escenarios: aviso: no se pueden preparar los campos de IW: error\n"
                                  "escenarios: sin tareas nuevas; IW pendiente\n", 8, 0);
  CHECK(pending.failed == 1 && !pending.up_to_date);
  auto skipped = ParseStageReport("escenarios: b2 8 omitido, fallo conocido\nescenarios: al dia\n", 7, 0);
  CHECK(skipped.failed == 1 && !skipped.up_to_date);
  CHECK(ParseStageReport("escenarios: sin acceso al disco", 0, 0).failed == 1);
  CHECK(ParseStageReport("escenarios: al dia", 8, 1).failed == 1);
  CHECK(ParseStageReport("", 0, 0).failed == 1);
  std::puts("Stage report OK");
}
