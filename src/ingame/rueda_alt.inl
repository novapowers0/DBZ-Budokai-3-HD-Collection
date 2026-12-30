// Selección local opcional. Se incluye al final de tagteam_panel.cpp para compartir
// los nombres localizados, las formas y el equipo que recibirá el combate.
#include "../rueda_catalogo.h"
#include "../rueda_sagas.h"
#include "rueda_alt_arte.inl"
#include <algorithm>
#include <random>

// Secciones por saga sobre la rejilla (LB/RB). Apagado = una sola lista por paginas.
REXCVAR_DEFINE_BOOL(dbz3_rueda_sagas, true, "DBZ3/Mods", "Rejilla por sagas | Grid by saga");

namespace dbz3::ingame::rueda_alt {
namespace {
constexpr int columnas = 8, por_pagina = columnas*6;
constexpr int aleatorio = -2; // casilla de acción, nunca un ID guest
constexpr int Vuelta(int p, int delta, int n) { return (p + n + delta % n) % n; }
constexpr int NumPaginas(int n) { return n ? (n-1)/por_pagina+1 : 1; }
constexpr int Navegar(int pos, uint32_t b, int n) {
  if (n <= 1) return 0;
  if (b & (kRosterPrevPage|kRosterNextPage)) {
    const int p=Vuelta(pos/por_pagina,b&kRosterPrevPage?-1:1,NumPaginas(n));
    return std::min(n-1,p*por_pagina+pos%por_pagina);
  }
  // Al subir o bajar, respetar la columna incluso en una última fila corta.
  if (b & kUp) return pos>=columnas ? pos-columnas : pos+((n-1-pos)/columnas)*columnas;
  if (b & kDown) return pos+columnas<n ? pos+columnas : pos%columnas;
  if (b & 12) return Vuelta(pos,b&4?-1:1,n);
  return pos;
}
static_assert(NumPaginas(1001)==21 && Navegar(0,kRosterPrevPage,1001)==960 &&
              Navegar(959,kRosterNextPage,1001)==1000 && Navegar(1000,8,1001)==0);
static_assert(NumPaginas(301)==7 && Navegar(287,kRosterNextPage,301)==300);
static_assert([] {
  for (int n : {0,1,7,8,9,47,48,49,301,1001}) {
    for (int i=0; i<n; ++i) {
      const auto abajo=Navegar(i,kDown,n), derecha=Navegar(i,8,n);
      if (abajo>=n || abajo%columnas!=i%columnas || Navegar(abajo,kUp,n)!=i ||
          derecha>=n || Navegar(derecha,4,n)!=i) return false;
    }
  }
  return Navegar(0,kUp,0)==0;
}());
constexpr uint32_t inicio = 16, azar = 32;
constexpr char letras[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
constexpr int caras[] = {50,51,52,53,54,45,42,35,44,43,40,41,49,48,47,46,25,27,36,37,39,34,
                          -1,-1,-1,-1,-1,38,30,32,33,-1,15,16,17,18,19,26,31,22,28,29,21,20};

std::string Normalizar(const std::string& nombre) {
  std::string s;
  for (size_t i = 0; i < nombre.size(); ++i) {
    unsigned c = uint8_t(nombre[i]);
    if (c == 0xc3 && i + 1 < nombre.size()) {
      const int acento = uint8_t(nombre[++i]) | 32;
      if (acento >= 160 && acento <= 165) c = 'A';
      else if (acento >= 168 && acento <= 171) c = 'E';
      else if (acento >= 172 && acento <= 175) c = 'I';
      else if (acento == 177) c = 'N';
      else if (acento >= 178 && acento <= 182) c = 'O';
      else if (acento >= 185 && acento <= 188) c = 'U';
    }
    if (c >= 'a' && c <= 'z') c -= 32;
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) s += char(c);
  }
  return s;
}

const char* Saga(int id) {
  switch (id) {
    case 1: return "Dragon Ball";
    case 20: case 21: case 27: return "Namek";
    case 3: case 8: case 28: case 29: case 30: case 32: case 33: case 43: return "Cell";
    case 4: case 5: case 6: case 9: case 14: case 15: case 16: case 17:
    case 34: case 35: case 36: case 37: return "Majin Buu";
    case 38: case 39: case 40: return T::T("Películas", "Movies");
    case 41: return "GT";
    default: return "Saiyan";
  }
}

// Orden del selector por saga, familia y variante. Las centenas separan los
// grupos del stick derecho. Usamos claves del montaje, nunca el nombre traducido
// ni los ID dinámicos, que cambian al añadir mods.
constexpr int kSinFamilia = 9900, kPrimerDragon = 300;
struct Incorporacion { std::string_view mod; int saga, orden; };
static constexpr Incorporacion incorporaciones[] = {
  {"fab_kls00_231", reparto::kClasico, 104},
  {"fab_ymc40_228", reparto::kClasico, 105},
  {"fab_tmb00_221", reparto::kClasico, 303},
  {"fab_bus02_229", reparto::kBu, 506},
  {"fab_bus03_230", reparto::kBu, 507},
  {"fab_bdo_236", reparto::kPelis, 603},
  {"fab_bjn_240", reparto::kPelis, 604},
  {"fab_gka_268", reparto::kPelis, 605},
  {"fab_amd_226", reparto::kPelis, 303},
  {"fab_kko_293", reparto::kPelis, 304},
  {"fab_diz_260", reparto::kPelis, 305},
  {"fab_lzn_298", reparto::kPelis, 306},
  {"fab_agl_225", reparto::kPelis, 309},
  {"fab_mdm_299", reparto::kPelis, 310},
  {"fab_ddb_259", reparto::kPelis, 311},
  {"fab_avo00_218", reparto::kPelis, 900},
  {"fab_cad00_219", reparto::kPelis, 901},
  {"fab_aca00_220", reparto::kPelis, 902},
  {"fab_nmz00_222", reparto::kXeno, 600},
  {"fab_nmm00_223", reparto::kXeno, 601},
  {"fab_nmj00_224", reparto::kXeno, 602},
  {"fab_hf7_200", reparto::kGt, 215},
  {"fab_vby_201", reparto::kGt, 204},
  {"fab_sby_202", reparto::kGt, 205},
  {"fab_bys_203", reparto::kGt, 203},
  {"fab_tby_204", reparto::kGt, 207},
  {"fab_hby_205", reparto::kGt, 208},
  {"fab_jby_206", reparto::kGt, 209},
  {"fab_gtg_207", reparto::kGt, 107},
  {"fab_tgt_208", reparto::kGt, 108},
  {"fab_dcm_209", reparto::kGt, 202},
  {"fab_moc_210", reparto::kGt, 200},
  {"fab_muc_211", reparto::kGt, 201},
  {"fab_bon_212", reparto::kGt, 210},
};
int OrdenFicha(int id, std::string_view mod) {
  for (const auto& e : incorporaciones) if (mod == e.mod) return e.orden;
  if (mod.empty()) {
    constexpr int nativos[] = {
      100, 100, 101, 100, 100, 102, 200, 102,
      101, 201, 200, 201, 202, 203, 203, 204,
      300, 700, 300, 301, 500, 501, 0, 0,
      0, 0, 0, 600, 200, 201, 202, 0,
      204, 300, 500, 502, 504, 404, 400, 100,
      600, 307, 302, 302,
    };
    return unsigned(id)<std::size(nativos) && nativos[id] ? nativos[id] : kSinFamilia;
  }
  struct Extra { std::string_view mod; int orden; };
  static constexpr Extra extras[] = {
    // Clasico
    {"fab_blm_112", 101}, {"fab_mai_172", 102}, {"fab_arl_170", 103},
    {"sdbh_muten_roshi", 200}, {"fab_jkc_153", 201}, {"COZ", 202},
    {"fab_tur_162", 203},
    {"TPI", 300}, {"sdbh_v2_cyborg_tao", 301}, {"sdbh_piccolo_daimaku", 302},
    // Saiyan
    {"sdbh_vegeta_super", 103}, {"vis_iw_vegeta_saiyan", 104}, {"fab_vgk_189", 105},
    {"fab_ner_190", 204},
    {"sdbh_cui", 400}, {"sdbh_v2_dodoria", 401}, {"sdbh_v2_zarbon", 402},
    {"GRD", 502}, {"JES", 503},
    {"CLD", 601},
    // Cell
    {"G19", 203},
    {"sdbh_v2_cell_sdbh", 301},
    // Bu
    {"sdbh_v2_gohan_adulto", 101}, {"sdbh_gran_saiyaman_2", 103}, {"fab_gs3_147", 104},
    {"fab_gs4_148", 105},
    {"sdbh_trunks_super_fab", 202},
    {"sdbh_kibito", 301},
    {"fab_bib_171", 400}, {"fab_bab_105", 401}, {"SPP", 402},
    {"fab_pui_166", 403},
    {"sdbh_evil_buu_gris", 501}, {"sdbh_super_buu", 503}, {"sdbh_evil_buu", 505},
    {"bu_abs_goku", 600}, {"nova_bu_vegeta", 601}, {"bu_abs_trunks", 602},
    {"bu_abs_krilin", 603}, {"nova_bu_tenyam", 604}, {"bu_abs_a18", 605},
    {"bu_abs_bardock", 606}, {"bu_abs_dabra", 607}, {"nova_bu_cell", 608},
    {"nova_bu_freeza", 609},
    // Pelis
    {"sdbh_bardock_ssj", 101}, {"fab_bgn_127", 102}, {"sdbh_v2_chilled", 103},
    {"GHF", 200}, {"port_gohan_futuro", 201},
    {"GJR", 300}, {"fab_gas_126", 301}, {"TLS", 302},
    {"sdbh_slug", 308},
    {"sdbh_v2_cooler_metal", 401},
    {"G13", 500}, {"sdbh_super_android_13", 501}, {"G14", 502},
    {"G15", 503},
    {"BJK", 601}, {"sdbh_v2_zangya", 602},
    {"sdbh_pikkon", 700}, {"sdbh_king_piccolo", 701}, {"sdbh_super_janemba", 702},
    {"TAP", 800}, {"fab_hoi_152", 801}, {"sdbh_hatchiyack", 802},
    // Gt
    {"sdbh_goku_super", 100}, {"imp_iw_goku_gt", 101}, {"sdbh_pan_gt", 102},
    {"imp_iw_vegeta_gt", 103}, {"sdbh_gohan_gt", 104}, {"sdbh_gohan_gt_baby", 105},
    {"UBL", 106},
    {"sdbh_super_baby_2", 206}, {"imp_iw_super17", 216},
    {"sdbh_shenron_1", 300}, {"sdbh_shenron_2", 301}, {"SD3", 302},
    {"SD4", 303}, {"sdbh_shenron_5", 304}, {"sdbh_shenron_6", 305},
    {"sdbh_shenron_7", 306},
    // Super
    {"sdbh_goku_super_gok", 100}, {"TRF_v3", 101}, {"sdbh_krillin_super", 102},
    {"sdbh_tenshinhan_super", 103}, {"sdbh_a17_super", 104}, {"sdbh_android_18_super", 105},
    {"sdbh_v2_jaco", 106},
    {"sdbh_beerus", 200}, {"sdbh_whis", 201}, {"sdbh_champa", 202},
    {"sdbh_vados", 203}, {"fab_rum_167", 204}, {"fab_mrk_160", 205},
    {"sdbh_v2_golden_freezer", 300}, {"sdbh_frost", 301},
    {"vis_sdbh_goku_black", 400}, {"sdbh_zamasu", 401},
    {"sdbh_hit", 500}, {"sdbh_cabba", 501}, {"sdbh_caulifla", 502},
    {"sdbh_kale", 503},
    {"sdbh_bergamo", 600}, {"sdbh_jiren", 601}, {"sdbh_toppo_fix", 602},
    {"sdbh_dyspo", 603},
    {"sdbh_broly_super", 700}, {"fab_cli_115", 701},
    // Xeno
    {"sdbh_goku_xeno_gko", 100}, {"sdbh_vgo_rescate", 101}, {"sdbh_gohan_xeno", 102},
    {"sdbh_trunks_xeno", 103}, {"sdbh_goku_xeno", 104}, {"sdbh_bardock_xeno", 105},
    {"sdbh_a17_heroes", 200}, {"sdbh_a21", 201}, {"sdbh_v2_cell_x", 202},
    {"sdbh_clx_rescate", 300}, {"sdbh_v2_cooler_metal_xeno", 301}, {"sdbh_v2_dabura_xeno", 302},
    {"sdbh_janemba_xeno", 303},
    {"sdbh_towa", 400}, {"sdbh_mira", 401}, {"sdbh_demigra", 402},
    {"sdbh_fuu_rescate", 403}, {"sdbh_sla_rescate", 404}, {"sdbh_cumber_rescate", 405},
    {"sdbh_hearts_rescate", 406},
    // Fusion
    {"kit1572_vegetto", 100}, {"sdbh_vegito_v3", 101}, {"sdbh_vegito_xeno", 102},
    {"sdbh_bgt_rescate", 200}, {"sdbh_ggo_rescate", 201},
    {"kit1572_gotenks", 300}, {"vis_b2_fat_gotenks", 301}, {"vis_b2_ghost_gotenks", 302},
    {"sdbh_gogeta_xeno", 303},
    {"sdbh_kefla", 400}, {"sdbh_zamasu_fusion", 401},
    {"ex20_celluza", 500}, {"ex_barlot", 501}, {"karoly_ex", 502},
    {"vegenks_ex", 503}, {"sdbh_vegeks_xeno", 504},
    // Cac
    {"heroe_xv2_hum", 100}, {"heroe_xv2_nmc", 101},
  };
  for (const auto& e : extras) if (mod == e.mod) return e.orden;
  return kSinFamilia;
}

struct Ficha {
  int id, pagina;
  std::string nombre, mod, origen, saga, indice;
  Icono rotulo{};
  Icono icono{};
  int cap = 0;  // reparto::Saga (solo con dbz3_rueda_sagas)
  bool rotulo_traducido = false;
  int orden = kSinFamilia;
};
enum class Vista { Rejilla, Filtros, Buscar };
struct Catalogo {
  std::vector<Ficha> lista;
  std::unordered_map<int,int> por_id;
  std::vector<int> visibles;
  std::set<int> favoritos;
  std::vector<std::string> sagas, origenes;
  uint64_t mascara = 0;
  bool admite_extras=false;
  std::string idioma, texto, anterior;
  int id_anterior = -1;
  int pos = 0, filtro = 0, saga = 0, origen = 0, tipo = 0, tecla = 0;
  bool solo_fav = false, leidos = false, por_sagas = false;
  Vista vista = Vista::Rejilla;
  const Ficha* Actual() const { return visibles.empty() ? nullptr : &lista[visibles[pos]]; }
  const Ficha* Id(int id) const {
    auto it=por_id.find(id);
    return it==por_id.end()?nullptr:&lista[it->second];
  }
  int Paginas() const { return NumPaginas(int(visibles.size())); }
  int Total() const { return visibles.empty()?0:int(visibles.size())-1; }
  void AbrirBuscador() {
    anterior=texto;
    id_anterior=Actual() ? Actual()->id : -1;
    vista=Vista::Buscar;
  }
  // Pestanas: 0 Todos, 1 Favoritos, 2.. sagas presentes (sagas[1..]).
  int Pestana() const { return solo_fav ? 1 : saga ? saga+1 : 0; }
  int Vecina(int delta) const {
    uint32_t llenas=~0u;
    if (std::none_of(favoritos.begin(),favoritos.end(),[&](int id){ return por_id.count(id); })) llenas&=~2u;
    return reparto::Pestana(Pestana(),delta,int(sagas.size())+1,llenas);
  }
  std::string Rotulo(int k) const {
    return k==0 ? T::T("Todos","All") : k==1 ? T::T("Favoritos","Favorites") : sagas[k-1];
  }
  void CambiarPestana(int delta) {
    const int id=Actual() ? Actual()->id : -1, k=Vecina(delta);
    solo_fav=k==1; saga=k>1?k-1:0; FiltrarLista(id);
  }
  // Stick derecho: saga siguiente en Todos/Favoritos; familia siguiente dentro de una saga.
  void Saltar(int delta) {
    pos=reparto::Salto(pos,delta,int(visibles.size()),[&](int i) {
      const auto& f=lista[visibles[i]];
      return saga && !solo_fav ? f.orden/100 : f.cap;
    });
  }
  void FiltrarLista(int preferido = -1) {
    visibles.clear(); pos = 0;
    if (lista.empty()) return;
    visibles.push_back(0);
    for (int k = 1; k < int(lista.size()); ++k) {
      const auto& f = lista[k];
      if ((solo_fav && !favoritos.count(f.id)) || (tipo == 1 && !f.mod.empty()) || (tipo == 2 && f.mod.empty()) ||
          (saga && f.saga != sagas[saga]) || (origen && f.origen != origenes[origen]) ||
          (!texto.empty() && f.indice.find(texto) == std::string::npos)) continue;
      if (f.id == preferido) pos = int(visibles.size());
      visibles.push_back(k);
    }
    if (visibles.size()==1) visibles.clear();
    else if (!pos && preferido!=aleatorio) pos=1;
  }
  void Abrir(const Rueda& r) {
    vista = Vista::Rejilla;
    if (mascara != r.nativos || admite_extras!=r.admite_extras || lista.empty() || idioma != T::LangCode() ||
        por_sagas != REXCVAR_GET(dbz3_rueda_sagas)) {
      por_sagas=REXCVAR_GET(dbz3_rueda_sagas);
      admite_extras=r.admite_extras;
      mascara = r.nativos; idioma = T::LangCode(); lista.clear();
      lista.reserve(1 + std::size(kFighters) + roster::WheelExtras().size());
      lista.push_back({aleatorio,-1,T::T("Aleatorio","Random"),{},{},{},{}});
      for (const auto& n : kFighters) if (mascara & (1ull << n.id))
        lista.push_back({n.id, -1, Name(n.id), {}, "B3 HD", Saga(n.id), {}});
      // Orden de las ocho tiras de caras del montaje aprobado.
      auto orden_cara=[](int id) {
        const int c=caras[id];
        return c<25 ? c+15 : (10-c/5)*5+c%5;
      };
      std::sort(lista.begin()+1,lista.end(),[&](const Ficha& a,const Ficha& b){return orden_cara(a.id)<orden_cara(b.id);});
      if (admite_extras) for (const auto& m : roster::WheelExtras()) {
        const auto fuente = m.origin.empty() ? std::string("Mods") : m.origin;
        lista.push_back({m.id, m.page, roster::NombreLocalizado(m.name), m.mod.empty() ? "_roster" : m.mod, fuente, fuente, {}});
        std::copy_n(m.cell.icon, 5, lista.back().icono.begin());
        std::copy_n(m.cell.name, 5, lista.back().rotulo.begin());
        lista.back().rotulo_traducido = idioma != "en" && lista.back().nombre != m.name;
      }
      uint32_t presentes=0;
      if (por_sagas) {
        for (int i=1;i<int(lista.size());++i) {
          auto& f=lista[i];
          // Los nativos no llevan mod; las altas sin carpeta declarada quedan como "_roster" (Otros).
          f.cap=f.mod.empty() ? reparto::DeNativo(f.id) : reparto::DeMod(f.mod);
          for (const auto& e : incorporaciones) if (f.mod==e.mod) { f.cap=e.saga; break; }
          f.orden=OrdenFicha(f.id,f.mod);
          // Las absorciones locales llegaron después de la tabla de sagas.
          if (f.cap==reparto::kOtros && f.orden!=kSinFamilia &&
              (f.mod.starts_with("bu_abs_") || f.mod.starts_with("nova_bu_"))) f.cap=reparto::kBu;
          f.saga=T::T(reparto::kRotulos[size_t(f.cap)].es,reparto::kRotulos[size_t(f.cap)].en);
          presentes|=1u<<f.cap;
        }
        for (auto& f:lista) f.indice=Normalizar(f.nombre);
        std::stable_sort(lista.begin()+1,lista.end(),[](const Ficha& a,const Ficha& b) {
          if (a.cap!=b.cap) return a.cap<b.cap;
          if (a.orden!=b.orden) return a.orden<b.orden;
          return a.indice<b.indice;
        });
      }
      std::set<std::string> grupos, fuentes;
      por_id.clear();
      for (int i=1;i<int(lista.size());++i) {
        auto& f=lista[i]; por_id[f.id]=i;
        if (!por_sagas) grupos.insert(f.saga);
        fuentes.insert(f.origen);
        // CELL busca nombres, no todos los luchadores de la saga homónima.
        // Por sagas, el nombre ya se ha normalizado para ordenar.
        if (!por_sagas) f.indice = Normalizar(f.nombre);
        f.indice.append(" ").append(Normalizar(f.origen))
                .append(" ").append(Normalizar(f.mod))
                .append(" ").append(std::to_string(f.id));
        // Los siete dragones se buscan juntos en cualquier idioma. Omega
        // conserva su propia casilla, como variante final tras las siete.
        const int estrella=(por_sagas ? f.orden : OrdenFicha(f.id,f.mod))-kPrimerDragon+1;
        if (estrella>=1 && estrella<=7 && !f.mod.empty() && (por_sagas ? f.cap : reparto::DeMod(f.mod))==reparto::kGt)
          f.indice+=" DRAGONESOSCUROS DRAGONESMALIGNOS SHADOWDRAGONS EVILDRAGONS SHENRON DRAGON"+std::to_string(estrella);
      }
      sagas = {T::T("Todas", "All")}; origenes = {T::T("Todos", "All")};
      if (por_sagas) {  // en el orden de las pestanas, no alfabetico
        for (int k=0;k<reparto::kNumSagas;++k)
          if (presentes>>k&1) sagas.push_back(T::T(reparto::kRotulos[size_t(k)].es,reparto::kRotulos[size_t(k)].en));
      } else sagas.insert(sagas.end(), grupos.begin(), grupos.end());
      origenes.insert(origenes.end(), fuentes.begin(), fuentes.end());
    }
    tipo = origen = saga = filtro = 0; solo_fav = false; texto.clear(); FiltrarLista(r.id);
  }
  void Favorito(int id, Retratos& arte) {
    if (!leidos) return;
    if (!favoritos.erase(id)) favoritos.insert(id);
    arte.Guardar(favoritos);
    if (solo_fav) {
      const auto anterior_pos = pos;
      FiltrarLista();
      if (!visibles.empty()) pos = std::min(int(visibles.size())-1, anterior_pos);
    }
  }
};

struct Lienzo {
  ImDrawList* dl;
  S::Area a;
  float cx, top;
  ImVec2 P(float x, float y) const { return a.At(cx+x, top+y); }
  bool Sobre(float x, float y, float w, float h) const {
    return ImGui::IsMouseHoveringRect(P(x-w/2,y-h/2), P(x+w/2,y+h/2), false);
  }
  bool Clic(float x, float y, float w, float h) const { return ImGui::IsMouseClicked(0) && Sobre(x,y,w,h); }
  void Texto(float x,float y,const std::string& txt,float size,float ancho,bool sel=false) const {
    S::MenuTextB3(dl,P(x,y),size*a.s,txt.c_str(),sel,false,ancho*a.s);
  }
  void Franja(float y) const { S::Highlight(dl,P(-292,y-25),P(292,y+25),float(ImGui::GetTime())); }
  void Boton(float x, float y,const char* key) const {
    float h = 34*a.s, w = S::Glyph(nullptr,key,{},h);
    auto p = P(x,y); p.x -= w/2; S::Glyph(dl,key,p,h);
  }
  bool Accion(float x,float y,const char* key,const char* label) const {
    Boton(x,y,key); Texto(x+53,y,label,21,74,Sobre(x+34,y,111,40));
    return Clic(x+34,y,111,40);
  }
};

// Textos de la conmutación en los 7 idiomas. Pasa siempre por T::T (es/en y
// las tablas del proyecto); si el idioma aún no tiene entrada, usa su propia
// traducción para no caer al inglés.
const char* Trad7(const char* es, const char* en, const char* fr, const char* de,
                  const char* it, const char* pt, const char* ja) {
  const char* base = T::T(es, en);
  if (std::strcmp(base, en) != 0) return base;
  const std::string lang = T::LangCode();
  if (lang == "fr") return fr;
  if (lang == "de") return de;
  if (lang == "it") return it;
  if (lang == "pt") return pt;
  if (lang == "ja") return ja;
  return base;
}
}  // namespace
const char* EtiquetaRejilla() {
  return Trad7("Rejilla", "Grid", "Grille", "Raster", "Griglia", "Grade", "グリッド");
}
namespace {
const char* EtiquetaRuedaClasica() {
  return Trad7("Rueda clásica", "Classic wheel", "Roue classique", "Klassisches Rad",
               "Ruota classica", "Roda clássica", "クラシックホイール");
}
std::atomic<int> g_enfoque{-1};

void GuardarRuedaAlt(bool on) {
  rex::cvar::SetFlagByName("dbz3_rueda_alt", on ? "true" : "false");
  launcher::DeferUi([] { dbz3::settings::SaveUserSettings(); });
}

#include "rueda_alt_pantalla.inl"

void Opciones(Catalogo& c, const Lienzo& l, uint32_t b) {
  if (b & kB) { c.vista = Vista::Rejilla; return; }
  if (b & 3) c.filtro = Vuelta(c.filtro,b&1 ? -1 : 1,6);
  for (int i=0;i<6;++i) {
    const float y = 129.f+73*i;
    if (l.Clic(0,y,568,60)) { c.filtro=i; b |= l.Sobre(-210,y,140,60) ? 4 : kA; }
  }
  if (b & (12|kA)) {
    const int delta = b&4 ? -1 : 1;
    switch (c.filtro) {
      case 0: c.AbrirBuscador(); break;
      case 1: c.saga=Vuelta(c.saga,delta,int(c.sagas.size())); break;
      case 2: c.origen=Vuelta(c.origen,delta,int(c.origenes.size())); break;
      case 3: c.tipo=Vuelta(c.tipo,delta,3); break;
      case 4: c.solo_fav=!c.solo_fav; break;
      case 5: c.saga=c.origen=c.tipo=0; c.solo_fav=false; c.texto.clear(); break;
    }
    c.FiltrarLista(c.Actual() ? c.Actual()->id : -1);
  }
  const std::string filas[] = {std::string(T::T("Buscar", "Search"))+": "+(c.texto.empty()?"...":c.texto),
    "Saga: "+c.sagas[c.saga], std::string(T::T("Origen: ","Origin: "))+c.origenes[c.origen],
    c.tipo==0 ? T::T("Todos","All") : c.tipo==1 ? "B3 HD" : "Mods",
    std::string(T::T("Solo favoritos: ","Favorites only: "))+(c.solo_fav?T::T("Sí","Yes"):T::T("No","No")),
    T::T("Quitar filtros","Clear filters")};
  for (int i=0;i<6;++i) {
    float y=129.f+73*i;
    if (c.filtro==i) { l.Franja(y); S::Arrows(l.dl,l.P(-222,y-22),l.P(222,y+22),30*l.a.s,float(ImGui::GetTime())); }
    l.Texto(0,y,filas[i],30,430,c.filtro==i);
  }
  l.Texto(-101,554,std::to_string(c.Total())+T::T(" resultados"," results"),25,310);
  if (l.Accion(101,554,"B",T::T("Ver","Show")) || (b & kX)) c.vista=Vista::Rejilla;
}

void Buscar(Catalogo& c,const Lienzo& l,Retratos& arte,int lado,uint32_t b) {
  if (b&15) c.tecla=Vuelta(c.tecla,b&1?-9:b&2?9:b&4?-1:1,36);
  for (int i=0;i<36;++i) {
    const float x=-240.f+(i%9)*60, y=140.f+(i/9)*78;
    if (l.Clic(x,y,59,68)) { c.tecla=i; b|=kA; }
    if (c.tecla==i) {
      if (const auto br=arte.Pedir(lado?-13:-14)) {
        const auto caja=EncajarEn(x,y,66,56,br.w,br.h);
        S::DrawPic(l.dl,br,l.P(caja.x0,caja.y0),l.P(caja.x1,caja.y1));
      }
    }
    l.Texto(x,y,std::string(1,letras[i]),34,50,c.tecla==i);
  }
  if (l.Accion(-260,554,"A",T::T("Letra","Type"))) b|=kA;
  if (l.Accion(-132,554,"X",T::T("Borrar","Erase"))) b|=kX;
  if (l.Accion(14,554,"Y",T::T("Ver","Show"))) b|=kY;
  if (l.Accion(132,554,"B",T::T("Volver","Back"))) b|=kB;
  if (b & kB) { c.texto=c.anterior; c.vista=Vista::Rejilla; }
  else if (b & (inicio|kY)) c.vista=Vista::Rejilla;
  else if ((b & kX) && !c.texto.empty()) c.texto.pop_back();
  else if ((b & kA) && c.texto.size()<32) c.texto+=letras[c.tecla];
  if (b & (kA|kB|kX)) c.FiltrarLista((b & kB) ? c.id_anterior : -1);
  l.Texto(0,449,std::to_string(c.Total())+T::T(" resultados"," results"),26,500);
  std::string muestra;
  for (int k=1;k<=std::min(3,c.Total());++k) {
    if (k>1) muestra+="  /  ";
    muestra+=c.lista[c.visibles[k]].nombre;
  }
  l.Franja(496); l.Texto(0,496,muestra,28,546);
}

// Los drivers (en especial SDL) se sondean en la cola de la ventana, como
// TagTeamPanel::Pad. El bloqueo del SDK también enmascara B hasta soltarlo.
uint32_t LeerMando(int mando) {
  static std::atomic<uint32_t> botones[2]{};
  static std::atomic<bool> pendiente{false};
  if (!pendiente.exchange(true)) launcher::DeferUi([mando] {
    uint32_t b = 0;
    rex::input::X_INPUT_STATE st{};
    auto* in = Input();
    if (in && !in->GetStateForUI(mando, &st)) {
      const auto& g = st.gamepad;
      b = uint16_t(g.buttons);
      if (int16_t(g.thumb_ly) > 16000) b |= kUp;
      if (int16_t(g.thumb_ly) < -16000) b |= kDown;
      if (int16_t(g.thumb_lx) < -16000) b |= 4;
      if (int16_t(g.thumb_lx) > 16000) b |= 8;
      if (g.left_trigger > 64) b |= lt;
      if (g.right_trigger > 64) b |= rt;
      if (int16_t(g.thumb_rx) < -16000) b |= traje_ant;
      if (int16_t(g.thumb_rx) > 16000) b |= traje_sig;
      if (std::abs(int(int16_t(g.thumb_rx))) < 16000) {  // en diagonal manda el traje
        if (int16_t(g.thumb_ry) > 16000) b |= salto_ant;
        if (int16_t(g.thumb_ry) < -16000) b |= salto_sig;
      }
    }
    botones[mando] = b;
    pendiente = false;
  });
  return botones[mando].load();
}

struct Sesion {
  Catalogo c;
  int lado=-1, mando=0, objetivo=-1;
  uint32_t objeto=0, previo=0;
  int64_t repetir=0, mover=0, abrir=0, saliendo=0, clasica=0;
  // Lo que se ha pedido al juego y aún no ha dado por hecho. Si la orden se pierde en una carga, se repite.
  struct Pedido { int id=-1; uint16_t boton=0; int64_t desde=0; bool hecho=false; int cuadros=0; int64_t escena=0; };
  Pedido pedido;
  bool esperar=true;
  bool bloqueando=false;
  int sorteo=-1, faltan=0;
  int lado_visto=-1;      // RO2: ultima rueda viva; una parada por carga no es una rueda nueva
  int64_t visto=0;
  std::minstd_rand dados{unsigned(dbz3_select_now_ms())};
  void Soltar() {
    const bool tenia=capturar_hasta.exchange(0)!=0;
    const bool bloq=bloqueando;
    if (bloq) {
      bloqueando=false;
      if (auto* in=Input()) in->RemoveUIInputBlocker();
    }
    if (tenia || bloq) { std::lock_guard lock(buzon); orden={}; }
  }
  void ApagarTodo() {
    Soltar();
    capturar_hasta=0;
    { std::lock_guard lock(buzon); ruedas={}; orden={}; }
    LimpiarPresentando();
    lado=-1; objeto=0; pedido={}; objetivo=-1; mover=0; esperar=true;
    sorteo=-1; previo=0; clasica=0;
  }
  uint32_t Pulsar(int64_t ahora) {
    const uint32_t b=LeerMando(mando);
    uint32_t flanco=b & ~previo;
    previo=b;
    if (esperar) { esperar=b!=0 || ahora<abrir+100; return 0; }
    const uint32_t nav=b & (15|kRosterPrevPage|kRosterNextPage);
    if (flanco & nav) repetir=ahora+335;
    else if (nav && ahora>=repetir) { flanco|=nav; repetir=ahora+85; }
    if (ImGui::IsMouseClicked(1)) flanco|=kB;
    return flanco;
  }
  void Pedir(const Ficha& f, uint16_t boton, int64_t ahora) {
    std::lock_guard lock(buzon);
    const bool refrescar=orden.id==f.id && orden.objeto==objeto && orden.refrescar;
    orden={lado,f.id,f.pagina,mando,objeto,boton,ahora+1500,refrescar};
    hecha={};
    pedido={f.id,boton,ahora};
  }
  void Olvidar() { std::lock_guard lock(buzon); orden={}; pedido={}; }
  // Cada cuadro. Verdadero mientras la A está en camino: el cursor no se mueve hasta que el juego la acepte.
  bool Seguir(const Escena& foto,const Notice& aviso,int64_t ahora) {
    if (pedido.id<0) return false;
    std::lock_guard lock(buzon);
    if (!pedido.hecho && hecha.id==pedido.id && hecha.boton==pedido.boton) pedido.hecho=true;
    if (pedido.hecho) {
      if (pedido.boton!=kA) {
        if (!pedido.boton) REXLOG_INFO("rueda_alt: enfocado lado={} id={} ms={}",lado,pedido.id,ahora-pedido.desde);
        pedido={}; return false;
      }
      // Se cuentan cuadros del juego, no tiempo: durante una carga la A sigue esperando dentro.
      if (foto.vista!=pedido.escena) { pedido.escena=foto.vista; ++pedido.cuadros; }
      if (pedido.cuadros<45 || pilot::Busy()) return true;
    } else if (ahora-pedido.desde<6000) {
      if (orden.id<0 || orden.hasta<ahora) if (const auto* f=c.Id(pedido.id))
        orden={lado,f->id,f->pagina,mando,objeto,pedido.boton,ahora+1500,f->pagina>=0};
      return pedido.boton==kA;
    }
    if (pedido.boton==kA && !(aviso.side==lado && Now()-aviso.at<2.))
      REXLOG_WARN("rueda_alt: el juego no confirmó lado={} id={} pulsada={}",lado,pedido.id,pedido.hecho);
    orden={}; pedido={}; sorteo=-1;
    return false;
  }
  // El juego ha salido de elegir: comprobar que se lleva al luchador que se veía en la rejilla.
  void Cerrar(const Escena& foto,int64_t ahora) {
    if (pedido.boton==kA) {
      const int id=foto.id[lado_visto];
      if (id==pedido.id) REXLOG_INFO("rueda_alt: confirmado lado={} id={} ms={}",lado_visto,id,ahora-pedido.desde);
      else REXLOG_WARN("rueda_alt: elegido id={} pero el juego lleva id={} lado={}",pedido.id,id,lado_visto);
    }
    Olvidar();
  }
  void Cuadricula(const Pantalla& l,const Escena& foto,const Rueda& r,const Equipos& eq,int64_t ahora,uint32_t b,bool editor=false) {
    if (!editor) b|=l.Ayuda(eq.tag,c.por_sagas);
    if (Seguir(foto,eq.aviso,ahora)) {
      if ((b&kB) && !pedido.hecho) { Olvidar(); sorteo=-1; }
      return;
    }
    if (clasica || ahora<saliendo) return;
    if (b & kB) {
      if (pilot::Busy()) return;
      sorteo=-1; saliendo=ahora+800;
      Olvidar();
      pulsando=true;
      pilot::Run({pilot::Press(kY,mando)}); // atrás de B3 en la rueda
      return;
    }
    if ((b&kY) && eq.tag) {
      sorteo=-1;
      std::lock_guard lock(g_mu);
      auto& v=g_picks[lado];
      if (!g_done[lado] && !g_await[lado] && !v.empty()) {
        forms::ForgetMember(lado,v.back()); v.pop_back();
        g_notice={lado,Event::kRemoved,Now()};
      }
      return;
    }
    if ((b & kX) || l.Clic(960,197,570,54)) { c.vista=Vista::Filtros; return; }
    if (b & inicio) { c.AbrirBuscador(); return; }
    if (c.por_sagas) {
      // LB/RB cambian de seccion; las paginas siguen solas al bajar. Antes del corte por lista vacia,
      // para poder salir de una seccion sin resultados.
      const int paso=int(bool(b&kRosterNextPage))-int(bool(b&kRosterPrevPage));
      if (paso) { sorteo=-1; c.CambiarPestana(paso); return; }
      if (b&(salto_ant|salto_sig)) c.Saltar(b&salto_sig?1:-1);
    }
    const int n=int(c.visibles.size());
    if (!n) return;
    c.pos=Navegar(c.pos,b,n);
    const int base_pag=c.pos/por_pagina*por_pagina;
    const auto delta=ImGui::GetIO().MouseDelta;
    const bool clic=ImGui::IsMouseClicked(0);
    if (clic || delta.x || delta.y) {
      for (int i=0;i<por_pagina && base_pag+i<n;++i) {
        const auto p=l.Centro(i);
        if (!l.Sobre(p.x,p.y,96,96)) continue;
        c.pos=base_pag+i;
        if (clic) b|=kA;
        break;
      }
    }
    // Cada paso del equipo aleatorio pasa por A y por sus cápsulas. Sólo
    // continuar si el juego realmente aceptó al anterior (B cancela la serie).
    const int quedan=eq.tag?Need(lado)-int(eq.ids[lado].size()):0;
    if (sorteo!=lado || quedan!=faltan || !quedan) sorteo=-1;
    if ((b&azar) && eq.tag) sorteo=lado;
    if ((b&azar) || ((b&kA) && !c.pos) || (sorteo==lado && !esperar)) {
      int elegido=-1, disponibles=0;
      for (int i=1;i<n;++i) {
        const int id=c.lista[c.visibles[i]].id;
        if (eq.Puesto(lado,id)) continue;
        if (std::uniform_int_distribution<int>(1,++disponibles)(dados)==1) elegido=i;
      }
      if (elegido<0) { sorteo=-1; hub::QueueSe(5); return; }
      c.pos=elegido;
      if (sorteo==lado) { faltan=quedan-1; b|=kA; }
    }
    const auto& f=*c.Actual();
    if ((b&kY) && f.id>=0) { c.Favorito(f.id,l.arte); return; }
    const bool remonta_pagina = f.pagina >= 0 && f.pagina != roster::DynamicRosterPage();
    if (f.id!=objetivo) {
      objetivo=f.id;
      mover=ahora+(remonta_pagina?95:34);
      Olvidar();
    }
    // Al mantener la dirección evitar remontar la página de una ficha
    // intermedia durante la espera hasta el primer auto-repetido.
    if (mover && (previo & (15|kRosterPrevPage|kRosterNextPage))) {
      // No cargar fichas de paso durante la repetición. Una pulsación breve
      // en la página activa conserva su previsualización inmediata.
      if (remonta_pagina || repetir-ahora<=85)
        mover=std::max(mover,ahora+34);
    }
    if (f.id<0) return;
    if (b&kA) {
      if (eq.Puesto(lado,f.id)) {
        std::lock_guard lock(g_mu); g_notice={lado,Event::kRepeated,Now()}; return;
      }
      Pedir(f,kA,ahora); mover=0; return;
    }
    // En el editor no hay modelo de combate. Explorar no mueve la rueda
    // nativa ni cambia la página guest, de modo que atrás no modifica nada.
    if (editor) return;
    const float x=lado?1594:326;
    const int paso_traje=int((b&traje_sig) || l.Clic(x+kFlecha,kTrajeY,64,48))-int((b&traje_ant) || l.Clic(x-kFlecha,kTrajeY,64,48));
    if (paso_traje) { Pedir(f,paso_traje<0?4:8,ahora); mover=0; return; }
    // La orden de traje ya incluye personaje y página. No mandar dos órdenes.
    if (mover && ahora>=mover) { Pedir(f,0,ahora); mover=0; }
    if (r.id!=f.id) return;
    const auto formas=forms::Copy(lado);
    if (FormSelectOn() && formas.snapshot.id==r.plaza && forms::CountValid(formas.snapshot)) {
      const int paso=int(bool(b & rt) || l.Clic(x+kFlecha,kFormaY,64,48))-int(bool(b & lt) || l.Clic(x-kFlecha,kFormaY,64,48));
      if (paso && forms::Move(lado,paso,false)) g_form_dirty[lado]=true;
    }
  }
};

// En Editar habilidades sólo se necesita un catálogo. El mando sigue en el
// juego hasta pulsar R3 y se devuelve al soltar Atrás (sin repetirlo debajo).
bool SelectorEditor(Sesion& s, ImGuiIO& io, Retratos& arte, int64_t now) {
  Rueda r;
  { std::lock_guard lock(buzon); r=rueda_editor; }
  if (!r.objeto || now-r.vista>220 || (s.objeto && s.objeto!=r.objeto)) {
    if (s.bloqueando) s.ApagarTodo();
    s.objeto=0;
    return false;
  }
  arte.Subir();
  Pantalla l(io,arte);
  auto& c=s.c;
  if (!s.bloqueando) {
    if (pilot::Busy()) return false;
    s.mando=r.mandos&1?0:1;
    const auto botones=LeerMando(s.mando);
    const bool abrir=s.objeto==r.objeto && (botones & ~s.previo & rs);
    s.objeto=r.objeto;
    s.previo=botones;
    // Centro del hueco bajo la bandeja. La imagen nativa a 480p es 4:3
    // y ocupa más alto que el lienzo 16:9 centrado de la rejilla.
    const float panel=l.a.s>0.f ? S::GuestImage(io).Size().y/(1080.f*l.a.s) : 1.f;
    const float x=960.f+354.f*panel, y=540.f+488.f*panel;
    l.Barra(x,y,426,62,tinta,hielo);
    l.Glifo("R3",x-164,y,41);
    l.Letra(x+26,y,T::T("Elegir personaje","Select character"),32,314,oro);
    if (!abrir && !l.Clic(x,y,426,62)) return false;
    auto* in=Input();
    if (!in) return false;
    in->AddUIInputBlocker();
    s.bloqueando=true;
    s.lado=0; s.abrir=now; s.esperar=true; s.saliendo=0;
    c.Abrir(r);
    hub::QueueSe(3);
    REXLOG_INFO("rueda_alt: Editar habilidades id={} disponibles={}",r.id,c.Total());
  }
  capturar_hasta=now+180;
  uint32_t b=s.Pulsar(now);
  if (s.saliendo) {
    if (!s.previo && now>=s.saliendo) s.ApagarTodo();
    return true;
  }
  if (!c.leidos && arte.Favoritos(c.favoritos)) c.leidos=true;
  const bool lista=c.vista==Vista::Rejilla;
  if (lista && s.pedido.id<0 && ((b&(kB|kY|rs)) || l.Clic(1252,992,215,58))) {
    s.saliendo=now+125;
    hub::QueueSe(5);
    return true;
  }
  const int inicio=l.dl->VtxBuffer.Size;
  l.dl->AddRectFilled(l.P(0,0),l.P(1920,1080),IM_COL32(6,15,46,168));
  l.Titulo();
  if (lista) {
    if (l.Clic(680,992,200,58)) b|=kA;
    if (l.Clic(964,992,210,58)) b|=kX;
    if (l.Clic(596,197,72,54)) b|=kRosterPrevPage;
    if (l.Clic(1320,197,72,54)) b|=kRosterNextPage;
    const int pagina=(io.MouseWheel<0 || l.Clic(1374,796,44,55))-
                     (io.MouseWheel>0 || l.Clic(1374,264,44,55));
    if (pagina && !c.visibles.empty() && s.pedido.id<0)
      c.pos=Navegar(c.pos,pagina>0?kRosterNextPage:kRosterPrevPage,int(c.visibles.size()));
    Escena foto; foto.vista=r.vista;
    Equipos eq(foto); eq.tag=false;
    if (b || pagina) hub::QueueSe(b&kA?3:2);
    s.Cuadricula(l,foto,r,eq,now,b,true);
    l.Rejilla(c,0,eq);
    if (const auto* f=c.Actual()) {
      l.Barra(960,907,760,62);
      l.Letra(960,906,f->nombre,40,716,oro);
    }
    l.Barra(960,992,832,60);
    l.Glifo("A",610,992,40); l.Letra(705,992,T::T("Editar","Edit"),29,138);
    l.Glifo("X",890,992,40); l.Letra(988,992,T::T("Filtros","Filters"),29,150);
    l.Glifo("B",1173,992,40); l.Letra(1272,992,T::T("Volver","Back"),29,150);
  } else {
    Lienzo centro{l.dl,l.a,960,158};
    if (c.vista==Vista::Buscar) Buscar(c,centro,arte,0,b);
    else Opciones(c,centro,b);
  }
  // Diez cuadros a 60 Hz como el fundido del selector.
  const float opacidad=std::min(1.f,float(now-s.abrir)/167.f);
  if (opacidad<1.f) for (int i=inicio;i<l.dl->VtxBuffer.Size;++i) {
    auto& col=l.dl->VtxBuffer[i].col;
    col=(col&~IM_COL32_A_MASK)|(ImU32((col>>IM_COL32_A_SHIFT)*opacidad)<<IM_COL32_A_SHIFT);
  }
  return true;
}

}  // namespace

bool Tick(ImGuiIO& io,bool libre) {
  static Sesion s;
  static bool pastilla_visible=false;
  g_ofrece_rejilla=false;
  static uint32_t prev_rs[2]{};
  static int64_t rs_hasta=0;
  const bool activa=Activa();
  const int64_t now=dbz3_select_now_ms();
  const auto retratos=[]() -> Retratos& { static Retratos r; return r; };  // sin rejilla no hay hilo lector
  static Sesion ed;
  if (GameScreen()==22 && libre && !Online()) {
    if (s.bloqueando) s.ApagarTodo();
    return SelectorEditor(ed,io,retratos(),now);
  }
  if (ed.bloqueando) ed.ApagarTodo();
  // Durante una carga el juego deja de avisar, pero la selección sigue ahí: no cerrar la rejilla ni soltar el mando.
  bool parado=false;
  if (activa && libre && s.lado>=0) { std::lock_guard lock(buzon); parado=JuegoParado(escena.vista,now); }
  if (!activa || !libre || (!dbz3_select_live() && !parado)) {
    s.Soltar(); s.lado=-1; s.sorteo=-1; s.clasica=0;
    if (activa && libre) { retratos().Subir(); retratos().Calentar(); }  // piezas propias listas antes de entrar
    if (!activa) LimpiarPresentando();
    const bool estaba_visible=pastilla_visible;
    pastilla_visible=false;
    // Rueda clásica abierta: sólo una pastilla discreta para pasar a la
    // rejilla. Nunca en Online, cápsulas, combate ni con el piloto ocupado.
    if (!activa && libre && dbz3_select_live() && !Online() && !pilot::Busy()) {
      Escena foto;
      { std::lock_guard lock(buzon); foto=escena; }
      const bool fresca=foto.vista && now-foto.vista<=180;
      const bool en_seleccion=fresca && (foto.elige[0] || foto.elige[1]);
      const bool capsulas=foto.capsulas;
      if (en_seleccion && !capsulas) {
        bool quiere=false;   // el aviso "Rejilla" va en la linea de ayuda de la rueda (tagteam_panel.cpp, AyudaRueda)
        if (!io.WantTextInput && !io.KeyCtrl && !io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_Tab,false)) quiere=true;
        bool flanco_rs=false;
        for (int m=0;m<2;++m) {
          const uint32_t b=LeerMando(m);
          if (estaba_visible && (b & rs) && !(prev_rs[m] & rs)) flanco_rs=true;
          prev_rs[m]=b;
        }
        pastilla_visible=true;
        g_ofrece_rejilla=true;
        if (flanco_rs && now>=rs_hasta) { quiere=true; rs_hasta=now+350; }
        const auto acc=EvaluarCambio(false,quiere,false,capsulas,false,en_seleccion);
        if (acc.alternar) {
          const int lado=foto.elige[0]?0:1;
          g_enfoque.store(foto.id[lado]);
          GuardarRuedaAlt(true);
          { std::lock_guard lock(buzon); ruedas={}; orden={}; }
          s.lado=-1; s.objeto=0; s.pedido={}; s.objetivo=-1; s.mover=0; s.esperar=true;
          s.sorteo=-1; s.previo=0; s.abrir=now; s.clasica=0; s.c.vista=Vista::Rejilla;
          REXLOG_INFO("rueda_alt: rueda clasica -> rejilla lado={} id={}",lado,foto.id[lado]);
        }
      }
    }
    return false;
  }
  pastilla_visible=false;
  const auto antes=std::chrono::steady_clock::now();
  std::array<Rueda,2> actual;
  Escena foto;
  {
    std::lock_guard lock(buzon);
    // Un piloto ajeno (historia, misiones...) siempre tiene prioridad. El
    // pulso propio se ejecuta en el hilo del juego, después de validar la ficha.
    if (!pilot::Busy()) pulsando=false;
    else if (!pulsando) libre=false;
    if (capturar_hasta.load() && capturar_hasta < now) {
      orden={};
      s.esperar=true; s.abrir=now; s.sorteo=-1;
    }
    actual=ruedas; foto=escena;
  }
  if (!libre || !foto.vista || (now-foto.vista>180 && !parado)) { s.Soltar(); s.lado=-1; s.sorteo=-1; return false; }
  Retratos& arte=retratos();
  arte.Subir();
  const auto t_subir=std::chrono::steady_clock::now();
  Pantalla l(io,arte);
  auto viva=[&](int i){ return foto.elige[i] && actual[i].objeto && foto.vista-actual[i].vista<400; };
  // El paginado guest es compartido: en 1P vs 2P se elige por turnos.
  const int lado=viva(0)?0:viva(1)?1:-1;
  if (s.pedido.id>=0 && s.lado_visto>=0 && !foto.elige[s.lado_visto]) s.Cerrar(foto,now);
  if (lado<0 || foto.capsulas) { s.Soltar(); s.lado=-1; return true; }
  const auto& r=actual[lado];
  // RO2 (22/12): cargar el modelo del luchador para el juego mas de 100 ms; volver a Abrir devolvia la pestana, la
  // posicion y la busqueda al principio y LB/RB parecian no hacer nada. Es la misma rueda: seguir donde estaba.
  if (s.lado<0 && s.lado_visto==lado && s.objeto==r.objeto && !s.c.lista.empty() && now-s.visto<60000) {
    s.lado=lado; s.objetivo=-1; s.abrir=now; s.esperar=true;
  }
  if (s.lado!=lado || s.objeto!=r.objeto || s.c.mascara!=r.nativos || s.c.admite_extras!=r.admite_extras ||
      !(r.mandos & (1<<s.mando))) {
    s.Soltar(); s.lado=lado; s.objeto=r.objeto;
    s.mando=foto.jugador[lado]==2 && (r.mandos&2)?1:(r.mandos&1)?0:1;
    s.c.Abrir(r); s.abrir=now; s.esperar=true; s.pedido={}; s.saliendo=s.clasica=0; s.objetivo=-1;
    const int pref=g_enfoque.exchange(-1);
    if (pref>=0) {
      for (int i=0;i<int(s.c.visibles.size());++i)
        if (s.c.lista[s.c.visibles[i]].id==pref) { s.c.pos=i; break; }
    }
    REXLOG_INFO("rueda_alt: pantalla completa lado={} mando={} luchadores={} paginas={} tag={}",lado,s.mando,s.c.Total(),s.c.Paginas(),TagTeamMode());
  }
  s.lado_visto=lado; s.visto=now;
  const auto t_abrir=std::chrono::steady_clock::now();
  if (!capturar_hasta.load()) {
    auto* in=Input();
    if (!in) return false;
    in->AddUIInputBlocker();
    s.bloqueando=true;
  }
  capturar_hasta=now+180;
  auto& c=s.c;
  if (!c.leidos && arte.Favoritos(c.favoritos)) {
    c.leidos=true;
    if (c.solo_fav) c.FiltrarLista();
  }
  const Equipos eq(foto);
  uint32_t b=s.Pulsar(now);
  if (!io.WantTextInput && !io.KeyCtrl && !io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_Tab,false)) b|=cambio;
  bool quiere_clasica=(b & cambio)!=0;
  if (!quiere_clasica && ImGui::IsMouseClicked(0) && l.SobreCaja(diseno::ItemAjuste(TagTeamMode())))
    quiere_clasica=true;
  const auto accion=EvaluarCambio(true,quiere_clasica,Online(),foto.capsulas,pilot::Busy(),true);
  // La rueda clásica se abre con el luchador del cursor, aunque el juego aún no lo hubiera cargado.
  if (accion.alternar && !s.clasica && !(s.pedido.id>=0 && s.pedido.boton==kA)) {
    const auto* f=c.Actual();
    s.clasica=now;
    if (f && f->id>=0 && r.id!=f->id) s.Pedir(*f,0,now);
  }
  if (s.clasica && (s.pedido.id<0 || now-s.clasica>2000)) {
    GuardarRuedaAlt(false);
    s.ApagarTodo();
    if (!pilot::Busy()) pulsando=false;
    g_enfoque.store(-1);
    c.vista=Vista::Rejilla;
    REXLOG_INFO("rueda_alt: rejilla -> rueda clasica id={}",r.id);
    return false;
  }
  b &= ~cambio;
  l.Titulo();
  l.Sombras();
  uint32_t pagina=0;  // rueda del raton y flechas de la barra: siempre paginas
  if (io.MouseWheel>0 || l.Clic(1374,264,44,55)) pagina|=kRosterPrevPage;
  if (io.MouseWheel<0 || l.Clic(1374,796,44,55)) pagina|=kRosterNextPage;
  if (c.por_sagas && c.vista==Vista::Rejilla) {
    if (pagina && !c.visibles.empty()) c.pos=Navegar(c.pos,pagina,int(c.visibles.size()));
  } else b|=pagina;
  if (l.Clic(596,197,72,54)) b|=kRosterPrevPage;
  if (l.Clic(1320,197,72,54)) b|=kRosterNextPage;
  if (b || ImGui::IsMouseClicked(0)) hub::QueueSe(b&kB?5:b&kA?3:2);
  const auto modo=c.vista;
  l.Imagen(arte.Parte(2057,5),960,922,330,0);
  l.Imagen(arte.Parte(2057,6),960,920,200,0);
  if (modo==Vista::Rejilla) {
    s.Cuadricula(l,foto,r,eq,now,b);
    l.Rejilla(c,lado,eq);
  } else {
    Lienzo centro{l.dl,l.a,960,158};
    if (modo==Vista::Buscar) Buscar(c,centro,arte,lado,b);
    else Opciones(c,centro,b);
    l.Barra(960,197,804,54);
    l.Letra(960,197,modo==Vista::Buscar?std::string(T::T("Buscar: ","Search: "))+c.texto:T::T("Filtros","Filters"),32,738,oro);
  }
  for (int k=0;k<2;++k) {
    const auto* ficha=k==lado && c.Actual()?c.Actual():c.Id(foto.id[k]);
    l.Nombre(k,foto.jugador[k],ficha);
    if (eq.tag) l.Ranuras(eq,c,k,lado==k);
    l.Forma(k,foto.traje[k],foto.traje_nombre[k],eq.tag && int(eq.ids[k].size())>=Need(k),c.por_sagas,k==lado?r.plaza:-1);
  }
  if (s.pedido.boton==kA && now-s.pedido.desde>250) l.Letra(960,155,T::T("Cargando...","Loading..."),27,620,oro);
  else if (eq.tag) {
    const char* texto=lado?T::T("Elige el equipo rival","Pick the rival team"):T::T("Elige tu equipo","Pick your team");
    if (Now()-eq.aviso.at<1.6) {
      if (eq.aviso.what==Event::kRepeated) texto=T::T("Ya está en el equipo","Already on the team");
      if (eq.aviso.what==Event::kPoints) texto=T::T("No quedan puntos","Not enough points");
    }
    l.Letra(960,155,texto,27,620,oro);
  }
  static int muestras=0, lentos=0;
  static double max_ms=0, peor[3]{};
  const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-antes).count();
  if (ms>max_ms) {
    const auto dif=[](auto a,auto b) { return std::chrono::duration<double,std::milli>(b-a).count(); };
    max_ms=ms; peor[0]=dif(antes,t_subir); peor[1]=dif(t_subir,t_abrir); peor[2]=ms-peor[0]-peor[1];
  }
  if (ms>=16.) ++lentos;
  if (++muestras==300) {
    REXLOG_INFO("rueda_alt: entradas={} 300 cuadros max_ui_ms={:.3f} (subir {:.1f} abrir {:.1f} dibujo {:.1f}) ui_16ms_o_mas={}",
                c.lista.size()-1,max_ms,peor[0],peor[1],peor[2],lentos);
    muestras=0; max_ms=0; lentos=0;
  }
  return true;
}
}  // namespace dbz3::ingame::rueda_alt
