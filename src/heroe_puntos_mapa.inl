// Incluido desde heroe_puntos_dibujo.inl dentro de dbz3::heroe_ui::v2.
// Vocabulario del mapa general. No se repinta la flecha del viajero ni el destino rojo.
namespace mapa_poi {
namespace p = dbz3::heroe::puntos;
enum { kZona = 9, kHistoria = p::kSenalHistoria, kTotal = kHistoria + 1 };
inline constexpr ImU32 colores[kTotal] = {
    IM_COL32(255,144,43,255), IM_COL32(78,215,255,255), IM_COL32(99,239,130,255),
    IM_COL32(255,222,72,255), IM_COL32(216,159,255,255), IM_COL32(120,159,255,255),
    IM_COL32(62,240,211,255), IM_COL32(255,111,181,255), IM_COL32(216,159,255,255),
    IM_COL32(216,159,255,255), IM_COL32(255,51,48,255)};
inline constexpr const char* nombre[kTotal][7] = {
  {"Rival","Rival","Rival","Rivale","Rivale","Rival","ライバル"},
  {"Maestro","Master","Maître","Meister","Maestro","Mestre","師匠"},
  {"Carrera","Race","Course","Rennen","Gara","Corrida","レース"},
  {"Persecución","Chase","Poursuite","Verfolgung","Inseguimento","Perseguição","追跡"},
  {"Hallazgo","Discovery","Découverte","Fund","Scoperta","Descoberta","発見"},
  {"Defensa","Defense","Défense","Abwehr","Difesa","Defesa","防衛"},
  {"Tienda","Shop","Boutique","Laden","Negozio","Loja","ショップ"},
  {"Jefe","Boss","Boss","Boss","Boss","Chefe","ボス"},
  {"","","","","","",""},
  {"Zona de ki","Ki area","Zone de ki","Ki-Gebiet","Zona di ki","Área de ki","気の反応"},
  {"Historia","Story","Histoire","Geschichte","Storia","História","ストーリー"}};

inline void Icono(ImDrawList* dl, const S::Area& q, int tipo, float x, float y) {
  constexpr ImU32 tinta=IM_COL32(12,21,40,255), blanco=IM_COL32(255,255,233,255);
  const auto pos=[&](float a,float b){return q.At(x+a,y+b);};
  const auto c=colores[tipo];
  const float s=q.s;
  const auto linea=[&](float a,float b,float u,float v) {
    dl->AddLine(pos(a,b),pos(u,v),tinta,2.4f*s);
  };
  if (tipo==kZona) {
    dl->AddCircle(pos(0,0),9*s,c,18,2*s);
    dl->AddCircle(pos(0,0),5*s,c,12,1.8f*s);
    return;
  }
  dl->AddCircleFilled(pos(0,1),11*s,IM_COL32(3,10,26,220),20);
  dl->AddCircleFilled(pos(0,0),9*s,c,20);
  dl->AddCircle(pos(0,0),9*s,blanco,20,1.3f*s);
  switch (tipo) {
    case kHistoria:
      dl->AddCircle(pos(0,0),12.8f*s,blanco,24,1.8f*s);
      dl->AddCircleFilled(pos(-2,-3),2.6f*s,blanco,10); break;
    case p::kRival: linea(-4,-4,4,4); linea(-4,4,4,-4); break;
    case p::kMaestro: linea(0,-5,0,5); linea(-5,0,5,0); break;
    case p::kCarrera:
      dl->AddTriangleFilled(pos(-3,-5),pos(-3,5),pos(5,0),tinta); break;
    case p::kPersecucion:
      for (float a : {-5.f,0.f}) { linea(a,-4,a+4,0); linea(a+4,0,a,4); }
      break;
    case p::kDefensa:
      dl->AddQuadFilled(pos(-5,-4),pos(5,-4),pos(4,2),pos(-4,2),tinta);
      dl->AddTriangleFilled(pos(-4,2),pos(4,2),pos(0,6),tinta); break;
    case p::kTienda:
      dl->AddRectFilled(pos(-5,-2),pos(5,5),tinta,1*s);
      dl->AddRect(pos(-2,-5),pos(2,0),tinta,1*s,0,1.5f*s); break;
    case p::kJefe:
      linea(-5,-3,-4,4); linea(-4,4,4,4); linea(4,4,5,-3);
      dl->AddTriangleFilled(pos(-4,3),pos(4,3),pos(0,-6),tinta); break;
    case p::kBusqueda:
      dl->AddQuadFilled(pos(0,-6),pos(4,0),pos(0,6),pos(-4,0),tinta); break;
    default: dl->AddCircleFilled(pos(-2,-3),2.6f*s,blanco,10); break;
  }
}

inline void Dibujar(ImDrawList* dl, const S::Area& q, const p::MapaVuelo& mapa) {
  bool hay[kTotal]{};
  hay[kHistoria]=mapa.historia_nativa;
  auto ocupados=mapa.nativos;
  dl->PushClipRect(q.At(968,438),q.At(1368,838),true);
  // Una celda de 1/10 del mundo. Solo se indica el área del ki, sin punto central.
  for (const auto& a : mapa.puntos) if (a.zona) {
    hay[kZona]=true;
    dl->AddRectFilled(q.At(a.x-19,a.y-19),q.At(a.x+19,a.y+19),IM_COL32(169,94,255,52),7*q.s);
    for (int i=0;i<12;++i) {
      auto pt=[&](float n) {
        const float angulo=n*(6.2831853f/12.f);
        return q.At(a.x+19*std::cos(angulo),a.y+19*std::sin(angulo));
      };
      dl->AddLine(pt(float(i)),pt(i+.65f),IM_COL32(40,13,74,225),4*q.s);
      dl->AddLine(pt(float(i)),pt(i+.65f),colores[kZona],2*q.s);
    }
  }
  for (const auto& a : mapa.puntos) if (!a.zona) {
    // Solo se desplaza el símbolo. La línea sigue apuntando a la posición verdadera.
    float x=0,y=0;
    bool encontrado=false;
    for (int i=0; i<=24 && !encontrado; ++i) {
      const float r=i==0 ? 0.f : i<=8 ? 25.f : 46.f;
      const float angulo=i*(i<=8 ? .78539816f : .39269908f);
      x=std::clamp(a.x+r*std::cos(angulo),980.f,1356.f);
      y=std::clamp(a.y+r*std::sin(angulo),450.f,826.f);
      encontrado=std::none_of(ocupados.begin(),ocupados.end(),[&](const auto& b) {
        return (b[0]-x)*(b[0]-x)+(b[1]-y)*(b[1]-y)<23.f*23.f;
      });
    }
    if (!encontrado) continue;
    const float d=std::hypot(x-a.x,y-a.y);
    if (d>9.f) {
      const float k=std::min(.55f,13.f/d);
      const auto ancla=q.At(a.x+(x-a.x)*k,a.y+(y-a.y)*k);
      dl->AddLine(ancla,q.At(x,y),IM_COL32(17,26,49,225),4*q.s);
      dl->AddLine(ancla,q.At(x,y),colores[a.tipo],2*q.s);
    }
    Icono(dl,q,a.tipo,x,y);
    ocupados.push_back({x,y});
    hay[a.tipo]=true;
  }
  dl->PopClipRect();
  const int n=int(std::count(hay,hay+kTotal,true));
  if (!n) return;
  const float arriba=638.f-18.f*n;
  Caja(dl,q,1380,arriba-10,1584,arriba+36*n+10,211);
  float y=arriba+18;
  for (const int tipo : {int(kHistoria),int(p::kRival),int(p::kJefe),int(p::kMaestro),
                         int(p::kTienda),int(p::kDefensa),int(p::kCarrera),int(p::kPersecucion),
                         int(p::kBusqueda),int(kZona)}) {
    if (!hay[tipo]) continue;
    Icono(dl,q,tipo,1403,y);
    Texto(dl,q,1425,y,21,nombre[tipo][mapa.idioma],0,0,false,false,147);
    y+=36;
  }
}
}  // namespace mapa_poi
