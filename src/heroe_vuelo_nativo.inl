// Compañero del mapa de DU dibujado por el juego. Se incluye en campaigns.cpp, tras heroe_vuelo_mapa.inl.
// Hasta dos: el primero a la derecha del piloto y el segundo a la izquierda.
// Cada uno es otro "Character" (character.cpp del juego), igual que los dos luchadores de un combate: su malla,
// su #ACM de vuelo, luz, contorno, dibujo toon, telas y profundidad salen de las mismas funciones que el avatar
// y en su mismo pase. RE y direcciones: RE_COMPANERO_INGAME_DU_Y_COMBATE.md. Todo corre en el hilo del juego.
REXCVAR_DEFINE_BOOL(dbz3_heroe_acompanante_nativo, true, "DBZ3/Mods",
                    "Hero Mode: draw the travel partner with the game's own 3D pass (off = previous overlay figure)");
DBZ3_EXTERN_EU(dbz3eu_sub_821BEF80);
DBZ3_EXTERN_EU(dbz3eu_sub_820B8F08);
DBZ3_EXTERN_EU(dbz3eu_sub_82133C90);
DBZ3_EXTERN_EU(dbz3eu_sub_82133E08);
DBZ3_EXTERN_EU(dbz3eu_sub_82134228);
DBZ3_EXTERN_EU(dbz3eu_sub_82134290);
DBZ3_EXTERN_EU(dbz3eu_sub_820B0E78);
DBZ3_EXTERN_EU(dbz3eu_sub_8208C578);
DBZ3_EXTERN_EU(dbz3eu_sub_8208DDD0);
DBZ3_EXTERN_EU(dbz3eu_sub_8208A1F8);
DBZ3_EXTERN_EU(dbz3eu_sub_8208A288);

namespace dbz3::vuelo_du::nativo {
namespace escena { void Soltar(PPCContext& ctx, uint8_t* base); void AlDia(PPCContext& ctx, uint8_t* base); void Olvidar(); }
namespace {
constexpr GA kMapa = 0x82479A60;
constexpr uint32_t kMatriz = 0x8238A750, kPila = 0x8238AFD4;   // iguales en EU (parejas_eu.py), como las demás
constexpr uint32_t kClave = 4;   // capa de luz y clave del cuerpo: el avatar usa 3 ó 0; el segundo, 5 (sub_82136750 admite 0..5)
enum Fase { kNada, kCargando, kListo };
struct Estado {
  Fase fase = kNada;
  int id = -1, veto = -1;              // ID + 256 * traje: otro traje es otra figura
  uint32_t ch = 0, nodo = 0, acm = 0;   // Character, lectura del #ACM y su manejador
  int cuadros = 0, vacios = 0;
  bool en_negro = false;                // se pidió al montar el mapa, antes del primer cuadro
  bool dibujado = false;                // en este cuadro
  std::array<float,16> duracion{};
  Escolta escolta;
};
std::array<Estado, 2> figuras;

float Real(uint8_t* base, uint32_t dir) {
  const uint32_t b = REX_LOAD_U32(dir);
  float v; std::memcpy(&v,&b,sizeof v); return v;
}
Matriz LeerMatriz(uint8_t* base, uint32_t dir) {
  Matriz m;
  for (uint32_t i = 0; i < 16; ++i) m[i] = Real(base,dir+4*i);
  return m;
}
// Llama a una función del juego con una copia de los registros; lr = 0: los ganchos que miran quién llama no la confunden.
uint32_t Pedir(PPCContext& ctx, uint8_t* base, Dbz3GuestFn fn, uint32_t r3, uint32_t r4 = 0, uint32_t r5 = 0,
               uint32_t r6 = 0, uint32_t r7 = 0, double f1 = 0, double f2 = 0) {
  const PPCContext antes = ctx;
  ctx.lr = 0;
  ctx.r3.u64 = r3; ctx.r4.u64 = r4; ctx.r5.u64 = r5; ctx.r6.u64 = r6; ctx.r7.u64 = r7;
  ctx.f1.f64 = f1; ctx.f2.f64 = f2;
  fn(ctx,base);
  const uint32_t r = ctx.r3.u32;
  ctx = antes;
  return r;
}
int Pedido(uint8_t* base, int cual) {
  const uint32_t ficha = REX_LOAD_U32(kMapa+180);
  if (!HeroeRegionHabilitada() || !ficha) return -1;
  const int slot = REX_LOAD_U8(GA(0x824A58A0));
  if (REX_LOAD_U8(ficha+4577) != slot) return -1;
  const int heroe = REXCVAR_GET(dbz3_heroe_acompanante_nativo) ? rpg::ViajeroDelMapa(slot,cual) : -1;
  if (heroe >= 0) return heroe;
  int traje = 0;
  const int id = campaigns::CompaneroHistoria(base,false,cual,&traje);   // historias oficiales y de mod
  return id < 0 ? id : id + 256*traje;
}
bool Leido(uint8_t* base, uint32_t nodo) { return !nodo || REX_LOAD_U16(nodo+4) == 3; }
// El personaje `ch`, leído. El cuerpo se comparte por ficha y clave: si otro ya lo montó (+116), su +108 ha dejado de
// ser un nodo de lectura, y el +32 de aquí apunta a uno soltado. Sólo se miran los que siguen siendo de esta carga.
bool PersonajeLeido(uint8_t* base, uint32_t ch) {
  const uint32_t cuerpo = REX_LOAD_U32(ch), labios = REX_LOAD_U32(ch+4), ultimo = REX_LOAD_U32(ch+32);
  if (!REX_LOAD_U32(cuerpo+116) && !Leido(base,REX_LOAD_U32(cuerpo+108))) return false;
  return (ultimo != REX_LOAD_U32(cuerpo+112) && (!labios || ultimo != REX_LOAD_U32(labios+148))) || Leido(base,ultimo);
}

void Soltar(PPCContext& ctx, uint8_t* base, Estado& g) {
  if (g.ch) Pedir(ctx,base,DBZ3_CALL2(sub_82133D00,dbz3eu_sub_82133E08),g.ch);
  if (g.nodo) Pedir(ctx,base,DBZ3_CALL_EU(sub_82083D08),g.nodo);
  if (g.acm) Pedir(ctx,base,DBZ3_CALL_EU(sub_82083A68),g.acm);
  const int veto = g.veto;
  g = {};
  g.veto = veto;
}
void Vetar(PPCContext& ctx, uint8_t* base, Estado& g, const char* motivo) {
  REXLOG_WARN("dbz3 heroe companero: ID {} sin figura nativa en este mapa: {}",g.id%256,motivo);
  g.veto = g.id;
  Soltar(ctx,base,g);
}

void Cargar(PPCContext& ctx, uint8_t* base, Estado& g, int id) {
  const bool segundo = &g == &figuras[1];
  const int veces = segundo && figuras[0].fase == kCargando ? 2 : 1;   // lo del primero aún no se ha restado
  g.id = id;
  int traje = id/256;
  id %= 256;
  if (traje && !dbz3::roster::ReadForms(id,traje).forms[0].model_valid) traje = 0;   // no lo tiene: el normal
  // Ninguna de estas reservas comprueba su tope: se mira antes.
  // 0x8238A6F8 son bytes EN USO y 0x8238A700 el tamaño del montón (MX1, 25/12): antes se leía lo usado como libre.
  const uint32_t uso = REX_LOAD_U32(0x8238A6F8u), monton = REX_LOAD_U32(0x8238A700u);
  const uint32_t libres = monton > uso ? monton-uso : 0;
  const int nodos = int(REX_LOAD_U32(0x823863B0u)-REX_LOAD_U32(0x823863BCu));
  const int manejadores = int(REX_LOAD_U32(0x823863C8u)-REX_LOAD_U32(0x823863D4u));
  const uint32_t lecturas = REX_LOAD_U32(0x8238A4C0u);
  if (libres < (24u<<20)*uint32_t(veces) || nodos < 32*veces || manejadores < 32*veces || lecturas >= 24) {
    if (veces > 1) return;   // se vuelve a mirar cuando el primero esté dentro
    // Al volver de un combate («Continue?» No) el mapa se monta con lo del combate aún sin soltar: se espera (10 s).
    if (g.cuadros == 0 || g.cuadros == 600)
      REXLOG_INFO("dbz3 heroe companero: ID {} espera sitio: {} MB libres, {} nodos, {} manejadores, {} lecturas",id,libres>>20,nodos,manejadores,lecturas);
    g.en_negro = false;      // entrará volando
    if (g.cuadros++ < 600) return;
    return Vetar(ctx,base,g,"recursos justos");
  }
  g.cuadros = 0;
  constexpr GA kVuelos = 0x823745C0;
  uint32_t vuelo = REX_LOAD_U16(GuestAddr(0x82020668u,0x82020670u)+2*uint32_t(id < 38 ? id : std::max(dbz3::roster::DonorOf(uint32_t(id)),0)));
  // Como heroe_avatar.cpp: la 22 va sentada en la nave de Freezer y las 35+ son del Héroe. Respaldo, el vuelo de Goku.
  if (vuelo >= 35 || vuelo == 22 || !REX_LOAD_U32(kVuelos+4*vuelo)) vuelo = 0;
  g.ch = Pedir(ctx,base,DBZ3_CALL2(sub_82133B88,dbz3eu_sub_82133C90),uint32_t(id),0,uint32_t(traje),kClave+segundo,1);
  if (!g.ch || !REX_LOAD_U32(g.ch)) return Vetar(ctx,base,g,"sin modelo");
  const uint32_t nodo = Pedir(ctx,base,DBZ3_CALL_EU(sub_82083968),REX_LOAD_U32(kVuelos+4*vuelo),0,1);
  if (nodo == 0xFFFFFFFFu) return Vetar(ctx,base,g,"cola de lecturas llena");
  g.nodo = nodo;
  g.fase = kCargando;
  REXLOG_INFO("dbz3 heroe companero: se pide el ID {} traje {} (vuelo {}, {} MB libres)",id,traje,vuelo,libres>>20);
}

// El final de la carga del avatar (sub_821C68A0), con sus mismas llamadas.
void Montar(PPCContext& ctx, uint8_t* base, Estado& g) {
  const uint32_t cuerpo = REX_LOAD_U32(g.ch);
  // La cola es de orden fijo y el #ACM se pidió el último: leído él, están los demás. Se comprueban igual.
  if (!Leido(base,g.nodo) || !PersonajeLeido(base,g.ch)) {
    if (++g.cuadros > 1800) Vetar(ctx,base,g,"la carga no termina");
    return;
  }
  g.acm = REX_LOAD_U32(g.nodo+0xC0);
  REX_STORE_U32(g.nodo+0xC0,0);
  Pedir(ctx,base,DBZ3_CALL_EU(sub_82083D08),g.nodo);
  g.nodo = 0;
  const uint32_t datos = g.acm && g.acm != 0xFFFFFFFFu ? REX_LOAD_U32(g.acm+0xD0) : 0;
  if (!datos) { g.acm = 0; return Vetar(ctx,base,g,"sin animaciones"); }
  Pedir(ctx,base,DBZ3_CALL_EU(sub_820800A8),datos);
  Pedir(ctx,base,DBZ3_CALL2(sub_82134120,dbz3eu_sub_82134228),g.ch);
  const uint32_t modelo = REX_LOAD_U32(cuerpo+0x4C), tabla = REX_LOAD_U32(datos+0x14);
  if (!modelo || !tabla) return Vetar(ctx,base,g,"modelo sin montar");
  Pedir(ctx,base,DBZ3_CALL_EU(sub_8208D2C8),modelo,0,datos);
  const uint32_t clips = std::min(REX_LOAD_U32(datos+0x10),16u);
  for (uint32_t i = 0; i < clips; ++i) g.duracion[i] = float(int32_t(REX_LOAD_U32(tabla+16*i+8)));
  if (!(g.duracion[0] > 0)) return Vetar(ctx,base,g,"vuelo sin reposo");
  g.fase = kListo;
  // Con la carga hecha antes del primer cuadro (pantalla en negro) ya está en su sitio; si no, llega volando.
  g.escolta.Entrar(g.en_negro && g.cuadros == 0,&g == &figuras[1] ? -1.f : 1.f);
  REXLOG_INFO("dbz3 heroe companero: ID {} listo a los {} cuadros, {} clips",g.id%256,g.cuadros,clips);
}

// Lleva la carga al día. Sólo se cambia o se suelta cuando ya no está en cuadro.
void AlDia(PPCContext& ctx, uint8_t* base, Estado& g) {
  const int id = Pedido(base,int(&g-figuras.data()));
  if (id != g.veto) g.veto = -1;
  if (g.fase == kNada) {
    if (id >= 0 && id != g.veto) Cargar(ctx,base,g,id);
  } else if (g.fase == kCargando) {
    if (id != g.id) Soltar(ctx,base,g);
    else Montar(ctx,base,g);
  } else {
    g.escolta.Quedarse(id == g.id);
    // La GPU puede ir un par de cuadros por detrás: se espera antes de devolver la memoria.
    g.vacios = id != g.id && g.escolta.Fuera() ? g.vacios+1 : 0;
    if (g.vacios > 10) Soltar(ctx,base,g);
  }
}

// La matriz va en la pila del juego: sub_8208A230 copia 64 bytes de una dirección suya.
template <class F>
void ConMatriz(PPCContext& ctx, uint8_t* base, const Matriz& m, F dibujar) {
  if (REX_LOAD_U32(kPila) > 24) return;   // pila de matrices del juego: 32
  const uint64_t r1 = ctx.r1.u64;
  ctx.r1.u64 = (ctx.r1.u32-192u) & ~15u;
  const uint32_t dir = ctx.r1.u32+112;
  for (uint32_t i = 0; i < 16; ++i) {
    uint32_t b; std::memcpy(&b,&m[i],sizeof b);
    REX_STORE_U32(dir+4*i,b);
  }
  Pedir(ctx,base,DBZ3_CALL2(sub_8208A230,dbz3eu_sub_8208A1F8),dir);
  dibujar();
  Pedir(ctx,base,DBZ3_CALL2(sub_8208A2C0,dbz3eu_sub_8208A288),1);
  ctx.r1.u64 = r1;
}

// Tras dibujar el avatar, con su matriz todavía puesta: la misma secuencia para el compañero.
void Dibujar(PPCContext& ctx, uint8_t* base, Estado& g) {
  g.dibujado = false;
  AlDia(ctx,base,g);
  if (g.fase != kListo) return;
  const uint32_t piloto = REX_LOAD_U32(kMapa+188);
  if (!piloto) return;
  Avatar a;
  a.vista = LeerMatriz(base,kMapa+352);
  a.mundo = LeerMatriz(base,kMapa+416);
  a.actual = LeerMatriz(base,kMatriz);
  a.alabeo = float(int16_t(REX_LOAD_U32(kMapa+208)))*(tau/65536.f);
  a.fx = Real(base,0x82389470u+48);
  // El clip que el modelo del avatar lleva puesto en este cuadro, no el que tendrá en el siguiente.
  a.clip = int(REX_LOAD_U32(piloto+0x41C) & 0xffffu);
  a.tiempo = Real(base,piloto+0x424);
  if (const uint32_t acm = REX_LOAD_U32(piloto+0x46C); acm && uint32_t(a.clip) < REX_LOAD_U32(acm+0x10))
    a.duracion = float(int32_t(REX_LOAD_U32(REX_LOAD_U32(acm+0x14)+16*uint32_t(a.clip)+8)));
  const float cuadros = Real(base,0x8238A60Cu);
  a.velocidad = cuadros > 0 ? std::abs(Real(base,kMapa+212))/(16*cuadros) : 0.f;
  if (!g.escolta.Paso(a,cuadros,g.duracion) || g.escolta.Fuera()) return;

  const uint32_t modelo = REX_LOAD_U32(REX_LOAD_U32(g.ch)+0x4C);
  Pedir(ctx,base,DBZ3_CALL2(sub_820B0EE8,dbz3eu_sub_820B0E78),modelo,0,0x10000u | uint32_t(g.escolta.Clip()));
  const float t = g.escolta.Tiempo();
  uint32_t b; std::memcpy(&b,&t,sizeof b);
  REX_STORE_U32(modelo+0x424,b);
  Pedir(ctx,base,DBZ3_CALL2(sub_8208DE08,dbz3eu_sub_8208DDD0),modelo);
  Pedir(ctx,base,DBZ3_CALL2(sub_8208C5B0,dbz3eu_sub_8208C578),modelo,0,0,0,0,0.0,g.escolta.Mezcla());
  ConMatriz(ctx,base,g.escolta.Donde(),[&] {
    Pedir(ctx,base,DBZ3_CALL2(sub_82134188,dbz3eu_sub_82134290),g.ch,1);
  });
  g.dibujado = true;
}

// Aura y estela del vuelo: el juego las guarda respecto al cuerpo y las pinta con la matriz puesta, así que se
// repiten con la del compañero. El bit 2 lleva efectos anclados al avatar y con reloj propio: esos, una vez.
// ponytail: comparte el color del aura del avatar; una propia pide un segundo estado de sub_821C1678.
void Aura(PPCContext& ctx, uint8_t* base, Estado& g, Dbz3GuestFn pintar) {
  if (!g.dibujado) return;
  g.dibujado = false;
  const uint32_t aura = REX_LOAD_U32(0x823742C4u);
  if (!aura) return;
  const uint32_t marcas = REX_LOAD_U32(aura+0x1C0);
  REX_STORE_U32(aura+0x1C0,marcas & ~2u);
  ConMatriz(ctx,base,g.escolta.Donde(),[&] { Pedir(ctx,base,pintar,0); });
  REX_STORE_U32(aura+0x1C0,marcas);
}
}  // namespace
// Al crear el avatar del mapa: la lectura va detrás de las suyas, con la pantalla en negro.
void AlMontarMapa(PPCContext& ctx, uint8_t* base) {
  escena::Soltar(ctx,base);
  for (auto& g : figuras) {
    g.veto = -1;
    const int id = Pedido(base,int(&g-figuras.data()));
    if (g.fase != kNada && id != g.id) Soltar(ctx,base,g);
    if (g.fase != kNada || id < 0) continue;
    g.en_negro = true;
    Cargar(ctx,base,g,id);
  }
}
bool Lleva() { return REXCVAR_GET(dbz3_heroe_acompanante_nativo) && figuras[0].veto < 0; }
}  // namespace dbz3::vuelo_du::nativo


// Aura del mapa, de la subida de nivel y del resultado: el juego saca el luchador de otra copia de la tabla casilla -> ID, sin
// pasar por sub_82156E88. Sin esto, la casilla del Héroe (35) llevaba el aura del ID 41, Gogeta SSJ4: roja y con rayos (HE6).
static int g_id_aura_mapa = -1;   // solo mientras corre sub_821C0198 (hilo del juego)
DBZ3_HOOK(sub_820B8F78, dbz3eu_sub_820B8F08) {   // (jugador, ID): pide el aura de ese ID
  if (g_id_aura_mapa >= 0) ctx.r4.u64 = uint32_t(g_id_aura_mapa);
  orig(ctx, base);
}
DBZ3_HOOK(sub_821C0198, dbz3eu_sub_821BEF80) {   // (casilla, forma)
  const uint32_t casilla = ctx.r3.u32;
  std::call_once(dbz3::campaigns::g_once, dbz3::campaigns::Load);
  if (!dbz3::HeroeRegionHabilitada() || !dbz3::campaigns::g_slot_fighter.count(casilla)) { orig(ctx, base); return; }
  g_id_aura_mapa = int(dbz3::vuelo_du::nativo::Pedir(ctx, base, DBZ3_CALL_EU(sub_82156E88), casilla));   // el mismo que dibuja al avatar
  orig(ctx, base);
  const uint32_t aura = REX_LOAD_U32(0x82322848u);
  REX_STORE_U16(aura + 54, uint16_t(g_id_aura_mapa));   // sub_820B9068 lee con él el tipo de aura y si lleva rayos
  const uint32_t tipo = 0x82321A38u + 40 * uint32_t(g_id_aura_mapa) + 5 * REX_LOAD_U16(aura + 52);
  REXLOG_INFO("dbz3 heroe: aura del mapa: casilla {} -> ID {} forma {} (tipo {:02X}, rayos {})", casilla, g_id_aura_mapa,
              REX_LOAD_U16(aura + 52), REX_LOAD_U8(tipo), REX_LOAD_U8(tipo) >= 5 && REX_LOAD_U8(tipo + 4) != 0xFF ? "si" : "no");
  g_id_aura_mapa = -1;
}

// Todos los estados del mapa (vuelo, salto, marca, menú y mapa del mundo) dibujan al avatar con esta llamada.
DBZ3_HOOK(sub_82134188, dbz3eu_sub_82134290) {
  const bool avatar = ctx.r3.u32 && ctx.r3.u32 == REX_LOAD_U32(dbz3::GA(0x82479A60)+184);
  orig(ctx, base);
  if (avatar) dbz3::vuelo_du::nativo::escena::AlDia(ctx, base);
  if (avatar) for (auto& g : dbz3::vuelo_du::nativo::figuras) dbz3::vuelo_du::nativo::Dibujar(ctx, base, g);
}
DBZ3_HOOK(sub_821C0FA0, dbz3eu_sub_821BFD88) {
  orig(ctx, base);
  for (auto& g : dbz3::vuelo_du::nativo::figuras) dbz3::vuelo_du::nativo::Aura(ctx, base, g, orig);
}
// El juego suelta aquí el mapa entero, avatar incluido.
DBZ3_HOOK(sub_821C1818, dbz3eu_sub_821C0600) {
  for (auto& g : dbz3::vuelo_du::nativo::figuras) dbz3::vuelo_du::nativo::Soltar(ctx, base, g);
  orig(ctx, base);
}
// Montón vaciado de golpe (reinicio general): lo apuntado ya no es nuestro.
DBZ3_HOOK(sub_82089B60, dbz3eu_sub_82089B28) {
  dbz3::vuelo_du::nativo::figuras = {};
  dbz3::vuelo_du::nativo::escena::Olvidar();
  orig(ctx, base);
}
