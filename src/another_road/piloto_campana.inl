// SPDX-License-Identifier: MIT
// Certificación consecutiva de las 38 misiones (DBZ3_TEST_ANOTHER_ROAD=campana38).
// Recorre los mismos menús que el jugador. Solo se salta el grafo con RANGO, y lo anota.
//   DBZ3_TEST_AR_RANGO=a-b      juega las misiones a..b (las anteriores se anotan como omitidas)
//   DBZ3_TEST_AR_FINAL=A|B|AB   final de M38 (por defecto AB: ambos)
//   DBZ3_TEST_AR_DUELOS=n       duelos nativos por pasada; el resto se resuelve sin combate (sinteticos)
//   DBZ3_TEST_AR_CAPTURAS=1     pausa 12 s en cada vuelo y resultado para la captura externa

// Mismas esperas que tests/another_road_sim_test.cpp para abrir la rama condicional.
static bool EsperandoRama(const Interfaz& u) {
  const auto* m = u.cat.BuscarMision(u.sim.MisionId());
  if (!m || u.c38.paso.pase != 1) return false;
  const uint32_t t = u.sim.Ticks();
  if (m->id == 5) return t < 1500;
  if (m->id == 38) return t < 3600;
  if (m->id == 1 || m->id == 6 || m->id == 14) return t < uint32_t(m->tiempo_s * 60 + 600);
  return m->id == 15 && t >= 60;
}

// Un empate despide al rival. M1 y M6 pelean y solo empatan con su objetivo. M14 gana hasta tener dos bolas y M15 hasta tres.
static bool PeleaEsperando(int id) { return id == 1 || id == 6 || id == 15; }
static bool EmpatarEsperando(const Interfaz& u) {
  if (!EsperandoRama(u)) return false;
  const auto* m = u.cat.BuscarMision(u.sim.MisionId());
  if (m->id == 15) return u.sim.Resumen().bolas_aliadas >= 3;
  if (PeleaEsperando(m->id)) return u.sim.SolicitudActual().rival_clave == m->objetivo_clave;
  return m->id != 14 || u.sim.Resumen().bolas_aliadas >= 2;
}

static std::vector<int> Pases(const Campana38& c, const DefMision& m) {
  if (m.ramas_cond.empty()) return {0};
  if (m.id == 38 && c.finales == "A") return {0};
  if (m.id == 38 && c.finales == "B") return {1};
  return {0, 1};
}

EntradaMapa Interfaz::EntradaCampana() {
  const int id = sim.MisionId();
  const bool alt = c38.paso.pase == 1;
  const bool agrupar = alt && id == 15;
  EntradaMapa in = EsperandoRama(*this) && !PeleaEsperando(id) ? EntradaMapa{} : sim.SugerirEntradaBot(!agrupar && !(alt && id == 16));
  if (agrupar) {
    in.aplicar_orden = sim.Ticks() % 120 == 0;
    in.orden = render::OrdenAliadoVista::DefenderCiudad;
  }
  return in;
}

bool Interfaz::DueloSinteticoCampana() {
  const bool empatar = EmpatarEsperando(*this);
  if (!empatar && c38.paso.nativos < c38.max_nativos) return false;
  const auto d = sim.SolicitudActual();
  // DBZ3_TEST_AR_CIERRE=1: también estos duelos pasan por la carta y el diálogo de cierre.
  // DBZ3_TEST_AR_PERDER=1: el primero de cada misión se pierde (no debe dar carta).
  if (std::getenv("DBZ3_TEST_AR_CIERRE")) {
    const bool perder = std::getenv("DBZ3_TEST_AR_PERDER") && !c38.paso.sinteticos;
    b3::ResultadoCombate r;
    r.listo = true;
    r.empate = empatar;
    r.victoria = !empatar && !perder;
    r.hp_jugador = perder ? 0 : d.hp_j;
    r.hp_rival = r.victoria ? 0 : d.hp_r;
    ResolverDuelo(r);
  } else {
    sim.AplicarResultadoDuelo(!empatar, empatar, false, d.hp_j, empatar ? d.hp_r : 0);
  }
  ++c38.paso.sinteticos;
  REXLOG_INFO("dbz3 another_road: c38 duelo_sintetico mision={} rival={} empate={}", sim.MisionId(), d.rival_clave,
              int(empatar));
  return true;
}

// Deja en c38.paso el siguiente nodo disponible según las reglas reales del juego.
bool Interfaz::SiguienteCampana() {
  const auto* primera = cat.BuscarMision(c38.desde);
  const int cap_desde = primera ? primera->capitulo : 1;
  for (bool omitido = true; omitido;) {
    omitido = false;
    int quedan = 0;
    for (const auto& m : cat.misiones)
      if (m.id >= c38.desde && m.id <= c38.hasta)
        for (int p : Pases(c38, m)) quedan += !c38.hechos.contains({m.id, p});
    if (!quedan && c38.hasta < 38) return false;
    for (const auto& c : cat.capitulos) {
      for (int i = 0; i < int(c.nodos.size()) && !omitido; ++i) {
        const auto& n = c.nodos[i];
        if (!partida.NodoDisponible(c.capitulo, n.id)) continue;
        if (n.mision_id > 0) {
          const auto* m = cat.BuscarMision(n.mision_id);
          if (!m || m->id > c38.hasta) continue;
          for (int p : Pases(c38, *m)) {
            if (c38.hechos.contains({m->id, p})) continue;
            if (m->id >= c38.desde) {
              c38.paso = {.cap = c.capitulo, .nodo = i, .pase = p};
              return true;
            }
            std::vector<int> ramas;
            if (p)
              for (const auto& r : m->ramas_cond) ramas.push_back(r.nodo_destino);
            partida.RegistrarResultadoMision(cat, c.capitulo, n.id, RangoAR::S, 0, {}, ramas);
            c38.hechos.insert({m->id, p});
            omitido = true;
            REXLOG_INFO("dbz3 another_road: c38 omitida mision={} pase={}", m->id, p);
            break;
          }
        } else if (!partida.NodoSuperado(c.capitulo, n.id) && !(c.capitulo == 2 && n.id == 6)) {
          if (c.capitulo >= cap_desde) {
            c38.paso = {.cap = c.capitulo, .nodo = i};
            return true;
          }
          partida.RegistrarInterludioVisto(cat, c.capitulo, n.id);
          omitido = true;
        }
      }
      if (omitido) break;
    }
    if (omitido && !Guardar()) return false;
  }
  // El interludio 5 (cap. 2, nodo 6) abre el posjuego. Se ve al final para no liberar antes las plazas fijas.
  if (c38.hasta == 38 && partida.NodoDisponible(2, 6) && !partida.NodoSuperado(2, 6)) {
    const auto& nodos = cat.BuscarCapitulo(2)->nodos;
    for (int i = 0; i < int(nodos.size()); ++i)
      if (nodos[i].id == 6) {
        c38.paso = {.cap = 2, .nodo = i};
        return true;
      }
  }
  return false;
}

// Comprueba guardado y recarga y emite la línea de certificación del paso.
void Interfaz::CerrarPasoCampana() {
  auto& p = c38.paso;
  const auto& n = cat.BuscarCapitulo(p.cap)->nodos[p.nodo];
  CampanaAR leida;
  std::string err;
  const bool igual = CargarCampanaArchivo(archivo, cat, &leida, &err) &&
                     SerializarCampana(leida) == SerializarCampana(partida);
  if (igual) partida = std::move(leida);
  const std::string sin = p.sin_busto.empty() ? "-" : p.sin_busto;
  if (n.mision_id > 0) {
    c38.hechos.insert({n.mision_id, p.pase});
    ++c38.jugadas;
    const bool directo = cat.BuscarMision(n.mision_id)->duelo_directo;
    REXLOG_INFO("dbz3 another_road: c38 mision cap={} nodo={} mision={} pase={} {} vuelo={} {} nativos={} sinteticos={} "
                "lineas={} bustos={} sin_busto={} guardado={}",
                p.cap, n.id, n.mision_id, p.pase ? 'B' : 'A', p.equipo, directo ? "directo" : p.vuelo.empty() ? "sin_vuelo" : p.vuelo, p.premio,
                p.nativos, p.sinteticos, p.lineas, p.bustos, sin, igual ? "ok" : "FALLO");
  } else {
    REXLOG_INFO("dbz3 another_road: c38 interludio cap={} nodo={} id={} lineas={} bustos={} sin_busto={} guardado={}",
                p.cap, n.id, n.interludio_id, p.lineas, p.bustos, sin, igual ? "ok" : "FALLO");
  }
  // Ventana para que el conductor lea el archivo de la misión 19 antes de
  // que la siguiente misión pueda escribirlo. La validaci?n no usa la espera.
  if (igual && c38.Rapida() && n.mision_id == 19) espera_bot = 6.f;
  p = {};
  if (!igual) Fallar("c38: guardado y recarga no coinciden " + err);
}

Mando Interfaz::PilotoCampana(float dt) {
  Mando m;
  if (c38.fin || edad < (c38.Rapida() ? .04f : .25f)) return m;
  if (espera_bot > 0) {
    espera_bot -= dt;
    return m;
  }
  auto pulsar = [&](unsigned boton, float espera = .1f) {
    m.pulso = boton;
    espera_bot = c38.Rapida() ? std::min(espera, .06f) : espera;
  };
  auto& p = c38.paso;
  switch (pantalla) {
    case P::Titulo: {
      if (!figura_lista && edad < 2) break;
      if (c38.iniciado) {
        Fallar("c38: regreso inesperado al titulo");
        break;
      }
      if (const char* v = std::getenv("DBZ3_TEST_AR_RANGO")) {
        const std::string_view r(v);
        const auto guion = r.find('-');
        std::from_chars(r.data(), r.data() + r.size(), c38.desde);
        c38.hasta = c38.desde;
        if (guion != r.npos) std::from_chars(r.data() + guion + 1, r.data() + r.size(), c38.hasta);
      }
      if (const char* v = std::getenv("DBZ3_TEST_AR_FINAL")) c38.finales = v;
      if (const char* v = std::getenv("DBZ3_TEST_AR_DUELOS"))
        std::from_chars(v, v + std::string_view(v).size(), c38.max_nativos);
      c38.capturas = std::getenv("DBZ3_TEST_AR_CAPTURAS") != nullptr;
      REXLOG_INFO("dbz3 another_road: c38 inicio rango={}-{} final={} duelos={}", c38.desde, c38.hasta, c38.finales,
                  c38.max_nativos);
      const char* rapida = std::getenv("DBZ3_TEST_AR_RAPIDA");
      c38.rapida = rapida && std::string_view(rapida) == "1";
      if (c38.Rapida()) REXLOG_INFO("dbz3 another_road: c38 perfil rapido v1");
      c38.iniciado = true;
      pulsar(A);
      break;
    }
    case P::Dificultad:
    case P::Confirmar:
    case P::Narracion:
      pulsar(A, .3f);
      break;
    case P::ConfirmarCampo:
      p.lanzado = true;
      pulsar(A);
      break;
    case P::Capitulos:
    case P::Fases: {
      if (pantalla == P::Fases) {
        if (guardar_s > 0) break;
        if (p.nodo >= 0) {
          const auto& n = cat.BuscarCapitulo(p.cap)->nodos[p.nodo];
          if (n.mision_id > 0 ? p.resultado : partida.NodoSuperado(p.cap, n.id))
            CerrarPasoCampana();
          else if (p.lanzado || ++p.intentos > 20)
            Fallar("c38: paso sin resultado, mision " + std::to_string(n.mision_id));
          if (pantalla == P::Error || (c38.Rapida() && espera_bot > 0)) break;
        }
      }
      if (p.nodo < 0 && !SiguienteCampana()) {
        std::string quedan;
        for (const auto& x : cat.misiones)
          if (x.id >= c38.desde && x.id <= c38.hasta)
            for (int i : Pases(c38, x))
              if (!c38.hechos.contains({x.id, i})) quedan += std::to_string(x.id) + (i ? "B," : "A,");
        REXLOG_INFO("dbz3 another_road: c38 fin jugadas={} pendientes={}", c38.jugadas, quedan.empty() ? "-" : quedan);
        c38.fin = true;
        break;
      }
      if (pantalla == P::Capitulos) {
        fila = p.cap - 1;
        pulsar(A, .3f);
      } else if (cap != p.cap) {
        pulsar(B, .3f);
      } else {
        nodo = p.nodo;
        pulsar(Mision() && !p.equipo_visto ? Y : A, .3f);
      }
      break;
    }
    case P::Equipo: {
      if (desde_pausa) {
        if (c38.recorrido == 3) {
          c38.recorrido = 4;
          REXLOG_INFO("dbz3 another_road: c38 captura pausa_cartas");
          espera_bot = 12.f;
        } else {
          pulsar(B, .3f);
        }
        break;
      }
      const auto* def = Mision();
      if (def && !p.equipo_visto) {
        const auto equipo = ResolverEquipo(cat, partida, *def, partida.Equipo());
        std::string fijas, libres;
        for (int i = 0; i < CupoEquipo(*def); ++i) {
          auto& s = PuedeCambiar(*def, i) ? libres : fijas;
          s += (s.empty() ? "" : ",") + std::to_string(i) + ":" + equipo[i] + "/" +
               std::to_string(FormaPermitida(cat, partida, *def, i, equipo[i], partida.FormaElegida(equipo[i])));
        }
        p.equipo = "plazas=" + std::to_string(CupoEquipo(*def)) + " fijas=" + (fijas.empty() ? "-" : fijas) +
                   " libres=" + (libres.empty() ? "-" : libres) + " posjuego=" + std::to_string(int(PostJuego()));
      }
      p.equipo_visto = true;
      pulsar(B, .3f);
      break;
    }
    case P::Informe:
      if (p.lanzado)
        Fallar("c38: la mision no arranca: " + aviso);
      else
        pulsar(A, .3f);
      break;
    case P::InicioCampo:
      if (c38.Rapida() && piloto_animado && edad >= .20f) pulsar(A);
      break;
    case P::FinCampo:
      if (c38.Rapida() && edad > .17f) pulsar(A);
      break;
    case P::Dialogo: {
      if (!escena || fila < 0 || fila >= int(escena->lineas.size())) {
        if (c38.Rapida()) Fallar("c38: diálogo sin línea, misión " + std::to_string(sim.MisionId()));
        break;
      }
      if (salida_dialogo >= 0) break;
      const std::string clave = escena->id + ":" + std::to_string(fila);
      if (clave != p.linea) {  // dar tiempo a dibujar la linea antes de anotar el busto
        p.linea = clave;
        if (!c38.Rapida()) {
          c38.busto = false;
          espera_bot = .6f;
          break;
        }
      }
      if (c38.Rapida() && dialogo::Visible(escena->lineas[fila].hablante) && !c38.busto) {
        // El marcador solo se enciende al dibujar el busto de esta línea.
        if (edad >= 60.f) Fallar("c38: busto no dibujado en " + clave);
        break;
      }
      if (!c38.busto && edad < 60 && (charla3d::EnPantalla(0).cargando || charla3d::EnPantalla(1).cargando)) {
        espera_bot = .5f;  // el modelo aún se está preparando
        break;
      }
      if (p.contada != clave) {
        p.contada = clave;
        const auto& hablante = escena->lineas[fila].hablante;
        if (dialogo::Visible(hablante)) {
          ++p.lineas;
          if (c38.busto)
            ++p.bustos;
          else
            p.sin_busto += clave + ":" + hablante + ",";
        }
      }
      if (c38.capturas && escena == &escena_cierre && !foto && BytesVisibles() == TextoActual().size()) {
        foto = true;
        REXLOG_INFO("dbz3 another_road: c38 captura cierre_m{}_{}_{}", sim.MisionId(), escena->lineas[fila].hablante, fila + 1);
        espera_bot = 5.f;
        break;
      }
      pulsar(A);
      break;
    }
    case P::Mapa:
      if (accion == Accion::Senzu) {
        aceptar = true;
        pulsar(A, .3f);
        break;
      }
      if (sim.Ticks() > 108000) Fallar("c38: mision sin final " + std::to_string(sim.MisionId()));
      break;
    case P::Duelo:
      if (DueloSinteticoCampana()) {
        if (pantalla != P::Duelo) break;  // ya sigue el cierre completo
        if (sim.Terminada())
          FinalizarMision();
        else
          Ir(P::Mapa);
      } else if (choque) {
        break;  // pasa solo al combate
      } else if (++p.intentos > 10) {
        Fallar("c38: el combate nativo no se lanza, mision " + std::to_string(sim.MisionId()));
      } else {
        pulsar(A, 1.f);
      }
      break;
    case P::ElegirCarta:
      if (edad - std::max(0.f, elegida_en) < (c38.Rapida() ? .24f : 1.f)) break;
      if (c38.capturas && !foto) {
        foto = true;
        REXLOG_INFO("dbz3 another_road: c38 captura {}_m{}", elegida_en < 0 ? "eleccion" : "carta", sim.MisionId());
        espera_bot = 6.f;
        break;
      }
      pulsar(A, .3f);
      break;
    case P::BalanceDuelo:
      if (edad < (c38.Rapida() ? .13f : c38.capturas ? 3.2f : 1.2f)) break;
      if (c38.capturas && !foto) {
        foto = true;
        REXLOG_INFO("dbz3 another_road: c38 captura duelo_m{}", sim.MisionId());
        espera_bot = 6.f;
        break;
      }
      // El duelo directo acaba aquí: esta es su pantalla de resultado.
      if (!sim.Terminada() || !sim.EsDueloDirecto()) {
        pulsar(A, .3f);
        break;
      }
      [[fallthrough]];
    case P::Resultado: {
      const auto& r = sim.Resumen();
      if (c38.capturas && edad < 3.2f) break;  // con el recuento terminado
      if (!p.resultado) {
        if (c38.capturas && !r.victoria && !foto) {
          foto = true;
          REXLOG_INFO("dbz3 another_road: c38 captura derrota_m{}", sim.MisionId());
          espera_bot = 6.f;
          break;
        }
        if (!r.victoria || !guardado_ok || !partida.NodoSuperado(cap, Nodo().id)) {
          Fallar("c38: sin victoria o sin progreso, mision " + std::to_string(sim.MisionId()) + " " + r.motivo_fin);
          break;
        }
        std::string cartas, rama = "-";
        for (const auto& k : PremiosCartas()) cartas += (cartas.empty() ? "" : ",") + k;
        for (const auto& c : Mision()->ramas_cond) {
          const bool abierta = std::find(r.nodos_rama_abiertos.begin(), r.nodos_rama_abiertos.end(), c.nodo_destino) !=
                               r.nodos_rama_abiertos.end();
          // Con duelos nativos el bot puede perder una ciudad en el pase A: el otro final es entonces la regla cumplida.
          const bool por_ciudad = c.tipo == "ciudad_pct_le" && r.peor_ciudad_pct <= c.valor;
          if (abierta && p.pase == 0 && por_ciudad)
            rama = "ciudad_" + std::to_string(r.peor_ciudad_pct);
          else if (abierta != (p.pase == 1))
            rama = "FALLO";
          else if (rama == "-")
            rama = "ok";
        }
        p.premio = std::string("rango=") + RangoTexto(r.rango) + " premio=" + std::to_string(r.premio_zeni) +
                   " zenies=" + std::to_string(partida.Zenies()) + " cartas=" + (cartas.empty() ? "-" : cartas) +
                   " rama=" + rama;
        p.resultado = true;
        if (c38.capturas) {
          REXLOG_INFO("dbz3 another_road: c38 captura resultado_m{}_p{}", sim.MisionId(), p.pase);
          espera_bot = 12.f;
          break;
        }
      }
      pulsar(A, .3f);
      break;
    }
    case P::Recompensa:
      if (c38.capturas && !foto) {
        foto = true;
        REXLOG_INFO("dbz3 another_road: c38 captura premios_m{}", sim.MisionId());
        espera_bot = 6.f;
        break;
      }
      pulsar(A, .3f);
      break;
    case P::Creditos:
      REXLOG_INFO("dbz3 another_road: c38 creditos cap={} nodo={}", cap, Nodo().id);
      pulsar(A, 1.f);
      break;
    case P::Pausa:
      if (c38.recorrido == 1 || c38.recorrido == 2) {
        const bool salir = c38.recorrido++ == 2;
        fila = salir ? 2 : 0;
        if (salir) Confirmar(Accion::Salir);
        REXLOG_INFO("dbz3 another_road: c38 captura {}", salir ? "pausa_salir" : "pausa");
        espera_bot = 12.f;
      } else if (c38.recorrido == 3) {
        if (accion == Accion::Ninguna) fila = 1;
        pulsar(accion == Accion::Ninguna ? A : B, .3f);
      } else {
        if (c38.recorrido == 4) c38.recorrido = 5;
        pulsar(B, .3f);
      }
      break;
    case P::Error:
      REXLOG_INFO("dbz3 another_road: c38 abortado jugadas={}", c38.jugadas);
      c38.fin = true;
      break;
    default:
      break;
  }
  return m;
}
