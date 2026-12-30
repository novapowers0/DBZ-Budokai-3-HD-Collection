#pragma once
#include <algorithm>
#include <array>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include "modular20.h"
#include "tintes25.h"
#include "../launcher/i18n.h"
#include "../launcher/update_check.h"

namespace dbz3::cac::taller25 {
namespace M = dbz3::cac::mod20;
struct Familia { const char *id, *es, *en; };
inline constexpr Familia familias[] = {
    {"namek","Namekiano","Namekian"}, {"kaioshin","Kaioshin","Kaioshin"},
    {"bioandroide","Bioandroide","Bio-Android"}, {"freezer","Raza del Frío","Frost Race"},
    {"humano","Humano","Human"}, {"androide","Androide","Android"},
    {"saiyan","Saiyan","Saiyan"}, {"demonio","Demonio","Demon"}, {"majin","Majin","Majin"}};
struct Modelo {
  std::string clave, nombre, receta;
  int familia = -1, prioridad = 0, cuerpo = -1;
  bool femenino = false;
  std::vector<std::string> zonas;
};
struct Indice {
  bool presente = false;
  int omitidos = 0;
  std::vector<Modelo> modelos;
  std::set<std::string> retiradas;   // relevos.tsv; incluye vigentes: solo vale si Buscar falla
  const Modelo* Buscar(std::string_view clave) const {
    for (const auto& m : modelos) if (m.clave == clave) return &m;
    return nullptr;
  }
};
inline bool Fila(const std::string& linea, Modelo& m) {
  std::array<std::string,5> c;
  std::istringstream fila(linea);
  for (auto& campo : c) if (!std::getline(fila,campo,'\t') || campo.empty()) return false;
  if (!fila.eof() || !M::ClaveTaller(c[0]) || (c[2]!="m" && c[2]!="f") ||
      c[3].size()>160 || c[3].find_first_not_of(' ')==std::string::npos ||
      std::any_of(c[3].begin(),c[3].end(),[](unsigned char x){return x<32 || x==127;})) return false;
  const auto* fin = c[4].data()+c[4].size();
  auto [pos, error] = std::from_chars(c[4].data(),fin,m.prioridad);
  if (error!=std::errc{} || pos!=fin || m.prioridad<0 || m.prioridad>999) return false;
  for (int i=0; i<int(std::size(familias)); ++i)
    if (c[1]==familias[i].id) m.familia=i;
  m.femenino = c[2]=="f";
  if (m.familia<0 || (m.femenino && (c[1]=="namek" || c[1]=="freezer"))) return false;
  m.clave=c[0]; m.nombre=c[3];
  return true;
}
// Plantillas del taller sin " · " ("Peto granate"): las palabras conocidas se traducen y se giran ("Maroon breastplate");
// los nombres propios se quedan ("Aster aprendiz verde" -> "Aster Green apprentice").
inline std::string NombrePorPalabras(const std::string& nombre) {
  static constexpr std::pair<std::string_view,std::string_view> palabras[] = {
      {"Armadura","armor"},{"Calle","street"},{"Capa","cape"},{"Capucha","hood"},
      {"Cara","face"},{"Cazadora","jacket"},{"Chaleco","vest"},{"Chaquetilla","bolero"},
      {"Dogi","gi"},{"Frac","tailcoat"},{"Gaban","overcoat"},{"Gabardina","trench coat"},
      {"General","general"},{"Habito","robe"},{"Kimono","kimono"},{"Peto","breastplate"},
      {"Piloto","pilot"},{"Ropa","outfit"},{"Tunica","tunic"},{"Cuello","collar"},
      {"Gola","collar"},{"Vigía","watcher"},{"Umbral","threshold"},{"Coraza","armor"},
      {"Abierto","open"},{"Lisa","smooth"},{"Quilla","keel"},{"Ranuras","grooves"},
      {"armadura","armor"},{"calle","street"},{"capa","cape"},{"capucha","hood"},
      {"cazadora","jacket"},{"chaleco","vest"},{"chaquetilla","bolero"},{"dogi","gi"},
      {"frac","tailcoat"},{"gaban","overcoat"},{"gabardina","trench coat"},{"general","general"},
      {"habito","robe"},{"kimono","kimono"},{"peto","breastplate"},{"tunica","tunic"},
      {"jade","jade"},{"obsidiana","obsidian"},{"oro","gold"},{"aprendiz","apprentice"},
      {"verde","green"},{"fusion","fusion"},{"guardian","guardian"},{"supremo","supreme"},
      {"celeste","sky-blue"},{"gris","grey"},{"naranja","orange"},{"azul","blue"},
      {"bosque","forest"},{"luto","mourning"},{"lima","lime"},{"negro","black"},
      {"rojo","red"},{"bruto","brute"},{"maestro","master"},{"noble","noble"},
      {"rival","rival"},{"serena","serene"},{"siniestro","sinister"},{"crema","cream"},
      {"noche","night"},{"oliva","olive"},{"carbon","charcoal"},{"marino","navy"},
      {"tierra","earth"},{"carmin","carmine"},{"marfil","ivory"},{"turquesa","turquoise"},
      {"cielo","sky"},{"teja","terracotta"},{"blanco","white"},{"burdeos","burgundy"},
      {"hueso","bone"},{"acero","steel"},{"esmeralda","emerald"},{"azafran","saffron"},
      {"musgo","moss"},{"granate","maroon"},{"carmesi","crimson"},{"violeta","violet"},
  };
  std::istringstream in(nombre);
  std::string out, grupo;
  auto cerrar=[&] {
    if (grupo.empty()) return;
    if (grupo[0]>='a' && grupo[0]<='z') grupo[0]-=32;
    out+=(out.empty() ? "" : " ")+grupo;
    grupo.clear();
  };
  for (std::string w; in>>w;) {
    const auto* p=std::find_if(std::begin(palabras),std::end(palabras),[&](const auto& x) { return x.first==w; });
    if (p!=std::end(palabras)) { grupo=std::string(p->second)+(grupo.empty() ? "" : " ")+grupo; continue; }
    cerrar();
    out+=(out.empty() ? "" : " ")+w;
  }
  cerrar();
  return out;
}
// Nombre para la pantalla: el propio no se traduce; la variante tras " · ", sí. m.nombre sigue como está en el índice.
inline std::string NombreVisible(const std::string& nombre) {
  static constexpr std::pair<std::string_view,std::string_view> variantes[] = {
      {"Gola","Collar"},
      {"Marea","Tide"},
      {"Vigía","Watcher"},
      {"Guardián","Guardian"},
      {"Aprendiz","Apprentice"},
      {"Aprendiz verde","Green Apprentice"},
      {"Fusión","Fusion"},
      {"Supremo","Supreme"},
      {"Coraza","Armor"},
      {"Corona","Crown"},
      {"Abierto","Open"},
      {"Placa lisa","Smooth Plate"},
      {"Quilla","Keel"},
      {"Ranuras","Grooves"},
      {"Brazal","Armguard"},
      {"Brazales","Armguards"},
      {"Gi ligero","Light Gi"},
      {"Umbral","Threshold"},
      {"Túnica","Tunic"},
      {"Túnica clásica","Classic Tunic"},
  };
  static constexpr std::string_view sep=" · ";
  if (std::string_view(dbz3::i18n::LangCode())=="es") return nombre;
  if (nombre.find(sep)==std::string::npos) return NombrePorPalabras(nombre);
  std::string out;
  for (size_t p=0;;) {
    const size_t q=nombre.find(sep,p);
    std::string_view trozo=std::string_view(nombre).substr(p,q==std::string::npos ? q : q-p);
    if (p) {
      out+=sep;
      std::string color(trozo);   // "Marfil": un color de la tabla de palabras, con mayuscula
      for (const auto& [es,en] : variantes) if (trozo==es) { trozo=en; break; }
      if (trozo==color && color[0]>='A' && color[0]<='Z') {
        color[0]+=32;
        if (const std::string en=NombrePorPalabras(color); en!=color) { out+=en; trozo={}; }
      }
    }
    out+=trozo;
    if (q==std::string::npos) return out;
    p=q+sep.size();
  }
}
// La familia del índice describe el personaje. La del manifiesto describe el banco.
inline std::vector<std::string> Zonas(std::string_view digest) {
  using Perfil=std::pair<std::string_view,std::string_view>;
  static constexpr Perfil perfiles[] = {
#include "tintes25_perfiles.inl"
  };
  const auto it=std::lower_bound(std::begin(perfiles),std::end(perfiles),digest,
      [](const Perfil& p, std::string_view clave){return p.first<clave;});
  if (it==std::end(perfiles) || it->first!=digest) return {};
  std::istringstream nombres{std::string(it->second)};
  std::vector<std::string> zonas;
  for (std::string zona; nombres>>zona;) zonas.push_back(std::move(zona));
  return zonas;
}
inline bool Material(const std::filesystem::path& dir, Modelo& m, bool completo) {
  m.zonas.clear();
  const auto ruta = dir/(m.clave+".txt");
  if (dbz3::launcher::Sha256File(ruta)!=m.clave) return false;
  std::ifstream in(ruta);
  std::string linea, version, familia, nombre, sobra;
  int host=-1;
  if (!std::getline(in,linea)) return false;
  std::istringstream cab(linea);
  if (!(cab>>version>>host>>familia>>m.receta>>nombre) || cab>>sobra ||
      version!="taller20v1" || nombre.size()>96 || M::BuscaEstiloHumano(m.receta)) return false;
  m.cuerpo=M::CuerpoEditor(host,m.receta);
  if (M::Anfitrion(m.cuerpo)!=host || M::Familia(m.cuerpo)!=familia ||
      !M::Para(m.cuerpo,0).Admite(m.receta)) return false;
  unsigned vistas=0;
  while (std::getline(in,linea)) {
    int forma;
    std::string sello;
    std::istringstream fila(linea);
    if (!(fila>>forma>>sello) || fila>>sobra || forma<0 || forma>4 ||
        (vistas & (1u<<forma)) || !M::ClaveTaller(sello)) return false;
    const auto amb=dir/(sello+".amb");
    std::error_code ec;
    if (!std::filesystem::is_regular_file(amb,ec) || !std::filesystem::file_size(amb,ec) || ec ||
        (completo && dbz3::launcher::Sha256File(amb)!=sello)) return false;
    auto zonas=Zonas(sello);
    if (!vistas) m.zonas=std::move(zonas);
    else std::erase_if(m.zonas,[&](const std::string& zona) {
      return std::find(zonas.begin(),zonas.end(),zona)==zonas.end();
    });
    vistas|=1u<<forma;
  }
  return in.eof() && (vistas&1u);
}
inline Indice Leer(const std::filesystem::path& dir) {
  Indice out;
  std::ifstream in(dir/"taller25.tsv");
  if (!in) return out;
  out.presente=true;
  std::set<std::string> claves;
  std::string linea;
  std::ifstream viejos(dir/"relevos.tsv");
  while (std::getline(viejos,linea)) out.retiradas.insert(linea.substr(0,64));
  while (std::getline(in,linea)) {
    Modelo m;
    if (!Fila(linea,m) || !claves.insert(m.clave).second || !Material(dir,m,false)) {
      ++out.omitidos;
      continue;
    }
    out.modelos.push_back(std::move(m));
  }
  std::stable_sort(out.modelos.begin(),out.modelos.end(),[](const auto& a, const auto& b){
    return a.prioridad<b.prioridad;
  });
  return out;
}
// Una entrega que rehace las mallas cambia todas las claves y el héroe guardado seguía con el modelo retirado.
// relevos.tsv guarda las filas publicadas (mismo formato que taller25.tsv): clave retirada -> modelo de hoy con ese nombre.
// Solo cambia si la receta y el cuerpo son los de la ficha; los tintes pasan con ella.
inline bool Releva(const std::filesystem::path& dir, int cuerpo, std::string& vinculo, std::string& tintes) {
  if (!M::VinculoTaller(vinculo)) return false;
  const std::string clave=vinculo.substr(0,64);
  std::string dato, linea;   // "\tfamilia\tsexo\tnombre\t"
  const auto datos=[](const std::string& l) { return l.substr(64,l.rfind('\t')-63); };
  std::ifstream viejos(dir/"relevos.tsv");
  while (dato.empty() && std::getline(viejos,linea)) if (linea.size()>66 && linea.starts_with(clave)) dato=datos(linea);
  if (dato.empty()) return false;
  std::string nueva;
  std::ifstream hoy(dir/"taller25.tsv");
  while (std::getline(hoy,linea)) {
    if (linea.starts_with(clave)) return false;   // sigue en vigor
    if (linea.size()>66 && datos(linea)==dato) nueva=linea.substr(0,64);
  }
  Modelo m;
  m.clave=nueva;
  if (!M::ClaveTaller(nueva) || !Material(dir,m,false) || m.receta!=std::string_view(vinculo).substr(65) || m.cuerpo!=cuerpo) return false;
  vinculo.replace(0,64,nueva);
  if (tintes.starts_with(clave)) tintes.replace(0,64,nueva);
  return true;
}
}  // namespace dbz3::cac::taller25
