// clang-cl /std:c++20 /EHsc /DDBZ3_VESTUARIO_TEST vestuario_test.cpp ..\src\cac\vestuario.cpp
#undef NDEBUG
#include <cassert>
#include <chrono>
#include <cstdio>
#include "../src/cac/vestuario.h"
#include "../src/cac/modular20.h"
using namespace dbz3::vestuario;

static void ProbarModeloPropio() {
  namespace M = dbz3::cac::mod20;
  M::Catalogo c;
  c.menu = 10;
  c.familia = "humano";
  for (auto& grupo : c.grupos) grupo.push_back({"uno", "Uno", "One"});
  c.grupos[M::Cabeza] = {{"ninguno", "Rapado", "Shaved"}, {"oleaje", "Oleaje", "Wave"}, {"ascua", "Ascua", "Ember"},
                          {"ninguno_roca", "Rapado", "Shaved"}, {"oleaje_roca", "Oleaje", "Wave"}, {"ascua_roca", "Ascua", "Ember"}};
  c.grupos[M::Expresion] = {{"0", "Atento", "Alert"}, {"1", "Grito", "Shout"}};
  dbz3::cac::Heroe h{};
  h.vestuario = "torso:ronda";
  M::VestuarioModelo modelo;
  assert(!modelo.Preparar(c, h));
  h.mod20 = c.Codigo(c.Base());
  assert(modelo.Preparar(c, h));
  assert(modelo.cabeza.piezas.size() == 3 && !modelo.cabeza.tinte);
  assert(modelo.rostro.piezas.size() == 2 && modelo.rostro.tinte && modelo.rostro.iris);
  assert(modelo.cola.piezas.empty() && modelo.expresion.piezas.at(1).en == "Shout");
  h.mod20 = modelo.rostro.piezas.at(1).id;
  assert(modelo.Preparar(c, h) && modelo.rostro.actual == 1);
  h.mod20 = modelo.cabeza.piezas.at(2).id;
  assert(modelo.Preparar(c, h) && modelo.rostro.actual == 1 && modelo.cabeza.actual == 2);
  assert(modelo.cabeza.tinte && !modelo.cabeza.iris && modelo.cabeza.piezas.at(2).en == "Ember");
  h.mod20 = modelo.expresion.piezas.at(1).id;
  auto esperado = c.Base();
  esperado[M::Cabeza] = "ascua_roca";
  esperado[M::Expresion] = "1";
  assert(c.Codigo(esperado) == h.mod20 && h.vestuario == "torso:ronda");
  c.grupos[M::Cola].push_back({"doble", "Doble", "Double"});
  assert(modelo.Preparar(c, h) && modelo.cola.piezas.size() == 2 && !modelo.cola.tinte);
  h.taller20 = std::string(64, 'c') + ":" + h.mod20;
  assert(modelo.Preparar(c, h) && modelo.cabeza.piezas.empty() && modelo.rostro.piezas.empty());
  assert(modelo.expresion.piezas.empty() && modelo.cola.piezas.empty());
  h.taller20.clear();
  c.menu = 35;
  assert(modelo.Preparar(c, h) && modelo.cabeza.tinte && modelo.cabeza.iris && modelo.rostro.piezas.empty());
  h.cac100 = "otro";
  assert(!modelo.Preparar(c, h) && modelo.cabeza.piezas.empty());
  h.cac100.clear();
  h.mod20 = "incompleta";
  assert(!modelo.Preparar(c, h));
}

int main() {
  ProbarModeloPropio();
  namespace fs = std::filesystem;
  const auto inicio = fs::current_path();
  const auto ensayo = fs::temp_directory_path() / ("dbz3_vestuario_" + std::to_string(
      std::chrono::steady_clock::now().time_since_epoch().count()));
  assert(fs::create_directory(ensayo));
  fs::current_path(ensayo);
  { std::ofstream o("vestuario_cat.toml", std::ios::binary);
    o << "[[pieza]]\nid=\"ronda\"\nzona=\"torso\"\nnombre=[\"Chaleco\",\"Vest\"]\ncuerpos=[0,7]\ncanales=[\"Chaleco\",\"Camiseta\"]\n"
         "[[pieza]]\nid=\"mala id\"\nzona=\"torso\"\nnombre=\"x\"\n[[pieza]]\nid=\"b\"\nzona=\"nada\"\nnombre=\"x\"\n"; }
  assert(Limpio("torso:ronda:3x,0,20") == "torso:ronda");
  assert(Limpio("torso:ronda:9999999999999999999999,0,20") == "torso:ronda");
  assert(Limpio("torso:ronda:1x*3,0,20") == "torso:ronda");
  const std::string e = "torso:ronda:120,10,0/0,0,0~1*120,0,20/0,0,0+piernas:ronda";
  assert(Limpio(e) == e);
  assert(Limpio("piernas:a+torso:b") == "torso:b+piernas:a");        // orden fijo
  assert(Limpio("") == "" && Limpio("torso") == "" && Limpio("torso:../x") == "" && Limpio(";cuerpo=3") == "");
  assert(Limpio("torso:a:999,1,1") == "torso:a:360,1,1" && Limpio("torso:a:1,2") == "torso:a" && Limpio("torso:a:0,0,0") == "torso:a");
  assert(Disponible(0) && !Disponible(3));
  assert(Activo() && Piezas(kTorso, 0).size() == 1 && Piezas(kTorso, 3).empty() && Piezas(kPies, 0).empty());
  std::string v; Poner(v, kTorso, "ronda"); assert(v == "torso:ronda" && Puesta(v, kTorso) && !Puesta(v, kPies));
  assert(Puesta(v, kTorso)->nombre[6] == "Vest");
  PonerColor(v, kTorso, 1, 0, {10, 20, 30}); assert(v == "torso:ronda:0,0,0/10,20,30");
  assert(Color(v, kTorso, 1, 2).v == 30);                             // hereda
  PonerColor(v, kTorso, 0, 2, {5, 0, 0}); assert(Color(v, kTorso, 0, 0).h == 0 && Color(v, kTorso, 0, 2).h == 5 && Color(v, kTorso, 1, 2).s == 20);
  const std::string antes = v; Poner(v, kTorso, "ronda"); assert(v == antes); Poner(v, kTorso, ""); assert(v.empty());
  assert(GuardarConjunto("Mi \"chaleco\"", antes) && Conjuntos(0).size() == 1 && Conjuntos(0)[0].vestuario == antes);
  assert(LeerConjuntos(Doc("vestuario_user.toml"), true).at(0).nombre[0] == "Mi \"chaleco\"");
  assert(!GuardarConjunto("", antes) && BorrarConjunto(0) && !BorrarConjunto(0) && Conjuntos(0).empty());
  // Sólo el nombre cambia. El orden, las prendas y los colores se conservan.
  assert(GuardarConjunto("Uno", antes));
  assert(GuardarConjunto("Dos", "torso:viento"));
  assert(!GuardarConjunto("Dos", antes));
  assert(!RenombrarConjunto(0, "Dos") && !RenombrarConjunto(-1, "Uno"));
  assert(!RenombrarConjunto(0, std::string(49, 'a')));
  assert(Conjuntos(0).at(0).nombre[0] == "Uno");
  assert(RenombrarConjunto(0, "Español 日本語"));
  auto lista = LeerConjuntos(Doc("vestuario_user.toml"), true);
  assert(lista.size() == 2 && lista[0].nombre[0] == "Español 日本語" && lista[0].vestuario == antes);
  assert(lista[1].nombre[0] == "Dos" && lista[1].vestuario == "torso:viento");
  auto previa = LeerConjuntos(Doc("vestuario_user.toml.bak"), true);
  assert(previa.size() == 2 && previa[0].nombre[0] == "Uno" && previa[1].nombre[0] == "Dos");
  // Un respaldo que no se puede publicar deja intactos el archivo y la vista.
  fs::rename("vestuario_user.toml.bak", "copia");
  assert(fs::create_directory("vestuario_user.toml.bak"));
  assert(!BorrarConjunto(0) && !RenombrarConjunto(1, "Tres"));
  assert(Conjuntos(0).size() == 2 && Conjuntos(0)[1].nombre[0] == "Dos");
  assert(LeerConjuntos(Doc("vestuario_user.toml"), true)[1].nombre[0] == "Dos");
  fs::remove("vestuario_user.toml.bak");
  fs::rename("copia", "vestuario_user.toml.bak");
  // Si el archivo se cambia desde fuera, no se pisa al guardar desde este menú.
  fs::rename("vestuario_user.toml", "guardado");
  { std::ofstream o("vestuario_user.toml"); o << "conjunto = []\n"; }
  assert(!BorrarConjunto(0) && fs::file_size("vestuario_user.toml") <= 16);
  fs::remove("vestuario_user.toml");
  fs::rename("guardado", "vestuario_user.toml");
  for (int i = 2; i < int(kMaxConjuntos); ++i) assert(GuardarConjunto("C" + std::to_string(i), antes));
  assert(!GuardarConjunto("Otro", antes) && Conjuntos(0).size() == kMaxConjuntos);
  assert(RenombrarConjunto(11, "Último") && Conjuntos(0)[11].nombre[0] == "Último");
  { std::ofstream o("vestuario_user.toml.bak", std::ios::binary);
    std::ifstream i("vestuario_user.toml", std::ios::binary); o << i.rdbuf(); }
  { std::ofstream o("vestuario_user.toml"); o << "[[conjun"; }
  assert(RenombrarConjunto(11, "Recuperado"));
  assert(LeerConjuntos(Doc("vestuario_user.toml.bak"), true)[11].nombre[0] == "Último");
  assert(LeerConjuntos(Doc("vestuario_user.toml"), true)[11].nombre[0] == "Recuperado");
  bool roto = false;
  for (const auto& f : fs::directory_iterator(ensayo))
    if (f.path().filename().string().starts_with("vestuario_user.toml.roto.")) roto = true;
  assert(roto);
  fs::current_path(inicio);
  fs::remove_all(ensayo);
  std::puts("vestuario_test OK");
}
