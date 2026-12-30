// Sonda US de combate aislado. Formato GEO1, palabras LE. No altera la pose ni
// el resultado del recorte. Una ruta nueva por ejecución, hasta 3600 pulsos.
#include <fstream>

namespace dbz3::sdbh::geo {
inline const char* const ruta=[]() -> const char* {
  const char* p=std::getenv("DBZ3_SDBH_GEO");
  return p && *p && std::getenv("DBZ3_TEST_BATTLE") ? p : nullptr;
}();

namespace {
std::mutex guardia;
std::ofstream salida;
uint32_t serie=0, pruebas=0, cuerpo[2]{}, segundo[2]{};

bool Rango(uint32_t p,uint32_t bytes) {
  return p>=0x10000000u && p<=0xf0000000u-bytes && !(p&3);
}
void Datos(const uint32_t* p,size_t n) {
  salida.write(reinterpret_cast<const char*>(p),n*sizeof(uint32_t));
}
uint32_t Grupo(uint8_t* base,uint32_t modelo) {
  if (!Rango(modelo,1064)) return 0;
  const uint32_t g=REX_LOAD_U32(modelo+4);
  return Rango(g,64) && (REX_LOAD_U32(g)&0xffffff)==0x415747 ? g : 0;
}

void Pose(uint8_t* base,uint32_t x,uint32_t lado,uint32_t pulso) {
  const uint32_t m=REX_LOAD_U32(x+2952), g=Grupo(base,m);
  cuerpo[lado]=g;
  segundo[lado]=Grupo(base,REX_LOAD_U32(x+4616));
  // 8208D9D8 reserva n matrices de 64 B. 8208F658 usa la tabla de
  // índices de AWG+56, no los bits de los ejes. Slot cero = FFFFFFFF.
  const uint32_t tb=g ? REX_LOAD_U32(m+1032) : 0;
  uint32_t n=g ? REX_LOAD_U32(g+16) : 0;
  if (n>128 || !Rango(tb,64*n) || (n && n!=REX_LOAD_U32(m+1048))) n=0;
  const uint32_t raw=g ? REX_LOAD_U32(g+56) : 0;
  const uint32_t pal=raw && raw<0x1000000u ? g+raw : raw;
  uint32_t np=g ? REX_LOAD_U32(g+60) : 0;
  if (np>128 || !Rango(pal,4*np)) np=0;
  const uint32_t h[]={1,serie,pulso,lado,REX_LOAD_U32(x+7420),REX_LOAD_U32(x+2980),
    REX_LOAD_U32(x+2928)&4095u,REX_LOAD_U32(x+3160),REX_LOAD_U8(x+3261),REX_LOAD_U8(x+4925),
    m,g,segundo[lado],tb,g ? REX_LOAD_U32(m+1052) : 0,g ? REX_LOAD_U32(m+1060) : 0,
    REX_LOAD_U32(x+6216),REX_LOAD_U32(x+68),REX_LOAD_U32(x+6644),REX_LOAD_U32(x+6648),n,np};
  Datos(h,std::size(h));
  uint32_t datos[128+12*129];
  size_t k=0;
  for (uint32_t j=0;j<np;++j) datos[k++]=REX_LOAD_U32(pal+4*j);
  // Matriz del actor y luego todas las óseas, 4 filas XYZ, traslación en fila 3.
  for (uint32_t j=0;j<=n;++j) {
    const uint32_t a=j ? tb+64*(j-1) : x;
    for (uint32_t r=0;r<4;++r)
      for (uint32_t c=0;c<3;++c) datos[k++]=REX_LOAD_U32(a+16*r+4*c);
  }
  Datos(datos,k);
}
}  // namespace

void Cuadro(uint8_t* base,uint32_t mgr,uint32_t pulso) {
  if (dbz3::g_guest_eu) return;
  std::lock_guard lock(guardia);
  cuerpo[0]=cuerpo[1]=segundo[0]=segundo[1]=0;
  if (!mgr || serie>=3600) return;
  if (!serie) {
    salida.open(ruta,std::ios::binary|std::ios::noreplace);
    if (salida) salida.write("GEO1",4);
    REXLOG_INFO("SDBHGEO archivo {} abierto {}",ruta,bool(salida));
  }
  ++serie;
  if (!salida) return;
  pruebas=0;
  for (uint32_t i=0;i<2;++i) Pose(base,mgr+2096+8240*i,i,pulso);
  if (serie%30==0) salida.flush();
}

// 82087F58: r29 AWG, r31 descriptor+16, r24 índice decreciente. Con
// radio cero se omite esta prueba. Superarla no acredita llegada a GPU.
void Recorte(uint8_t* base,const PPCContext& ctx,uint32_t centro,float radio) {
  std::lock_guard lock(guardia);
  const uint32_t g=ctx.r29.u32, d=ctx.r31.u32;
  if (!g || !Rango(d,56) || !Rango(centro,12) || pruebas>=192) return;
  const uint32_t lados=(g==cuerpo[0] ? 1u : 0u)|(g==cuerpo[1] ? 2u : 0u)|
                       (g==segundo[0] ? 4u : 0u)|(g==segundo[1] ? 8u : 0u);
  if (!lados) return;
  ++pruebas;
  uint32_t bits;
  std::memcpy(&bits,&radio,4);
  const uint32_t h[]={2,serie,lados,g,d-16-g,ctx.r24.u32,REX_LOAD_U16(d+20),
    REX_LOAD_U32(d+48),REX_LOAD_U32(d+52),ctx.r3.u32&255u,
    REX_LOAD_U32(centro),REX_LOAD_U32(centro+4),REX_LOAD_U32(centro+8),bits};
  Datos(h,std::size(h));
}
}  // namespace dbz3::sdbh::geo

REX_HOOK_RAW(sub_82097DB8) {
  if (!dbz3::sdbh::geo::ruta || ctx.lr!=0x820880B0u) {
    __imp__sub_82097DB8(ctx,base);
    return;
  }
  const uint32_t centro=ctx.r4.u32;
  const float radio=float(ctx.f1.f64);
  __imp__sub_82097DB8(ctx,base);
  dbz3::sdbh::geo::Recorte(base,ctx,centro,radio);
}
