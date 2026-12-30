// Sólo el Duelo local. BF10 es el fondo que llama ACCA0 antes de resolver
// los turnos. Se mantienen los objetos: siguen ejecutándose los estados, las
// cargas y los relojes de las animaciones incluso con los aros invisibles.
namespace dbz3::ingame::rueda_alt {
namespace {
bool EnDuelo() {
  const int64_t p=presentando.load();
  return p && NowMs() - p < 180 && Activa() && !Online();
}
thread_local uint32_t menus[2]{};
thread_local float desplazar_menu = 0;

float LeerF(uint8_t* base, uint32_t p) { return std::bit_cast<float>(uint32_t(REX_LOAD_U32(p))); }
void PonerF(uint8_t* base, uint32_t p, float f) { REX_STORE_U32(p, std::bit_cast<uint32_t>(f)); }

// Lectura no invasiva (sólo memoria guest, ningún sprite ni entrada): sirve
// igual para la escena de la rejilla y para la pastilla de la rueda clásica.
bool LeerEscena(uint8_t* base, uint32_t obj, Escena& foto) {
  foto = Escena{};
  menus[0]=menus[1]=0;
  if (!GuestPtr(obj)) return false;
  // El reparto de préstamos se modifica en este hilo al cambiar de página.
  // La ventana no puede consultar el mapa mientras se está reconstruyendo.
  for (int id=0;id<64;++id) {
    const auto logico=roster::LogicalForProxy(id);
    foto.identidad[id]=logico<0?id:int(logico);
  }
  for (int k = 0; k < 2; ++k) {
    const uint32_t tarea = REX_LOAD_U32(obj + 4*k);
    if (!GuestPtr(tarea)) continue;
    const uint32_t st = REX_LOAD_U32(tarea + 48);
    if (!GuestPtr(st) || REX_LOAD_U8(st + 7) != k) continue;
    const int fase = REX_LOAD_U8(st), permisos = REX_LOAD_U8(st + 6);
    foto.elige[k] = fase == 4 && (permisos & 6) && !(permisos & 8);
    const uint32_t menu=REX_LOAD_U32(st+52);
    if (fase==5 && REX_LOAD_U8(st+2)!=1 && GuestPtr(menu)) {
      foto.capsulas=true;
      menus[k]=REX_LOAD_U32(menu+48); // 1810F0 / 182B78: datos del panel, no el número de mando
    }
    foto.jugador[k] = REX_LOAD_U8(st + 8);  // AC098: 0 COM, 1 y 2 jugadores
    foto.traje[k] = REX_LOAD_U8(st + 5);
    const auto slot = REX_LOAD_U8(st + 4);
    int guest = -1;
    if (slot < kRandomSlot) foto.id[k] = guest = REX_LOAD_U16(SlotToId(0) + slot*2);
    if (guest >= 0) foto.traje_nombre[k] = roster::NombreTraje(uint32_t(guest), foto.traje[k]);
    // El ID de la vista previa, no el alias de su casilla, identifica un mod.
    const uint32_t modelo = REX_LOAD_U32(st + 48);
    if (!GuestPtr(modelo)) continue;
    const uint32_t datos = REX_LOAD_U32(modelo + 48);
    if (!GuestPtr(datos) || REX_LOAD_U16(datos + 178) != k) continue;
    const int id = REX_LOAD_U16(datos + 180);
    if (id < 64) {
      foto.id[k] = foto.identidad[id];
      foto.traje_nombre[k] = roster::NombreTraje(uint32_t(id), foto.traje[k]);
    }
  }
  foto.vista = NowMs();
  return true;
}

void Recoger(uint8_t* base, uint32_t obj) {
  Escena foto;
  desplazar_menu=0;
  if (!LeerEscena(base, obj, foto)) return;
  presentando.store(foto.vista);
  std::lock_guard lock(buzon);
  // Tras una carga larga sigue siendo la misma selección: conservar rueda y petición.
  if (foto.vista - escena.vista >= 180 && !JuegoParado(escena.vista, foto.vista)) { ruedas = {}; orden = {}; }
  cuadros_sin_escena = 0;
  escena = foto;
}

// Rueda clásica (dbz3_rueda_alt apagado): sólo lectura ligera para saber si
// estamos en la selección local y qué luchador ocupa la casilla actual.
// No toca presentando, ni ruedas, ni orden; no oculta sprites ni bloquea.
void LeerClasico(uint8_t* base, uint32_t obj) {
  Escena foto;
  if (!LeerEscena(base, obj, foto)) return;
  std::lock_guard lock(buzon);
  escena = foto;
}
}  // namespace
bool SinMarcoLateral() { return EnDuelo(); }
}  // namespace dbz3::ingame::rueda_alt

DBZ3_HOOK(sub_821ABF10, dbz3eu_sub_821AACF8) {
  namespace alt = dbz3::ingame::rueda_alt;
  if (!dbz3::ingame::Online()) {
    if (alt::Activa()) {
      if (!dbz3::ingame::pilot::Busy() || alt::pulsando) alt::Recoger(base, ctx.r3.u32);
      else alt::LimpiarPresentando();
    } else if (!dbz3::ingame::pilot::Busy()) {
      alt::LeerClasico(base, ctx.r3.u32);
    }
  } else alt::LimpiarPresentando();
  orig(ctx,base);
}

// AB8E0 sólo añade sprites a la cola. Filtrar antes de su recursión elimina
// también los hijos sin tocar las animaciones de las opciones de cápsulas.
DBZ3_HOOK(sub_820AB8E0, dbz3eu_sub_820AB870) {
  const uint32_t lr = ctx.lr;
  if (lr >= dbz3::GuestAddr(0x8217BEB8,0x8217BE70) && lr <= dbz3::GuestAddr(0x8217E364,0x8217E31C)) {
    switch (lr + (dbz3::g_guest_eu ? 0x48 : 0)) {
      case 0x8217BEB8: case 0x8217BFC0: case 0x8217BFE4: case 0x8217C298: // bandas, aros y nombres
      case 0x8217E350: case 0x8217E364: // celdas
        if (dbz3::ingame::rueda_alt::EnDuelo()) return;
    }
  }
  orig(ctx,base);
}
DBZ3_HOOK(sub_820AB890, dbz3eu_sub_820AB820) {
  if (ctx.lr == dbz3::GuestAddr(0x8217EF30,0x8217EEE8) && dbz3::ingame::rueda_alt::EnDuelo()) return;
  orig(ctx,base);
}

// BF10 dibuja el cielo inmediatamente y encola las nubes. Entre ambos, dibujar
// 2057_02 con el propio dibujante de B3 (antes del 3D, no sobre el pelo).
// El rectángulo HD de componer.py es 14,4..475,156, a escala 1.5 en #AZT.
DBZ3_HOOK(sub_820AE730, dbz3eu_sub_820AE6C0) {
  namespace alt = dbz3::ingame::rueda_alt;
  const uint32_t s=ctx.r3.u32;
  if (ctx.lr!=dbz3::GuestAddr(0x821AC060,0x821AAE48) || !alt::EnDuelo() || !GuestPtr(s))
    return orig(ctx,base);
  orig(ctx,base);
  const uint32_t dev=REX_LOAD_U32(dbz3::GA(0x82386260));
  if (!GuestPtr(dev)) return;
  const float ox=alt::LeerF(base,dev+304), oy=alt::LeerF(base,dev+308);
  const float sx=alt::LeerF(base,dev+312), sy=alt::LeerF(base,dev+316);
  if (!(sx>0 && sy>0)) return;
  // El descriptor de cielo ya tiene el banco y la profundidad correctos.
  // Usar campos temporales sólo durante la emisión inmediata de cada tramo.
  uint8_t copia[96];
  std::memcpy(copia,base+s,sizeof(copia));
  auto poner=[&](uint32_t off,float f) { alt::PonerF(base,s+off,f); };
  const uint16_t cielo=REX_LOAD_U16(s+24);
  REX_STORE_U16(s+24,uint16_t((cielo&0x2000)|2));
  REX_STORE_U32(s+4,3);
  poner(0,0); poner(32,0); poner(36,0); poner(44,1);
  poner(48,(370.f/2.4f-ox)/sx); poner(56,(1550.f/2.4f-ox)/sx);
  poner(64,14.f/1.5f); poner(72,475.f/1.5f);
  poner(80,1); poner(84,1); poner(88,1);
  auto tramo=[&](float a,float b,float alfa) {
    poner(52,((40+389*a)/2.4f-oy)/sy); poner(60,((40+389*b)/2.4f-oy)/sy);
    poner(68,(4+152*a)/1.5f); poner(76,(4+152*b)/1.5f); poner(92,alfa);
    PPCContext c=ctx; c.r3.u64=s;
    orig(c,base);
  };
  constexpr float corte=150.f/255.f, paso=(1-corte)/16;
  tramo(0,corte,1);
  for (int i=0;i<16;++i) tramo(corte+i*paso,corte+(i+1)*paso,1-(i+.5f)/16);
  std::memcpy(base+s,copia,sizeof(copia));
}

// AFE60 consume la cola y la deja vacía. 180640 y 181940 vacían primero
// la anterior y luego encolan el menú completo (incluidas las barras de vida).
DBZ3_HOOK(sub_820AFE60, dbz3eu_sub_820AFDF0) {
  namespace alt = dbz3::ingame::rueda_alt;
  const dbz3::whatif::Retoque retoque(base);
  if (static std::atomic<int64_t> ultimo{0}; NowMs() - ultimo.load() >= 10) {  // varias colas por cuadro cuentan una vez
    ultimo = NowMs();
    ++alt::cuadros_sin_escena;
  }
  const bool fondo = ctx.lr == dbz3::GuestAddr(0x821AC07C,0x821AAE64);
  const bool comun = ctx.lr == dbz3::GuestAddr(0x82187BFC,0x82187BC4) || ctx.lr == dbz3::GuestAddr(0x82187BA4,0x82187B6C);
  const bool panel=ctx.lr==dbz3::GuestAddr(0x82180664,0x8218061C) || ctx.lr==dbz3::GuestAddr(0x82181964,0x8218191C);
  const float dx=alt::desplazar_menu;
  alt::desplazar_menu=0;
  if ((fondo || comun || panel || dx) && alt::EnDuelo()) {
    if (panel && GuestPtr(ctx.r31.u32)) {
      // r31 son los datos de la tarea +52. Un menú se centra; si coinciden
      // ambos mandos, cada menú ocupa su propia mitad del hueco.
      const float paso=alt::menus[0] && alt::menus[1] ? 122.f : 218.f;
      for (int k=0;k<2;++k) if (alt::menus[k]==ctx.r31.u32) alt::desplazar_menu=k?-paso:paso;
    }
    constexpr uint32_t cola = 0x823959B4; // lis -32199 + 22964, las dos regiones
    const uint32_t q = REX_LOAD_U32(cola), n = REX_LOAD_U32(cola + 4);
    if (GuestPtr(q) && n <= 4096) {
      std::vector<std::pair<uint32_t,uint32_t>> mover;
      uint32_t j = 0;
      for (uint32_t i = 0; i < n; ++i) {
        const uint32_t sprite = REX_LOAD_U32(q + 8*i);
        if (GuestPtr(sprite)) {
          const uint16_t t = REX_LOAD_U16(sprite + 24);
          const uint32_t banco = REX_LOAD_U32(sprite + 20);
          if (fondo && ((t >= 0x2002 && t <= 0x200C) || (banco==0x2000 && t>=2 && t<=12))) continue;
          if (comun && (t == 0x5003 || (banco==0x5000 && t==3))) continue;
          if (dx && (banco==0x6000 || (t&0xf000)==0x6000))
            mover.emplace_back(sprite+32,REX_LOAD_U32(sprite+32));
        }
        if (j != i) { const auto fila = REX_LOAD_U64(q + 8*i); REX_STORE_U64(q + 8*j, fila); }
        ++j;
      }
      REX_STORE_U32(cola + 4, j);
      // La ordenación altera el orden de la cola; restaurar por dirección.
      for (auto [p,x]:mover) alt::PonerF(base,p,std::bit_cast<float>(x)+dx);
      orig(ctx,base);
      for (auto [p,x]:mover) REX_STORE_U32(p,x);
      return;
    }
  }
  orig(ctx,base);
}

namespace dbz3::ingame::rueda_alt {
namespace {
// Encuadre de cuerpos altos o anchos (Cell X, King Cold...): la talla del elenco solo mira la altura. Se
// proyectan los huesos de la pose dibujada y, si la silueta sale de su hueco, se reduce y se centra en él.
struct Margenes {
  float izq=-1e9f, dcha=1e9f, abajo=-1e9f, arriba=1e9f;
};

struct Encuadre {
  uint32_t datos=0, modelo=0, traje_forma=0; int id=-1, cuadros=0;
  float k=1, vk=1, dx=0, dy=0;
  Margenes acumulados;
};
Encuadre encuadres[2];

// Límites en el plano situado a 40 unidades de la cámara. Dejan margen para
// la malla que sobresale de los huesos y para la fila inferior de la interfaz.
constexpr float kFuera=29.2f, kDentro=14.1f, kTecho=11.5f, kSuelo=-11.5f;
constexpr float kRadioX=2.8f, kRadioY=1.5f;

bool Silueta(uint8_t* base,uint32_t m,float x,float y,float s,bool der,Margenes& limites) {
  const uint32_t mod=REX_LOAD_U32(m), inst=GuestPtr(mod)?REX_LOAD_U32(mod+608):0;
  if (!GuestPtr(inst)) return false;
  const uint32_t tb=REX_LOAD_U32(inst+1032), n=REX_LOAD_U32(inst+1048);
  if (!GuestPtr(tb) || n<8 || n>256) return false;
  // Los huesos de la capa (MANT) son sus esquinas en reposo, en horizontal: no son silueta. Contarlos encogia al
  // luchador hasta la mitad y su tela, que no lleva talla, salia como una tira desde el hombro.
  const uint32_t g=REX_LOAD_U32(inst+4), nn=GuestPtr(g)?REX_LOAD_U32(g+28):0, nombres=nn && nn<0x1000000u?g+nn:nn;
  const auto se_llama=[&](uint32_t i,const char* t) {
    if (!GuestPtr(nombres)) return false;
    for (uint32_t p=nombres+32*i, k=0; k<28; ++k)
      if (REX_LOAD_U8(p+k)==t[0] && REX_LOAD_U8(p+k+1)==t[1] && REX_LOAD_U8(p+k+2)==t[2] && REX_LOAD_U8(p+k+3)==t[3]) return true;
    return false;
  };
  // Quien lleva capa y esqueleto de Cooler (Zarbon, Rey Cold) arrastra ademas su cola, sin malla o tapada por la capa.
  bool capa=false;
  for (uint32_t i=0;i<n && !capa;++i) capa=se_llama(i,"MANT");
  float c[3],q[3];
  for (int i=0;i<3;++i) {
    const float a=int16_t(REX_LOAD_U32(m+212+4*i))*(3.14159265f/32768);
    c[i]=std::cos(a); q[i]=std::sin(a);
  }
  const float z=LeerF(base,m+204);
  const float izq=der?kDentro:-kFuera, dcha=der?kFuera:-kDentro;
  for (uint32_t i=0;i<n;++i) {
    if (capa && (se_llama(i,"MANT") || se_llama(i,"TAIL"))) continue;
    float a=LeerF(base,tb+64*i+48), b=LeerF(base,tb+64*i+52), d=LeerF(base,tb+64*i+56);
    if (!(std::fabs(a)+std::fabs(b)+std::fabs(d)<200)) return false;
    std::tie(a,d)=std::pair(a*c[1]+d*q[1],d*c[1]-a*q[1]);
    std::tie(a,b)=std::pair(a*c[2]-b*q[2],a*q[2]+b*c[2]);
    std::tie(b,d)=std::pair(b*c[0]-d*q[0],b*q[0]+d*c[0]);
    const float w=-(z+s*d);
    if (!(w>=5)) return false;
    const float p=w/40;
    // Invertir la proyección por hueso: los desplazamientos se aplican al
    // modelo antes de proyectar, así que no son píxeles ni tienen escala fija.
    limites.izq=std::max(limites.izq,izq*p-x-s*(a-kRadioX));
    limites.dcha=std::min(limites.dcha,dcha*p-x-s*(a+kRadioX));
    limites.abajo=std::max(limites.abajo,kSuelo*p-y-s*(b-kRadioY));
    limites.arriba=std::min(limites.arriba,kTecho*p-y-s*(b+kRadioY));
  }
  return true;
}

void Encuadrar(uint8_t* base,uint32_t m,bool der,float& x,float& y,float& s) {
  auto& e=encuadres[der];
  const uint32_t mod=REX_LOAD_U32(m), modelo=GuestPtr(mod)?REX_LOAD_U32(mod+608):0;
  const int id=REX_LOAD_U16(m+180);
  const uint32_t traje_forma=(uint32_t(REX_LOAD_U16(m+182))<<16)|REX_LOAD_U16(m+184);
  if (e.datos!=m || e.modelo!=modelo || e.id!=id || e.traje_forma!=traje_forma)
    e=Encuadre{m,modelo,traje_forma,id};
  if (++e.cuadros>4) {
    for (float k=e.k;; k=std::max(.50f,k-.02f)) {
      Margenes limites=k==e.k?e.acumulados:Margenes{};
      if (!Silueta(base,m,x,y,s*k,der,limites)) break;
      if ((limites.izq>limites.dcha || limites.abajo>limites.arriba) && k>.50f) continue;
      e.k=k;
      e.acumulados=limites;
      const auto mover=[](float min,float max) {
        return min<=max?std::clamp(0.f,min,max):(min+max)*.5f;
      };
      const float paso=e.cuadros<20?1.f:.25f;
      e.vk+=(k-e.vk)*paso;
      e.dx+=(mover(limites.izq,limites.dcha)-e.dx)*paso;
      e.dy+=(mover(limites.abajo,limites.arriba)-e.dy)*paso;
      if (e.cuadros==60)
        REXLOG_INFO("dbz3 rueda: encuadre lado={} id={} talla={:.2f} dx={:.1f} dy={:.1f}",int(der),id,e.k,e.dx,e.dy);
      break;
    }
  }
  x+=e.dx;
  y+=e.dy;
  s*=e.vk;
}
}  // namespace
}  // namespace dbz3::ingame::rueda_alt

// F738 usa la posición en FC4C y la escala en FC80. Desplazar sólo durante
// ese dibujo: nunca alterar las poses de FF20 ni la tabla de los mods.
DBZ3_HOOK(sub_8217F738, dbz3eu_sub_8217F6F0) {
  if (!dbz3::ingame::rueda_alt::EnDuelo()) return orig(ctx,base);
  const uint32_t m = REX_LOAD_U32(ctx.r3.u32 + 48);
  if (!GuestPtr(m) || REX_LOAD_U16(m+178)>1) return orig(ctx,base);
  const bool der = REX_LOAD_U16(m+178) != 0, tag = dbz3::ingame::TagTeamMode();
  const uint32_t campos[] = {196,200,208};
  // Centrar cada pose en su columna ganando media cenefa hacia fuera.
  // La pierna extendida de 1P necesita más ancho; en Tag Team las plazas de
  // arriba (y 206..282) y los bordes laterales dejan margen: se reduce un poco
  // la escala y el desplazamiento lateral para que ninguna postura se recorte.
  const float escala = tag ? (der ? .86f : .82f) : (der ? 1.f : .94f);
  const float factores[] = {tag ? (der ? 1.16f : 1.10f) : (der ? 1.20f : 1.14f),
                            tag ? .70f : .67f, escala};
  uint32_t copia[3];
  float v[3];
  for (int i=0; i<3; ++i) copia[i]=REX_LOAD_U32(m+campos[i]), v[i]=dbz3::ingame::rueda_alt::LeerF(base,m+campos[i])*factores[i];
  dbz3::ingame::rueda_alt::Encuadrar(base,m,der,v[0],v[1],v[2]);
  for (int i=0; i<3; ++i) dbz3::ingame::rueda_alt::PonerF(base,m+campos[i],v[i]);
  orig(ctx,base);
  for (int i=0; i<3; ++i) REX_STORE_U32(m+campos[i],copia[i]);
}
