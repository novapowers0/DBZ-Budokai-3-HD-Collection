// Incluido dentro de la galería. Toda la navegación opera sobre una copia.
void Selector25(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  auto& g = g_galeria;
  const auto q = v2::Lienzo(a);
  constexpr float x = v2::kPanX0, w = v2::kPanX1-x, y = v2::kPanY0;
  auto& banco = g_z.indice25;
  const auto& modelos = banco.modelos;
  if ((p&kB) || modelos.empty()) {
    g={};
    g_z.aviso.clear();
    PedirVista(H::Cuerpo(),H::Traje());
    DibujarCreadorV2(dl,a,t);
    return;
  }
  std::vector<int> razas;
  for (int i=0;i<int(std::size(T25::familias));++i)
    if (std::any_of(modelos.begin(),modelos.end(),[&](const auto& m){return m.familia==i;})) razas.push_back(i);
  const auto& previo=modelos[g.sel];
  int fila=int(std::find(razas.begin(),razas.end(),previo.familia)-razas.begin());
  const int n=int(razas.size());
  fila=(fila+n+int(bool(p&kDown))-int(bool(p&kUp)))%n;
  bool cambiar=bool(p&(kLeft|kRight));
  for (int i=0;i<n;++i) {
    if (Click100(q,x+24,y+22+49*i,w-48,48)) {
      cambiar=fila==i;
      fila=i;
    }
  }
  const int raza=razas[fila];
  int paso=int(bool(p&kRb))-int(bool(p&kLb));
  if (Click100(q,x+25,y+470,90,64)) paso=-1;
  if (Click100(q,x+w-115,y+470,90,64)) paso=1;
  if (Click100(q,x+116,y+470,w-232,64)) p|=kA;
  auto buscar=[&](int familia,bool femenino) {
    std::vector<int> lista;
    for (int i=0;i<int(modelos.size());++i)
      if (modelos[i].familia==familia && modelos[i].femenino==femenino) lista.push_back(i);
    return lista;
  };
  auto grupo=buscar(raza,previo.femenino!=cambiar);
  if (grupo.empty()) grupo=buscar(raza,previo.femenino==cambiar);
  const int total=int(grupo.size());
  const auto it=std::find(grupo.begin(),grupo.end(),g.sel);
  const int posicion=it==grupo.end() ? 0 : (int(it-grupo.begin())+total+paso)%total;
  const int siguiente=grupo[posicion];
  if (g.sel!=siguiente) {
    g_z.aviso.clear();
    g.confirmar25=false;
    g.espera25={};
    g.sel=siguiente;
  }
  const auto& m=modelos[g.sel];
  const auto* antes=Identidad25(Ficha());
  const bool mismo=MO::Taller(Ficha())==m.clave && m.cuerpo==H::Cuerpo() && H::Traje()==0;
  const bool profundo=m.cuerpo!=H::Cuerpo() || (antes ? antes->familia!=raza || antes->femenino!=m.femenino :
      MO::Familia(H::Cuerpo())!=T25::familias[raza].id);
  const auto sesion=Z::Capturar();
  C::Heroe copia=Ficha();
  const bool cuerpo=H::PonerCuerpo(m.cuerpo,0,!mismo);
  auto& h=Ficha();
  if (cuerpo && !mismo) {
    h.mod20=m.receta;
    h.cac100.clear();
    h.taller20=m.clave+":"+m.receta;
    h.tintes25.clear();
    std::fill_n(h.parte,4,C::Hsv{});
    h.ojos_c=h.pelo_c1={};
    h.vestuario.clear();
    h.giro_pecho=0;
    h.postura18.clear();
    h.cuerpo=m.cuerpo; h.traje=0; h.raza=H::RazaHeroe();
  }
  const bool valido=cuerpo && H::ArgsFicha(m.cuerpo,0).find(";taller20="+m.clave)!=std::string::npos;
  if (valido) FiguraV2(dl,q,true,true);
  bool aceptar=false;
  if (!valido) g_z.aviso=T::T("Modelo incompatible con este cuerpo.","Model incompatible with this body.");
  else if ((p&kA) || g.espera25.Activa()) {
    if (!mismo && !g.confirmar25) {
      g.confirmar25=true;
      g_z.aviso=profundo ?
        T::T("Cambia cuerpo, traje y tintes. Puede gastar un deseo. A confirma. B cancela.",
             "Replaces body, outfit and dyes. May spend a wish. A confirms. B cancels.") :
        T::T("Reemplaza el traje y los tintes. A confirma. B cancela.",
             "Replaces the outfit and dyes. A confirms. B cancels.");
    } else if (mismo) {
      auto comprobar=m;
      aceptar=T25::Material(Juego()/"cac_taller20",comprobar,true);
      if (!aceptar) g_z.aviso=T::T("Falta un archivo o está dañado. Tu selección sigue igual.",
                                  "Missing or damaged file. Your selection is unchanged.");
    } else aceptar=ConfirmarVista25(g.espera25);
  }
  std::swap(h,copia);
  Z::Restaurar(sesion);
  if (aceptar && !mismo && profundo && !H::PermiteCambioProfundo()) {
    Z::Restaurar(sesion);
    g_z.aviso=T::T("Necesitas un deseo para cambiar de raza o cuerpo.","A wish is needed to change race or body.");
    aceptar=false;
  }
  if (aceptar) {
    if (!mismo) {
      if (!H::PonerCuerpo(m.cuerpo,0,false)) {
        Z::Restaurar(sesion);
        g_z.aviso=T::T("No se pudo aplicar este cuerpo.","Body could not be applied.");
        return;
      }
      h=std::move(copia);
      g_historial_creador.reset();
      g_aspecto_antes_panel.reset();
      Sincronizar100();
    }
    g_z.aviso.clear(); g={}; g_fila=FilaBotones()+1;
    DibujarCreadorV2(dl,a,t);
    return;
  }
  v2::Titulo(dl,q,T::T("Raza y cuerpo","Race and body"));
  v2::Panel(dl,q,x,y,x+w,y+595);
  for (int i=0;i<n;++i) {
    const auto& f=T25::familias[razas[i]];
    const bool masc=!buscar(razas[i],false).empty(), fem=!buscar(razas[i],true).empty();
    const auto* sexo=i!=fila && masc && fem ? T::T("M / F","M / F") :
        (i==fila ? m.femenino : fem) ? T::T("Femenino","Female") : T::T("Masculino","Male");
    v2::Fila(dl,q,t,x+28,x+w-25,y+46+49*i,48,T::T(f.es,f.en),sexo,i==fila,1022,0,
             masc&&fem,true,1115,0);
  }
  v2::Texto(dl,q,x+w/2,y+501,33,T25::NombreVisible(m.nombre),1,2,false,false,w-226);
  if (total>1) S::Arrows(dl,q.At(x+55,y+483),q.At(x+w-55,y+519),36*q.s,t);
  std::string estado=Num(posicion+1)+" / "+Num(total);
  if (mismo) estado+=T::T(" · Actual"," · Current");
  if (banco.omitidos) estado+=T::T(" · Biblioteca incompleta"," · Incomplete library");
  v2::Texto(dl,q,x+w/2,y+555,26,estado,1,0,false,false,w-66);
  v2::Explicacion(dl,q,x,y+615,x+w,!g_z.aviso.empty() ? g_z.aviso :
      T::T("Arriba y abajo eligen raza. Izquierda y derecha cambian el cuerpo.",
           "Up and down select race. Left and right change body."),2);
  v2::BarraAyuda(dl,q,{{"LB",""},{"RB",T::T("Modelo","Model")},{"LT",""},{"RT",T::T("Girar","Turn")},
      {"A",g.confirmar25 ? T::T("Confirmar","Confirm") : T::T("Elegir","Choose")},{"B",T::T("Cancelar","Cancel")}});
}
