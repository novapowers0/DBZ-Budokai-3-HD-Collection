// Coordenadas de componer.py (1920 x 1080). La capa de detrás ya la pintó
// el juego: cielo, dragón, nube y modelos 3D con su movimiento de entrada.
constexpr ImU32 oro=IM_COL32(255,220,72,255);
constexpr ImU32 tinta=IM_COL32(16,24,60,215), hielo=IM_COL32(210,235,255,255);
constexpr ImU32 azul=IM_COL32(26,150,190,255), rojo=IM_COL32(190,50,60,255);
// Cápsulas de forma y traje: por debajo de los pies, con sitio para nombres largos.
constexpr float kFormaY=924, kTrajeY=975, kFlecha=184;

struct Equipos {
  bool tag=g_team_mode.load();
  std::array<std::vector<int>,2> ids;
  Notice aviso{};
  explicit Equipos(const Escena& foto) {
    if (!tag) return;
    { std::lock_guard lock(g_mu); ids=g_picks; aviso=g_notice; }
    for (auto& equipo:ids) for (auto& id:equipo) {
      if (unsigned(id)<foto.identidad.size()) id=foto.identidad[id];
    }
  }
  int Puesto(int lado,int id) const {
    const auto& v=ids[lado];
    auto i=std::find(v.begin(),v.end(),id);
    return i==v.end()?0:int(i-v.begin())+1;
  }
};

struct Pantalla : Lienzo {
  Retratos& arte;
  Pantalla(ImGuiIO& io, Retratos& imagenes) : Lienzo{ImGui::GetForegroundDrawList(),{},0,0},arte(imagenes) {
    auto rect=S::GuestImage(io);
    a.s=std::min(rect.Size().x/1920.f,rect.Size().y/1080.f);
    a.p0={(rect.p0.x+rect.p1.x)/2-960*a.s,(rect.p0.y+rect.p1.y)/2-540*a.s};
    a.p1=P(1920,1080);
  }
  bool SobreCaja(const Caja& c) const {
    return ImGui::IsMouseHoveringRect(P(c.x0,c.y0),P(c.x1,c.y1),false);
  }
  bool ClicCaja(const Caja& c) const { return ImGui::IsMouseClicked(0) && SobreCaja(c); }
  // UV en píxeles de la textura real a partir de una zona del lienzo base HD.
  ImVec4 UvBase(const S::Pic& pic,int entrada,int n,float x0,float y0,float x1,float y1) const {
    RectUV r{x0,y0,x1,y1};
    float bw=0,bh=0;
    if (TamanoBaseNativa(entrada,n,bw,bh) && bw>0 && bh>0)
      r=UvProporcional(r,bw,bh,pic.w,pic.h);
    return ImVec4(r.x0,r.y0,r.x1,r.y1);
  }
  void ImagenEnCaja(S::Pic pic,float x,float y,float ancho,float alto,ImVec4 uv={}) const {
    if (!pic) return;
    if (uv.z<=0 || uv.w<=0) uv=ImVec4(0,0,pic.w,pic.h);
    const float sw=uv.z-uv.x, sh=uv.w-uv.y;
    if (sw<=0 || sh<=0) return;
    const float k=std::min(ancho/sw,alto/sh);
    const float w=sw*k, h=sh*k;
    S::DrawPic(dl,pic,P(x-w*0.5f,y-h*0.5f),P(x+w*0.5f,y+h*0.5f),uv);
  }
  void ImagenBase(S::Pic pic,int entrada,int n,float x,float y,float ancho,float alto,
                  float ux0,float uy0,float ux1,float uy1) const {
    if (!pic) return;
    ImagenEnCaja(pic,x,y,ancho,alto,UvBase(pic,entrada,n,ux0,uy0,ux1,uy1));
  }
  void Imagen(S::Pic pic,float x,float y,float w,float h,ImVec4 uv={}) const {
    if (!pic) return;
    if (!w && !h) return;
    if (!w) w=h*pic.w/pic.h;
    if (!h) h=w*pic.h/pic.w;
    if (uv.z<=0 || uv.w<=0) uv=ImVec4(0,0,pic.w,pic.h);
    ImagenEnCaja(pic,x,y,w,h,uv);
  }
  // 9 cortes horizontales (tapa izquierda/derecha nativas + centro estirado):
  // conserva las esquinas redondeadas sin deformar la placa nativa.
  void NueveH(S::Pic pic,float cx,float cy,float w,float h,float fracL,float fracR,ImU32 tint=IM_COL32_WHITE) const {
    if (!pic) return;
    const float k=h/pic.h;
    const float srcL=fracL*pic.w, srcR=fracR*pic.w;
    const float dstL=srcL*k, dstR=srcR*k;
    if (w<dstL+dstR+1 || srcL+srcR>=pic.w) {
      ImagenEnCaja(pic,cx,cy,std::min(w,pic.w*k),h,{});
      return;
    }
    const float x0=cx-w*0.5f, x1=cx+w*0.5f, y0=cy-h*0.5f, y1=cy+h*0.5f;
    const float uL=srcL/pic.w, uR=1.f-srcR/pic.w;
    dl->AddImage(pic.tex,P(x0,y0),P(x0+dstL,y1),ImVec2(0,0),ImVec2(uL,1),tint);
    dl->AddImage(pic.tex,P(x0+dstL,y0),P(x1-dstR,y1),ImVec2(uL,0),ImVec2(uR,1),tint);
    dl->AddImage(pic.tex,P(x1-dstR,y0),P(x1,y1),ImVec2(uR,0),ImVec2(1,1),tint);
  }
  // 9 cortes en ambos ejes: mantiene las esquinas nativas (brillo del foco)
  // y estira solo el centro liso hasta la caja pedida.
  void Nueve(S::Pic pic,float cx,float cy,float w,float h,float fracX,float fracY,ImU32 tint=IM_COL32_WHITE) const {
    if (!pic) return;
    fracX=std::clamp(fracX,0.02f,0.48f);
    fracY=std::clamp(fracY,0.02f,0.48f);
    const float k=std::min(w/pic.w,h/pic.h);
    const float dx=fracX*pic.w*k, dy=fracY*pic.h*k;
    if (dx*2>=w || dy*2>=h) { ImagenEnCaja(pic,cx,cy,w,h,{}); return; }
    const float x0=cx-w*0.5f, x1=cx+w*0.5f, y0=cy-h*0.5f, y1=cy+h*0.5f;
    const float ux[4]={0.f,fracX,1.f-fracX,1.f};
    const float uy[4]={0.f,fracY,1.f-fracY,1.f};
    const float px[4]={x0,x0+dx,x1-dx,x1};
    const float py[4]={y0,y0+dy,y1-dy,y1};
    for (int j=0;j<3;++j) for (int i=0;i<3;++i) {
      if ((i==1 && ux[2]-ux[1]<=0) || (j==1 && uy[2]-uy[1]<=0)) continue;
      dl->AddImage(pic.tex,P(px[i],py[j]),P(px[i+1],py[j+1]),
                   ImVec2(ux[i],uy[j]),ImVec2(ux[i+1],uy[j+1]),tint);
    }
  }
  // Panel con la textura de agua nativa (2029/13 azul, 2029/14 roja) y borde
  // redondeado, en vez de una caja plana de ImGui.
  void Panel(float x,float y,float w,float h,float radio,ImU32 base,ImU32 borde,
             float grosor=2,int texN=13,int alfaTex=140) const {
    auto p=P(x-w*0.5f,y-h*0.5f), q=P(x+w*0.5f,y+h*0.5f);
    const float r=radio*a.s;
    if (base) dl->AddRectFilled(p,q,base,r);
    if (texN && alfaTex>0) {
      if (const auto pic=arte.Parte(2029,texN)) {
        const ImVec2 uv0(40.f/512.f,20.f/128.f), uv1(472.f/512.f,108.f/128.f);
        dl->AddImageRounded(pic.tex,p,q,uv0,uv1,IM_COL32(255,255,255,alfaTex),r);
      }
    }
    if (borde) dl->AddRect(p,q,borde,r,0,grosor*a.s);
  }
  void Barra(float x,float y,float w,float h,ImU32 color=tinta,ImU32 linea=IM_COL32(235,240,255,180),float grosor=2) const {
    const int r=int((color>>0)&255), g=int((color>>8)&255), b=int((color>>16)&255);
    const int tex=(r>b && r>g)?14:13;
    Panel(x,y,w,h,h*0.5f,color,linea,grosor,tex,150);
  }
  void LetraTam(ImVec2 p,float tam,const std::string& texto,ImU32 color) const {
    auto* font=launcher::ui::GetFonts().menu;
    if (!font) font=ImGui::GetFont();
    for (int i=0;i<8;i++) {
      const float ang=i*.78539816f;
      dl->AddText(font,tam,{p.x+std::cos(ang)*tam*.093f,p.y+std::sin(ang)*tam*.093f},IM_COL32(16,18,42,255),texto.c_str());
    }
    dl->AddText(font,tam,p,color,texto.c_str());
  }
  void Letra(float x,float y,const std::string& texto,float sz,float limite,ImU32 color=IM_COL32_WHITE,int ancla=0) const {
    auto* font=launcher::ui::GetFonts().menu;
    if (!font) font=ImGui::GetFont();
    float tam=sz*a.s;
    auto size=font->CalcTextSizeA(tam,FLT_MAX,0,texto.c_str());
    if (size.x>limite*a.s) {
      tam*=limite*a.s/size.x; size=font->CalcTextSizeA(tam,FLT_MAX,0,texto.c_str());
    }
    auto p=P(x,y); p.x-=(ancla+1)*size.x*.5f; p.y-=size.y*.5f;
    LetraTam(p,tam,texto,color);
  }
  // Un nombre que habría que encoger mucho se parte en dos líneas parecidas.
  std::pair<std::string,std::string> EnDos(const std::string& texto,float sz,float limite) const {
    auto* font=launcher::ui::GetFonts().menu;
    if (!font) font=ImGui::GetFont();
    const auto ancho=[&](const std::string& t) { return font->CalcTextSizeA(sz,FLT_MAX,0,t.c_str()).x; };
    if (ancho(texto)<=limite) return {texto,{}};
    size_t corte=std::string::npos; float mejor=FLT_MAX;
    for (size_t i=texto.find(' ');i!=std::string::npos;i=texto.find(' ',i+1)) {
      const float peor=std::max(ancho(texto.substr(0,i)),ancho(texto.substr(i+1)));
      if (peor<mejor) { mejor=peor; corte=i; }
    }
    if (corte==std::string::npos) return {texto,{}};
    return {texto.substr(0,corte),texto.substr(corte+1)};
  }
  void LetraCaja(float x,float y,const std::string& texto,float maxW,float maxH,ImU32 color=IM_COL32_WHITE,int ancla=0) const {
    auto* font=launcher::ui::GetFonts().menu;
    if (!font) font=ImGui::GetFont();
    float tam=std::min(maxH*0.78f,62.f)*a.s;
    auto size=font->CalcTextSizeA(tam,FLT_MAX,0,texto.c_str());
    if (size.x>maxW*a.s && size.x>0) { tam*=maxW*a.s/size.x; size=font->CalcTextSizeA(tam,FLT_MAX,0,texto.c_str()); }
    if (size.y>maxH*a.s && size.y>0) { tam*=maxH*a.s/size.y; size=font->CalcTextSizeA(tam,FLT_MAX,0,texto.c_str()); }
    auto p=P(x,y); p.x-=(ancla+1)*size.x*.5f; p.y-=size.y*.5f;
    LetraTam(p,tam,texto,color);
  }
  void Glifo(const char* tecla,float x,float y,float h) const {
    auto p=P(x,y); p.x-=S::Glyph(nullptr,tecla,{},h*a.s)/2; S::Glyph(dl,tecla,p,h*a.s);
  }
  void Titulo() const {
    const auto pergamino=arte.Parte(2057,9), titulo=arte.Parte(2057,4);
    Imagen(pergamino,960,81,520,0);
    // El sprite 2057/4 de data_usi/data_eng está rotulado en inglés: sólo se
    // usa en inglés; en el resto, tipografía B3 perfilada dentro del pergamino.
    if (T::LangCode()==std::string("en")) {
      if (titulo) { Imagen(titulo,970,78,0,140); return; }
    }
    LetraCaja(960,80,T::T("Elige personajes","Select Characters"),382,88,oro);
  }
  void Sombras() const {
    // Las 28 elipses comparten los ángulos. P sigue aplicando la escala actual.
    static const auto circulo=[] {
      std::array<ImVec2,40> puntos{};
      for (int j=0;j<40;++j) {
        const float ang=j*.15707963f;
        puntos[j]=ImVec2(std::cos(ang),std::sin(ang));
      }
      return puntos;
    }();
    for (float x : {310.f,1620.f}) for (int i=0;i<14;++i) {
      const float rx=189.f-4*i, ry=35.f-1.6f*i;
      dl->PathClear();
      for (const auto& p : circulo)
        dl->PathLineTo(P(x+rx*p.x,857+ry*p.y));
      dl->PathFillConvex(IM_COL32(60,20,60,8));
    }
  }
  void Nombre(int k,int jugador,const Ficha* f) const {
    const auto placa=arte.Parte(2029,9+k);
    if (placa) {
      // 2029/09: tapa redonda a la derecha; 2029/10: a la izquierda (304x184).
      const float fracL=k ? 80.f/304.f : 8.f/304.f;
      const float fracR=k ? 8.f/304.f : 80.f/304.f;
      const auto c=diseno::Placa(k);
      NueveH(placa,(c.x0+c.x1)*0.5f,(c.y0+c.y1)*0.5f,Ancho(c),Alto(c),fracL,fracR);
    } else {
      Barra(k?1593.f:327.f,122,462,104,k?rojo:azul);
    }
    if (!jugador) {
      ImagenBase(arte.Pedir(-25),2027,25,k?1728.f:192.f,46.f,124.f,52.f,
                 k?134.f:3.f,3.f,k?237.f:106.f,46.f);
    } else if (k) {
      ImagenBase(arte.Pedir(-16),2027,16,1738.f,56.f,104.f,72.f,4.f,4.f,69.f,45.f);
    } else {
      ImagenBase(arte.Pedir(-15),2027,15,182.f,56.f,104.f,72.f,4.f,6.f,69.f,47.f);
    }
    if (!f) return;
    // Ordinal de textura por ID (no por posición en la tabla de desbloqueos).
    constexpr int rotulos[]={26,30,29,28,41,31,32,44,40,39,34,36,27,45,38,43,33,42,37,35,46,62,
      0,0,0,0,0,61,60,59,58,0,57,64,56,55,54,53,51,52,49,50,47,48};
    S::Pic rotulo;
    int clave=0;
    if (!f->mod.empty()) {
      if (!f->rotulo_traducido) rotulo=arte.Pedir(clave=arte.ClaveRotulo(f->id),f->mod,f->rotulo);
    } else if (unsigned(f->id)<std::size(rotulos) && rotulos[f->id]) {
      rotulo=arte.Pedir(clave=arte.ClaveNativo(rotulos[f->id]));
    }
    if (clave && !arte.Tiene(clave)) return;   // llega en unos cuadros: mejor un hueco que cambiar de letra a la vista
    if (rotulo) {
      const float esc=std::min(diseno::kRotuloMaxAncho/rotulo.w,diseno::kRotuloMaxAlto/rotulo.h);
      const float w=rotulo.w*esc, h=rotulo.h*esc;
      const auto c=diseno::Rotulo(k,w,h);
      ImagenEnCaja(rotulo,(c.x0+c.x1)*0.5f,122.f,w,h,{0,0,rotulo.w,rotulo.h});
    } else {
      const float x=k?1788:132;
      const auto [a1,a2]=EnDos(f->nombre,52,diseno::kRotuloMaxAncho*1.3f);
      if (a2.empty()) Letra(x,122,a1,52,diseno::kRotuloMaxAncho,IM_COL32_WHITE,k?1:-1);
      else {
        Letra(x,103,a1,38,diseno::kRotuloMaxAncho,IM_COL32_WHITE,k?1:-1);
        Letra(x,143,a2,38,diseno::kRotuloMaxAncho,IM_COL32_WHITE,k?1:-1);
      }
    }
  }
  bool Cara(const Ficha& f,float x,float y,float ancho,bool placa=false) const {
    int clave=f.id;
    S::Pic pic;
    ImVec4 uv{};
    if (f.id==aleatorio || (f.mod.empty() && unsigned(f.id)<std::size(caras) && caras[f.id]>=0)) {
      const int c=f.id==aleatorio?23:caras[f.id];
      const int tira=c/5;
      pic=arte.Pedir(clave=-tira);
      if (pic) {
        const float u=float(c%5*84);
        uv=UvBase(pic,2027,tira,u+2.f,2.f,u+82.f,82.f);
      }
    } else pic=arte.Pedir(f.id,f.mod,f.icono);
    const bool cargando=!pic && !arte.Tiene(clave);
    if (placa && !cargando) ImagenEnCaja(arte.Pedir(-24),x,y,diseno::kCasilla,diseno::kCasilla);
    if (pic) ImagenEnCaja(pic,x,y,ancho,ancho,uv);
    else if (cargando || f.id==aleatorio) Letra(x,y,"?",34,ancho-6);
    else Letra(x,y,"?",34,ancho-6);
    return !cargando;
  }
  void Ranuras(const Equipos& eq,const Catalogo& c,int k,bool turno) const {
    const int elegidos=int(eq.ids[k].size());
    for (int i=0;i<Need(k);++i) {
      const float x=k?1778.f-i*83:142.f+i*83;
      const bool foco=turno && i==elegidos;
      const bool dorada=foco || (k==0 && i<elegidos);
      const auto caja=diseno::Ranura(k,i);
      Panel(x,244,Ancho(caja),Alto(caja),10,
            k?IM_COL32(96,18,38,235):IM_COL32(18,56,140,235),
            dorada?oro:hielo,(foco?5:2),k?14:13,190);
      if (i<elegidos) if (auto* f=c.Id(eq.ids[k][i])) Cara(*f,x,244,66);
      Letra(x,195,std::to_string(i+1),24,50);
    }
  }
  void Forma(int k,int traje,const std::string& nombre,bool listo,bool con_total,int plaza) const {
    const float x=k?1594:326;
    if (listo) {
      Panel(x,954,360,48,24,k?rojo:azul,IM_COL32(255,255,255,220),3,k?14:13,200);
      auto n=std::to_string(Need(k));
      Letra(x,954,std::string(T::T("¡Listo!  ","Ready!  "))+n+" / "+n,30,322); return;
    }
    Panel(x,kFormaY,432,48,24,IM_COL32(16,24,60,215),IM_COL32(235,240,255,180),2,13,90);
    Panel(x,kTrajeY,432,48,24,IM_COL32(16,24,60,215),IM_COL32(235,240,255,180),2,13,90);
    const auto estado=forms::Copy(k);
    int forma=FormSelectOn()?estado.requested:0;
    const bool suya=forma<estado.snapshot.count && (plaza<0 || estado.snapshot.id==plaza);  // la ficha leida es la del cursor
    std::string rotulo=!forma?T::T("Normal","Normal"):suya?roster::NombreCapsula(estado.snapshot.forms[size_t(forma)].capsule):"";
    const bool sin_nombre=rotulo.empty();
    if (sin_nombre) rotulo=std::string(T::T("Forma ","Form "))+std::to_string(forma);
    // Cuantas transformaciones tiene (la base no cuenta); solo si la ficha leida es la del cursor.
    if (con_total && FormSelectOn() && forms::CountValid(estado.snapshot) && estado.snapshot.count>1 &&
        (plaza<0 || estado.snapshot.id==plaza))
      rotulo+=(sin_nombre?"/":" \xC2\xB7 "+std::to_string(forma)+"/")+std::to_string(estado.snapshot.count-1);
    Letra(x,kFormaY,rotulo,30,300);
    if (forma && forms::Resolve(estado.snapshot,forma).reason==forms::Reason::kCapsule)
      Letra(x,884,T::T("Equipa su cápsula","Equip its capsule"),24,340,oro);
    if (FormSelectOn()) { Glifo("LT",x-kFlecha,kFormaY,40); Glifo("RT",x+kFlecha,kFormaY,40); }
    // ponytail: el nombre va tal cual lo puso el autor del mod (sin traducir)
    Letra(x,kTrajeY,(nombre.empty()?std::string(T::T("Traje ","Costume ")):std::string())+std::to_string(traje+1)+(nombre.empty()?"":" \xC2\xB7 "+nombre),30,300);
    const auto flechas=arte.Parte(2029,0);
    ImagenBase(flechas,2029,0,x-kFlecha,kTrajeY,30,30,2,8,34,41);
    ImagenBase(flechas,2029,0,x+kFlecha,kTrajeY,30,30,36,8,69,41);
  }
  void Pagina(const Catalogo& c) const {
    const int pagina=c.pos/por_pagina, paginas=c.Paginas();
    Panel(958,197,804,54,27,IM_COL32(12,20,58,190),hielo,3,13,215);
    Glifo("LB",596,197,40); Glifo("RB",1320,197,40);
    if (c.por_sagas) {  // anterior - ACTUAL - siguiente; el recuento baja bajo la rejilla
      Letra(632,197,c.Rotulo(c.Vecina(-1)),24,190,hielo,-1);
      Letra(958,197,c.Rotulo(c.Pestana()),38,250,oro);
      Letra(1284,197,c.Rotulo(c.Vecina(1)),24,190,hielo,1);
      std::string pie;
      const auto* f=c.Actual();
      if (c.Pestana()<2 && f && f->id>=0) pie=f->saga+"  \xC2\xB7  ";
      pie+=std::to_string(c.Total())+T::T(" luchadores"," fighters")+"  \xC2\xB7  "+
           T::T("Página ","Page ")+std::to_string(1+pagina)+" / "+std::to_string(paginas);
      Panel(958,845,620,34,17,IM_COL32(12,20,58,190),0,0,13,150);
      Letra(958,845,pie,24,590);
    } else {
    Letra(660,197,std::to_string(c.Total())+T::T(" luchadores"," fighters"),28,280,IM_COL32_WHITE,-1);
    Letra(1256,197,std::string(T::T("Página ","Page "))+std::to_string(1+pagina)+" / "+std::to_string(paginas),28,280,oro,1);
    }
    Imagen(arte.Pedir(-17),1374,264,0,46); Imagen(arte.Pedir(-18),1374,796,0,46);
    Panel(1374,530,18,464,9,IM_COL32(24,26,86,220),hielo,2,13,50);
    const float h=float(std::max(34,464/paginas)), y=298+(464-h)*pagina/std::max(1,paginas-1);
    dl->AddRectFilled(P(1367,y+2),P(1381,y+h-2),IM_COL32(75,225,255,255),7*a.s);
    dl->AddRect(P(1367,y+2),P(1381,y+h-2),IM_COL32(210,250,255,190),7*a.s,0,1.5f*a.s);
  }
  static ImVec2 Centro(int i) { return {609.f+(i%columnas)*98,285.f+(i/columnas)*98}; }
  void Filas() const {
    for (int i=0;i<6;++i) {
      const float t=i/5.f;
      const int r=int(62+(168-62)*t), g=int(72+(112-72)*t), b=int(176+(214-176)*t);
      const auto f=diseno::Fila(i);
      Panel((f.x0+f.x1)*0.5f,(f.y0+f.y1)*0.5f,Ancho(f),Alto(f),14,
            IM_COL32(r,g,b,235),IM_COL32(24,26,86,255),3,13,90);
    }
  }
  void Rejilla(const Catalogo& c,int lado,const Equipos& eq) const {
    Pagina(c); Filas();
    if (!c.Total()) { S::MenuTextB3(dl,P(960,481),34*a.s,T::T("Sin resultados. X: filtros","No matches. X: filters"),false,false,715*a.s); return; }
    int basePag=c.pos/por_pagina*por_pagina;
    auto foco=Centro(c.pos%por_pagina);
    if (const auto glow=arte.Pedir(lado?-22:-23))
      Nueve(glow,foco.x,foco.y,diseno::kFoco,diseno::kFoco,0.243f,0.42f);
    int faltan=0;
    for (int i=0;i<por_pagina && basePag+i<int(c.visibles.size());++i) {
      const auto [x,y]=Centro(i);
      const auto& f=c.lista[c.visibles[basePag+i]];
      faltan+=!Cara(f,x,y,diseno::kCara,c.pos!=basePag+i);
      if (c.favoritos.count(f.id)) ImagenEnCaja(S::Img("bola_estrella"),x-30,y-30,26,26);
    }
    static int huecos=0;
    static int64_t desde=0;
    if (faltan && !huecos) desde=dbz3_select_now_ms();
    huecos=faltan?std::max(huecos,faltan):huecos;
    if (!faltan && huecos) {
      REXLOG_INFO("rueda_alt: pagina con {} caras pendientes durante {} ms",huecos,dbz3_select_now_ms()-desde);
      huecos=0;
    }
    // Con lo visible ya cargado, ir leyendo las páginas siguientes: al cambiar no falta ninguna cara.
    if (arte.Ocioso()) {
      const int n=int(c.visibles.size());
      for (int i=por_pagina,p=0;i<std::min(n,7*por_pagina) && p<8;++i) {
        const auto& f=c.lista[c.visibles[(basePag+i)%n]];
        if (f.id<0 || arte.Tiene(f.id) || (f.mod.empty() && unsigned(f.id)<std::size(caras) && caras[f.id]>=0)) continue;
        arte.Pedir(f.id,f.mod,f.icono); ++p;
      }
    }
    ImagenEnCaja(arte.Pedir(lado?-13:-14),foco.x,foco.y,diseno::kCorchetes,diseno::kCorchetes);
    if (!eq.tag) return;
    for (int i=0;i<por_pagina && basePag+i<int(c.visibles.size());++i) {
      const auto [x,y]=Centro(i);
      const auto id=c.lista[c.visibles[basePag+i]].id;
      for (int k=0;k<2;++k) if (const int num=eq.Puesto(k,id)) {
        const float dx=k && eq.Puesto(0,id)?-31.f:31.f;
        Panel(x+dx,y+31,38,30,15,k?rojo:azul,IM_COL32_WHITE,2,k?14:13,170);
        Letra(x+dx,y+31,std::to_string(num),21,32);
      }
    }
  }
  uint32_t Ayuda(bool tag,bool sagas) const {
    const char* lbrb=sagas?"Saga":T::T("Página","Page");
    struct Item { const char* boton; const char* texto; uint32_t tecla; };
    const Item equipo[]={
      {"A",T::T("Añadir","Add"),kA}, {"Y",T::T("Quitar último","Remove last"),kY},
      {"X",T::T("Filtro","Filter"),kX}, {"START",T::T("Buscar","Search"),inicio},
      {"LB",lbrb,kRosterNextPage}, {"BACK",T::T("Equipo al azar","Random team"),azar},
      {"B",T::T("Volver","Back"),kB}, {"R3",EtiquetaRuedaClasica(),cambio},
    };
    const Item duelo[]={
      {"A",T::T("Elegir","Select"),kA}, {"X",T::T("Filtro","Filter"),kX}, {"START",T::T("Buscar","Search"),inicio},
      {"Y",T::T("Favorito","Favorite"),kY}, {"LB",lbrb,kRosterNextPage},
      {"BACK",T::T("Al azar","Random"),azar}, {"B",T::T("Volver","Back"),kB},
      {"R3",EtiquetaRuedaClasica(),cambio},
    };
    const Item* items=tag?equipo:duelo;
    const size_t n=tag?std::size(equipo):std::size(duelo);
    auto* font=launcher::ui::GetFonts().menu;
    if (!font) font=ImGui::GetFont();
    constexpr float margen=15, separacion=9, alto=38, tam=30;
    std::array<float,std::size(duelo)> anchos{};
    float suma=0;
    for (size_t i=0;i<n;++i) {
      const auto& item=items[i];
      float w=S::Glyph(nullptr,item.boton,{},alto*a.s)/a.s;
      if (item.tecla==kRosterNextPage) w+=4+S::Glyph(nullptr,"RB",{},alto*a.s)/a.s;
      const float texto=font->CalcTextSizeA(tam*a.s,FLT_MAX,0,item.texto).x/a.s;
      anchos[i]=w+separacion+texto;
      suma+=anchos[i];
    }
    const float maximo=1770.f;
    const float factor=std::min(1.f,(maximo-2*margen*n)/suma);
    const float ancho=suma*factor+2*margen*n;
    Panel(960,diseno::kAyudaY,ancho,diseno::kAyudaAlto,28,
          IM_COL32(16,24,60,225),IM_COL32(235,240,255,170),2,13,170);
    float x=960-ancho*.5f;
    uint32_t b=0;
    for (size_t i=0;i<n;++i) {
      const auto& item=items[i];
      const float w=anchos[i]*factor+2*margen, h=alto*factor;
      float tx=x+margen;
      auto glifo=[&](const char* boton) {
        const float gw=S::Glyph(nullptr,boton,{},h*a.s)/a.s;
        Glifo(boton,tx+gw*.5f,diseno::kAyudaY,h);
        tx+=gw;
      };
      glifo(item.boton);
      if (item.tecla==kRosterNextPage) { tx+=4*factor; glifo("RB"); }
      Letra(tx+separacion*factor,diseno::kAyudaY,item.texto,tam*factor,ancho,IM_COL32_WHITE,-1);
      if (Clic(x+w*.5f,diseno::kAyudaY,w,54)) b|=item.tecla;
      x+=w;
    }
    return b;
  }
};
