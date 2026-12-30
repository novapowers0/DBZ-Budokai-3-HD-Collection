// El TOML aplanado no conserva los opcodes de creacion de hilos. Diferencias
// de PRIMERA ejecucion de los hijos respecto a la receta, agrupadas por lote.
// Se obtienen antes de mirar capturas, repitiendo el SPX (B1R/astra_tics.py
// y sol_b1_modelo.sim con reloj_despues=True). El resto nace en su tic de receta.
constexpr struct { int spx, primero, ultimo, receta, pal; } kAltasSpx[] = {
  {1914,64,65,959,960}, {1914,71,72,1434,1435}, {1916,66,69,749,750},
  {1923,42,47,1379,1380}, {1925,38,43,454,455}, {1930,58,59,1409,1410},
  {1930,61,62,1409,1410}, {1930,63,66,1859,1860}, {1930,79,83,2679,2680},
  {1930,84,84,2809,2810}, {1933,75,76,2334,2335}, {1933,83,89,3204,3205},
  {1943,98,99,3589,3590}, {1945,56,58,1449,1450}, {1954,77,80,3090,3091},
  {1954,81,84,3265,3266}, {1962,58,61,649,650}, {1971,43,44,1154,1155},
  {1973,42,45,1459,1460}, {1973,46,49,2414,2415}, {1974,86,91,2739,2740},
  {1974,96,99,3505,3506}, {1974,104,107,4251,4252}, {1982,79,79,4134,4135},
  {1982,80,81,4660,4661}, {1985,92,94,6179,6180}, {1985,95,98,6254,6255},
  {1985,99,101,6446,6447}, {1985,102,107,6645,6646}, {1985,108,110,7591,7593},
  {1985,111,112,7927,7929}, {1985,113,115,9109,9111}, {1994,85,85,2454,2455},
};

// Una sola serie sirve para el reloj de escena y para la fase local de
// cualquier clip de un pase. Suma positiva float32 truncada hacia cero (EE),
// sin cambiar el modo de redondeo del host. Limite de duration_units: 30000.
float SumaEeB1(float a, float b) {
  const double suma=double(a)+double(b);
  const float f=float(suma);
  return f>suma ? std::nextafter(f,0.f) : f;
}

// FUN_001149e0: el EE pasa float a entero truncando exponente y mantisa, es
// decir hacia cero (no redondea). El cast de C++ trunca igual los valores
// positivos normales; se deja explicito y con tope para no depender de la
// conversion indefinida fuera de rango.
int TruncEeB1(float f) {
  if (!(f>0.f)) return 0;                         // NaN, cero o negativo: el reloj de escena parte de 0
  return f<2147483648.f ? int(f) : 2147483647;
}

struct RelojSpx {
  std::vector<float> fase;
  explicit RelojSpx(double fin) : fase(size_t(std::ceil(fin/1.2))+2) {
    for (size_t i=1;i<fase.size();++i) fase[i]=SumaEeB1(fase[i-1],1.2f);
  }

  // Solo cadenas que se pueden reconstruir completas. Dejar los hilos de
  // presentacion, segmentos parciales y el mezclador en su ruta anterior.
  template<class Eventos, class Bloquea>
  bool Planificar(int spx, int hilo, const Eventos& es, const std::vector<size_t>& indices,
                  Bloquea bloquea, std::vector<double>& tiempos) const {
    bool visual=false;
    for (auto i:indices) {
      const auto& e=es[i];
      if (e.pc<0 || e.tipo=="animacion_segmento" || e.tipo=="texto_fundido" || e.tipo=="fundido_velo" ||
          e.tipo=="fin_escena" || e.tipo=="voz" || e.tipo=="preparar_stream" || e.tipo=="parar_stream") return false;
      visual |= bloquea(e) || e.tipo=="selector_nodo" || e.tipo=="actor_dibujo" || e.tipo=="desplazamiento_uv";
    }
    if (!visual) return false;
    // Clips que en el original llaman a FUN_00160580 con su duracion (camara,
    // luz y animacion; b1.c:54007,54142,56998,57789): suman al acumulado del
    // hilo incluso cuando no lo bloquean.
    const auto es_clip=[](const auto& e) {
      return e.tipo=="camara" || e.tipo=="luz" || e.tipo=="animacion" || e.tipo=="animacion_amp";
    };
    int tic=int(std::lround(es[indices.front()].t/1.2));
    for (const auto& a:kAltasSpx) if (a.spx==spx && a.primero<=hilo && hilo<=a.ultimo) {
      if (tic!=a.receta) return false;
      tic=a.pal;
      break;
    }
    int acumulado=-1;
    std::vector<int> inicios;
    inicios.reserve(indices.size());
    for (size_t j=0;j<indices.size();++j) {
      if (tic<0 || tic>=int(fase.size())) return false;
      const auto& e=es[indices[j]];
      inicios.push_back(tic);
      if (j+1==indices.size()) break;
      const int paso=int(std::lround((es[indices[j+1]].t-e.t)/1.2));
      const bool espera=e.tipo=="espera", clip=es_clip(e);
      // Eventos sin llamada modelada a 160580 (dibujos, selectores, UV...): su
      // semantica no esta medida y podrian desplazar el acumulado de las
      // esperas siguientes. Hasta medirla, el hilo se queda en su ruta anterior.
      if (!espera && !clip) return false;
      // 160580 inicializa UNA sola vez: param_3 + trunc(reloj de escena del
      // EE); despues suma CADA llamada (esperas y todos los clips, no solo los
      // que bloquean el hilo).
      if (acumulado<0) acumulado=TruncEeB1(fase[size_t(std::max(0,tic-1))]);
      const int unidades=espera ? e.unidades : e.largo*std::max(1,e.vueltas);
      if (unidades<0 || unidades>30000 || acumulado>30000) return false;
      acumulado+=unidades;
      if (espera) {
        // 160870 suelta cuando (float)acumulado <= reloj+0,5f; 160820 instala
        // la continuacion y el primer sondeo cae en el tic siguiente.
        const auto it=std::lower_bound(fase.begin()+tic,fase.end(),acumulado,
            [](float reloj,int meta){ return SumaEeB1(reloj,.5f)<float(meta); });
        tic=int(it-fase.begin())+1;
      } else if (bloquea(e)) {
        // 157330/159480: inicio en fase cero, fin estricto > largo-1.
        tic+=int(std::upper_bound(fase.begin(),fase.end(),float(unidades-1))-fase.begin());
      } else {
        tic+=paso;   // el hilo sigue en el tic de la receta; el clip ya sumo
      }
    }
    for (size_t j=0;j<indices.size();++j) tiempos[indices[j]]=inicios[j]*6./5.;
    return true;
  }
};
