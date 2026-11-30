# Herramientas de Infinite World (IW) y Budokai 2 (B2)

Generado el 2026-11-29 (lote HERR-IWB2). Cubre los 275 archivos de `tools/` cuyo nombre empieza por `iw` o `b2` (incluidas sus subcarpetas). Solo se ha leído: no se ha movido ni borrado nada y no se ha abierto el juego.

## Para hacer X, usa Y

Regla general: **empieza siempre por `tools/iw.py` o `tools/b2.py`**. Se lanzan desde la raíz del proyecto con `python -B -X utf8 tools/iw.py <subcomando>` (o `b2.py`); `--help` muestra la lista y `<subcomando> --help` las opciones. Ninguno abre el juego ni PCSX2.

| Para… | Usa |
|---|---|
| Comprobar que todo IW sigue sano (sin juego) | `tools/iw.py autotest` (alias `autoprueba`, `--self-check`) |
| Comprobar que todo B2 sigue sano | `tools/b2.py autotest` (alias `autoprueba`, `--self-check`) |
| Ver cursos IW, cvars y bancos disponibles | `tools/iw.py censo` |
| Ver recursos nativos de IW | `tools/iw.py activos` |
| Ver qué cvars de IW están apagadas | `tools/iw.py cvars --solo-off` |
| Ver qué cvars de B2 están apagadas | `tools/b2.py cvars --solo-off` |
| Comparar IW original (PAL/USA) con el C++ del port | `tools/iw.py cotejo limites` (o `cotejo mapa`/`focos`/`legado`/`niwe`/`ventanas`) |
| Auditar el log de 7DE (Low→Aim, semilla) | `tools/iw.py log-7de` |
| Comparar rutas de campaña IW | `tools/iw.py campana` |
| Cerrar la ronda R23 de IW | `tools/iw.py cierre-r23` |
| Saber qué herramienta IW/B2 existe y si está documentada | `tools/iw.py inventario` / `tools/b2.py inventario` |
| Preparar un guion de prueba corto de B2 (sin lanzarlo) | `tools/b2.py escenario` |
| Cotejar la carga de fases PM-23 de B2 contra el ELF PAL | `tools/b2.py carga` |
| Cotejar capas, animaciones, eventos o combate del tablero B2 | `tools/b2.py capas` / `animacion` / `eventos` / `batalla` (todo junto: `bateria`) |
| Preparar y juzgar el cierre 11 / Shenron de B2 | `tools/b2.py cierre11` |
| Comparar dos volcados de estado de B2 (juez) | `tools/b2.py juez` (varias parejas: `juez-bateria`) |
| Comprobar los modelos de B2 contra el ELF PAL | `tools/b2.py oraculo` |

Códigos de salida de ambos: 0 OK; 1 diferencias o fallo; 2 faltan datos o uso incorrecto; 3 error.

## Resumen


| Categoría | IW | B2 | Total |
|---|---|---|---|
| USAR | 23 | 17 | 40 |
| INTERNO | 119 | 25 | 144 |
| OBSOLETO | 75 | 16 | 91 |
| **Total** | 217 | 58 | 275 |

Criterio (automático, revisable):
- **USAR**: lo invocan `iw.py`/`b2.py` o lo nombra la documentación de `docs/`.
- **INTERNO**: lo llama otro archivo de `tools/`; no se usa directamente.
- **OBSOLETO**: nadie lo llama; solo aparece (o ni eso) en informes de `studies 5/` y `mod center hd/`. Suelen ser sondas de un solo uso. Los `.md`, `.json` y `.cpp` sueltos se clasifican igual: sin referencia, son restos de entregas.
- Limitación: la búsqueda es por nombre de archivo. Un script que se invoque construyendo el nombre dinámicamente no se detecta; por eso lo OBSOLETO solo se *propone* mover a `tools/_archivo/` (no se borra, y se puede devolver).


## Infinite World (iw*)

| Archivo | Qué hace | Entradas / salidas | Quién lo llama | Modificado | Recomendación |
|---|---|---|---|---|---|
| `iw.py` | Infinite World: entrada unica CLI para inventario, censo, activos, cotejos, autopruebas y auditoria de cvars OFF (HIW/HIWB, NIWA-NIWG y herramientas base). | ent: --repo, --trabajo, --afs, --pal, --idioma…; sal: --json, --json, --md | tools: aceptacion.py, assets_censo.py, assets_censo_explorar.py (+463); docs: 02_mods/COMO_HACER_MODS.md, 03_formatos/CAPSULAS_B3.md (+35); estudios: 441; mod center: 25 | 2026-11-29 | USAR |
| `iw_7dd.py` | Cotejo 7DD/906 sin juego ni PCSX2: registros, estados PAL y banco causal. | ent: --raiz, --log, --referencia, --parejas, --p2s…; sal: --salida | docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `iw_7de_log.py` | Comprueba la transición Low → Aim en un log de prueba de Stop Cell (7DE). | sin args; sal: pantalla | iw.py/b2.py; tools: iw.py; docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `iw_animaciones_N.py` | Animaciones DURANTE IW: entrada por mando, RAM por contador; sin piloto. | ent: --indices, --copia, --faltantes, --esperar-pid; sal: pantalla | tools: dif_mapa_iw_eu.py, iw_revision_Z.py, prueba_rutas.py; estudios: 5 | 2026-10-31 | INTERNO |
| `iw_animaciones_N_resumen.py` | Compara los clips observados, sin aprobar acciones ausentes ni huecos de RAM. | sin args; sal: pantalla | tools: astra_iw_auditoria.py, iw_revision_Z.py, iwx_censo.py (+1); estudios: 2 | 2026-10-31 | INTERNO |
| `iw_ap_F_integracion.md` | AP0/4/5/8/9 solIWF — codigo y contraste offline, integracion pendiente | — | estudios: 1 | 2026-10-31 | OBSOLETO |
| `iw_ap_F_integrado.md` | AP solIWF — integracion en consumidores reales | — | tools: iw_ap_F_integracion.md; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_ap_F_integrado_pruebas.py` | Consumidores de integracion extraidos: AP9/0/5, audio y PasosAp. Sin juego/build del juego. Si iw_azar aun no existe, declara el limite del doble de contrato en | ent: --tmp, --juego; sal: pantalla | tools: iw_ap_F_integrado.md, prueba_rutas.py; estudios: 2 | 2026-10-31 | INTERNO |
| `iw_ap_F_integrar.py` | Preparacion de integracion AP: respalda fuentes y clasifica corpus ya medido. | ent: --bundle, --referencia; sal: pantalla | tools: prueba_rutas.py; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_ap_F_investigar.py` | AP solIWF: fuentes retail, aliases y recursos de boca; solo lectura del juego. | ent: --tmp, --juego, --decomp, --asm, --elf; sal: pantalla | tools: prueba_rutas.py; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_ap_F_pruebas.py` | Contraste AP contra instrucciones EE y bancos retail. Sin juego/build de juego. | ent: --tmp, --juego, --elf-eu; sal: pantalla | tools: iw_ap_F_integracion.md, prueba_rutas.py; estudios: 2 | 2026-10-31 | INTERNO |
| `iw_audio_F_evidencias.md` | solIWF — audio, entrega parcial comprobada (31/10/2026) | — | tools: iw_audio_F_reverb.md; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_audio_F_investigar.py` | Evidencia local solIWF; solo lectura retail, resultados en --tmp existente. | ent: --tmp, --juego, --modulo, --ee, --rng-global; sal: pantalla | tools: iw_audio_F_evidencias.md, prueba_rutas.py; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_audio_F_pruebas.py` | Pruebas solIWF focalizadas. No compila ni arranca el juego. | ent: --tmp, --juego, --especificacion, --elf-eu, --solo-verificar…; sal: pantalla | tools: iw_audio_F_evidencias.md, iw_audio_F_reverb.md, prueba_rutas.py; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_audio_F_reverb.md` | solIWF — reverb3/050A y salida comun implementadas | — | tools: iw_audio_F_evidencias.md; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_audio_F_reverb_original.py` | LIBSD/AMSOUND del jugador: parametros de reverb mediante MIPS original. | ent: --juego, --tmp, --inventario, --respaldo; sal: pantalla | tools: iw_audio_F_reverb.md, iw_audio_F_reverb_pruebas.py, prueba_rutas.py; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_audio_F_reverb_pruebas.py` | Ensayo focalizado de reverb/salida IW. Sin juego ni compilacion del juego. | ent: --juego, --tmp, --solo-dsp; sal: --solo-salida | tools: iw_audio_F_pruebas.py, iw_audio_F_reverb.md, prueba_rutas.py; estudios: 3 | 2026-11-02 | INTERNO |
| `iw_campana.py` | IW: pruebas de campaña aisladas, con selección explícita de imagen y misión. | ent: --region, --copia, --copias, --exe, --turbo…; sal: --salida | iw.py/b2.py; tools: iw.py, prueba_rutas.py; estudios: 9 | 2026-11-20 | USAR |
| `iw_campana_requisitos.json` | (sin descripción) | — | tools: iw_campana.py; estudios: 4 | 2026-11-12 | INTERNO |
| `iw_capsulas_F4_datos.py` | Lectura de las tablas originales de microprogramas VU y material AMO. | ent: --tmp; sal: pantalla | tools: iw_capsulas_F4_entrega.md, prueba_rutas.py; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_capsulas_F4_entrega.md` | solIWF / F4 — simulacion AME972 integrada; dibujo completo pendiente | — | estudios: 1 | 2026-10-31 | OBSOLETO |
| `iw_capsulas_F4_original.py` | Ejecuta spawn/update AME retail en RAM controlada; no arranca ningun juego. | ent: --tmp, --frames, --paso; sal: pantalla | tools: iw_capsulas_F4_entrega.md, iw_capsulas_F5_entrega.md, prueba_rutas.py; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_capsulas_F4_vu.py` | Desensamblado VU acotado del ELF, sin ensambladores externos. | ent: --indice; sal: pantalla | tools: iw_capsulas_F4_entrega.md, iw_capsulas_F5_entrega.md; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_capsulas_F5_entrega.md` | solIWF / F5 — audio real conectado; referencia PCSX2 y correcciones AME/GS | — | estudios: 2 | 2026-10-31 | OBSOLETO |
| `iw_capsulas_F5_estado.py` | Analiza estados ORIGINALES guardados por el arnes, sin ejecutar otra VM. | ent: --micros; sal: pantalla | tools: iw_capsulas_F5_entrega.md; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_capsulas_F5_pcsx2.py` | Referencia CapsulePick: instancia propia, arnes de cuadros y estados existentes. | ent: --instancia, --tmp, --estado, --calentar, --fondo; sal: --out | tools: iw_capsulas_F5_entrega.md, prueba_rutas.py; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_capsulas_F5_rng.py` | Sitios originales Memory(32); solo lectura del ELF, sin cambiar RNG ajeno. | sin args; sal: pantalla | tools: prueba_rutas.py; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_capsulas_F_datos.py` | Inventario de solo lectura CapsulePick; no copia assets al proyecto. | ent: --ame; sal: --out | tools: iw_capsulas_F4_datos.py, iw_capsulas_F4_original.py, iw_capsulas_F5_estado.py (+4); estudios: 1 | 2026-10-31 | INTERNO |
| `iw_capsulas_F_integracion.md` | solIWF — continuacion bloque4 PARCIAL, 31/10/2026;993/994 sin activar normalmente | — | tools: iw_capsulas_F4_entrega.md; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_censo.py` | Censa los minijuegos IW, los valores compilados y la cobertura offline. | ent: --raiz, --afs, --autoprueba; sal: --json, --md | iw.py/b2.py; tools: iw.py, iw_cotejo.py, iw_niwc/iw_activos.py; docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `iw_cierre_r23.py` | PM-18: proyecta registros IW a una tabla; no ejecuta el arnés ni el juego. | sin args; sal: pantalla | iw.py/b2.py; tools: iw.py | 2026-11-22 | USAR |
| `iw_codigo_Z.py` | Localiza definiciones recompiladas ignoradas por el buscador del harness. | sin args; sal: pantalla | estudios: 2 | 2026-10-31 | OBSOLETO |
| `iw_cotejo.py` | Coteja focos de Infinite World sin lanzar el juego ni PCSX2. | ent: --listar, --todos, --autoprueba, --trazas, --gs…; sal: --json | iw.py/b2.py; tools: iw.py, iw_niwb/cotejo.py; docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `iw_datos_Z.py` | Oráculo offline del disco del jugador: códigos/AMM y tabla de Piccolo. | sin args; sal: pantalla | tools: prueba_rutas.py; estudios: 2 | 2026-10-31 | INTERNO |
| `iw_entrega_Z.py` | Hojas de evidencia ya capturada; no confunde fase con mismo fotograma. | sin args; sal: pantalla | tools: prueba_rutas.py; estudios: 2 | 2026-10-31 | INTERNO |
| `iw_estados.py` | iw_estados.py N claves... : savestates de IW EU justo al empezar cada minijuego (clave 0x7D0-0x7E1), en la instancia N de la granja. Parte del estado 04 (menu); | sin args; sal: pantalla | tools: dorados/iw_estados.json, iw_estados_usa.py, iwx_estados.cpp (+1); estudios: 9 | 2026-11-06 | INTERNO |
| `iw_estados_Z.py` | Pruebas focales por contador: carga real y pilotos que deben acertar. | ent: --claves, --copia; sal: pantalla | tools: prueba_rutas.py; estudios: 3 | 2026-10-31 | INTERNO |
| `iw_estados_usa.py` | iw_estados_usa.py N claves... : savestates de IW USA (partida 100 %, tarjeta iw_usa100.ps2) justo al empezar cada minijuego (clave 0x7D0-0x7E1), en la instancia | sin args; sal: pantalla | tools: dorados/iw_estados.json; estudios: 4 | 2026-11-06 | INTERNO |
| `iw_evidencia.py` | Comparador offline de capturas PNG OFF/ON, adaptado del lote NIWJ. | sin args; sal: pantalla | docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `iw_libre.py` | IW campo a pie como un jugador: palanca, dash y salto por mando virtual (dbz3_input.req), estado REAL leido de RAM. | ent: --copia, --env, --final, --rafaga; sal: pantalla | estudios: 2 | 2026-10-31 | OBSOLETO |
| `iw_midi_F_datos.py` | Capsulas: datos del jugador y ejecucion de MODMIDI retail, solo lectura. | ent: --tmp, --inventario, --sintesis; sal: pantalla | tools: prueba_rutas.py; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_midi_F_entrega.md` | solIWF / F3 — RPC13 real; RPC14 y transición10 con contratos de host explícitos | — | tools: iw_capsulas_F4_entrega.md; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_mips/alcance7dd.py` | Fase 1 (7/11): cuanto tarda el Piccolo ORIGINAL del 0x7DD en alcanzar a un jugador QUIETO, con varias semillas. | ent: --pool, --n, --limite, --sal, --semilla0…; sal: pantalla | estudios: 6 | 2026-11-07 | OBSOLETO |
| `iw_mips/audita7dd.py` | Diagnostico F2 offline: no conecta con PCSX2 ni lanza procesos. | ent: --usa, --indice, --perfil, --cap, --p2s; sal: --salida | tools: iw_niwb/_focos.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/bubbles.py` | Fase 0E: ejecuta la logica ORIGINAL de Bubbles (IW EU) desde el ELF del jugador con ee.py. | ent: --log; sal: --salida | tools: _iw_cotejo_focos.py, _iw_cotejo_neon.py, bateria_noche.py (+16); estudios: 5 | 2026-11-07 | INTERNO |
| `iw_mips/campo.py` | Tanda3 (8/11): reejecuta en ee.py la funcion por campo (s_SPACE 0x31F280) del 0x7D0 desde las parejas A->B de cap_campo.py y compara lo que escribe con B. Uso:  | ent: --base, --n, --ver; sal: pantalla | estudios: 2 | 2026-11-08 | OBSOLETO |
| `iw_mips/campo_espejo.py` | Tanda3 (8/11): espejo DESDE CERO del 0x7D0 (como lo hara src/iw_mips_campo.inl): imagen = ELF + #ITM + punteros; el init original 0x323840 llena G; s_SPACE 0x31 | ent: --n, --ver; sal: pantalla | estudios: 2 | 2026-11-08 | OBSOLETO |
| `iw_mips/cap_7d7.py` | N2 (noche 6-7/11): dorado CON SEMILLA de la esquiva de Freezer (IW EU 0x7D7) en PCSX2 (plaza pool_N ya lanzada). | ent: --seg, --seco; sal: --salida | tools: iw_mips/cap_7d8.py, iw_mips/cap_7dd.py, iw_mips/cap_7de.py (+4); estudios: 5 | 2026-11-07 | INTERNO |
| `iw_mips/cap_7d8.py` | N2 (noche 6-7/11): dorado CON SEMILLA de la esquiva de Piccolo (IW EU 0x7D8, Viewer_UpdatePoseRotationInput 0x32DC80). | ent: --seg, --cargar, --seco; sal: --salida | tools: prueba_rutas.py; estudios: 4 | 2026-11-07 | INTERNO |
| `iw_mips/cap_7dd.py` | N2 (noche 6-7/11): dorado por MUESTREO de la CPU de Piccolo del 0x7DD (EU Piccolo_sCPUScript 0x3638C0) en PCSX2. | ent: --seg, --muestras, --cargar, --seco; sal: --salida | tools: iw_mips/cap_tick7dd.py | 2026-11-07 | INTERNO |
| `iw_mips/cap_7de.py` | N2 (noche 6-7/11): dorado de las marcas de Cell del 0x7DE (EU Char_InitTrailMarkerRandom 0x31D8F0) en PCSX2. | ent: --seg, --cargar, --seco, --semilla-azar, --recargar; sal: --salida | estudios: 4 | 2026-11-07 | OBSOLETO |
| `iw_mips/cap_7e1.py` | Dorado de MSN019 (IW EU 0x7E1) en PCSX2: solo LECTURA de RAM por PINE (plaza pool_N ya lanzada). | ent: --seg, --cargar; sal: --salida | tools: iw_mips/msn019.py, prueba_rutas.py; estudios: 2 | 2026-11-07 | INTERNO |
| `iw_mips/cap_campo.py` | Tanda3 (8/11): dorado por PAREJAS de cuadros de una funcion por campo de los minijuegos de campo MSNMW de IW (0x7D0/7D2/7D9/7DF comparten codigo; EU, PCSX2 PINE | ent: --parejas, --fn, --paso, --teleport, --seco; sal: --salida | tools: iw_mips/cap_mapa.py; estudios: 8 | 2026-11-08 | INTERNO |
| `iw_mips/cap_ia.py` | N2 (noche 6-7/11): sonda en anillo de la IA de persecucion s_len_3_2f (EU 0x31A940) en PCSX2 (plaza ya lanzada). | ent: --seg, --cargar, --slot-estado, --seco, --modo; sal: --salida, --guardar-tras | estudios: 1 | 2026-11-07 | OBSOLETO |
| `iw_mips/cap_mapa.py` | tanda4 iw-mapa (8/11): dorado por PAREJAS del manejador de mandos del mapa de Dragon Mission de IW (EU, PCSX2 PINE). Como cap_campo.py: un trampolin sustituye l | ent: --fn, --parejas, --lanzar, --pool, --seco; sal: --salida | estudios: 4 | 2026-11-08 | OBSOLETO |
| `iw_mips/cap_tick7dd.py` | P1 (7/11): dorado por PAREJAS de cuadros del tick de Piccolo en el 0x7DD (EU, PCSX2 PINE). Solo lee y copia. | ent: --seg, --parejas, --seco; sal: --salida | tools: iw_mips/persecucion.py; estudios: 2 | 2026-11-07 | INTERNO |
| `iw_mips/cell.py` | Marcas ORIGINALES de la carrera de Cell (IW EU 0x7DE, Char_InitTrailMarkerRandom 0x31D8F0) ejecutadas con ee.py. | ent: --cap, --log; sal: pantalla | nadie | 2026-11-07 | OBSOLETO |
| `iw_mips/comparar.py` | Comparador cuadro a cuadro generico (T2-A, 7/11) para cualquier clave 0x7D0-0x7E1: dorado (PCSX2 o el interprete del ELF) frente a un espejo (el C++ del juego,  | ent: --tick, --ignorar, --entradas, --mapa, --tol…; sal: pantalla | iw.py/b2.py; tools: _iw_cotejo_focos.py, _iw_cotejo_neon.py, b3hd_conv/lamina.py (+10); estudios: 10 | 2026-11-07 | USAR |
| `iw_mips/comparar_trad.py` | (sin descripción) | ent: --datos, --max-dif; sal: pantalla | iw.py/b2.py; tools: iw.py, iw_cotejo.py; estudios: 1 | 2026-11-20 | USAR |
| `iw_mips/detector.py` | Detector de puentes (T2-A, 7/11): que le falta al interprete (src/iw_mips.*, tools/iw_mips/ee.py) para ejecutar la funcion de entrada de un minijuego de IW (ELF | ent: --prof, --autoprueba, --mudos; sal: --json, --md | estudios: 9 | 2026-11-11 | OBSOLETO |
| `iw_mips/disparo_aim.py` | F1: Aim Cell vivo, sin carga, con movimiento digital y Timer_SetSlot originales. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_low.py; estudios: 2 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_arranque.py` | F1: arranque de seguimiento Cell para angulos cero o muy pequenos. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_viewer_orbita.py; estudios: 2 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_banco.py` | F1: bancos OFFLINE de disparo; nunca abre juego ni PCSX2. | ent: --elf-eu, --elf-us, --ghidra, --manifiesto, --filas…; sal: --salida, --salida, --salida | tools: _iw_cotejo_focos.py, _iw_cotejo_neon.py, iw_cotejo.py (+17); docs: 04_herramientas/TOOLS.md; estudios: 4 | 2026-11-10 | USAR |
| `iw_mips/disparo_caducidad.py` | F1: CheckTimeUp -> GameOver -> WaitResult -> entrada ApplyResult, offline. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_resultado.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_continuo.py` | IW-F05b: banco CONTINUO de 7DE (Stop Cell) EU, sin teclas, de Ready a ApplyResult. Sin juego ni emulador. | ent: --continuo, --juego; sal: --json | estudios: 4 | 2026-11-12 | OBSOLETO |
| `iw_mips/disparo_derrota.py` | F1: Fire agotado/altura limite -> GameOver -> WaitResult, offline. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_caducidad.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_ee.py` | F1: contrato PMFHL.LW de Ee y compatibilidad con la extension local antigua. | ent: ; sal: --salida | tools: iw_mips/disparo_geometria.py, iw_mips/disparo_perseguidor.py, iw_mips/disparo_regeneracion.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_esperas.py` | F1: fases de ESPERA de Fire Cell EU/USA con temporizador original. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_fire.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_fases.py` | F1: carga Cell EU/USA con mundo controlado, estrictamente offline. | ent: --elf-eu, --elf-us; sal: --salida | tools: _iw_cotejo_neon.py, iw_mips/disparo_aim.py, iw_mips/disparo_esperas.py (+3); estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_fire.py` | F1: entrada Fire0->espera1->Fire2, temporizador/camaras originales. | ent: --elf-eu, --elf-us; sal: --salida | tools: _iw_cotejo_neon.py, iw_mips/disparo_geometria.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_geometria.py` | F1: Fire2 Cell con helpers matematicos originales y mundo controlado. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_derrota.py, iw_mips/disparo_matematica.py, iw_mips/disparo_perseguidor.py (+2); estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_inicio.py` | F1: Start y ResetScene originales EU/USA enlazados hasta entrada Aim. | ent: --elf-eu, --elf-us; sal: --salida | estudios: 1 | 2026-11-10 | OBSOLETO |
| `iw_mips/disparo_intro.py` | F1: PreIntro -> Intro -> Ready -> entrada Aim originales EU/USA, offline. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_inicio.py, iw_mips/disparo_ronda.py; estudios: 6 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_low.py` | F1: LowEnergyWait Cell EU/USA y continuo Aim->Low->Aim->Fire, sin juego. | ent: --elf-eu, --elf-us; sal: --salida | tools: _iw_cotejo_neon.py, iw_niwd/_limites.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_marcas.py` | F1: marcas Cell y Memory originales EU/USA, semillas continuas sin puentes. | ent: --elf-eu, --elf-us, --referencia-eu; sal: --salida | tools: iw_mips/disparo_arranque.py, iw_mips/disparo_mundo.py, iw_mips/disparo_perseguidor.py (+3); estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_matematica.py` | F1: helpers soft-double originales frente a aritmetica binaria independiente. | ent: --elf-eu, --elf-us; sal: --salida | estudios: 1 | 2026-11-10 | OBSOLETO |
| `iw_mips/disparo_mira.py` | F1: movimiento DIGITAL de mira Cell desde el ELF EU/USA, sin juego. | ent: --elf-eu, --elf-us; sal: --salida | tools: _iw_cotejo_neon.py, iw_mips/disparo_aim.py, iw_mips/disparo_fire.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_mundo.py` | F1: arranque original del contexto Cell y sus cinco marcas, EU/USA. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_perseguidor.py, iw_mips/disparo_regeneracion.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_perseguidor.py` | F1: perseguidor original de marcas Cell EU/USA, sin servicios simulados. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_arranque.py, iw_mips/disparo_ronda.py, iw_mips/disparo_seguimiento.py (+2); estudios: 2 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_ready.py` | F1: Ready de Cell EU/USA con Timer_TickSlot original, estrictamente offline. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_aim.py, iw_mips/disparo_esperas.py, iw_mips/disparo_intro.py (+1); estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_regeneracion.py` | F1: regeneracion/despacho original de marcas al terminar dash de Cell. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_perseguidor.py, iw_mips/disparo_seguimiento.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_resultado.py` | F1: ApplyResult Cell, rango/premio solicitado y bloque de resultados offline. | ent: --elf-eu, --elf-us; sal: --salida | estudios: 1 | 2026-11-10 | OBSOLETO |
| `iw_mips/disparo_ronda.py` | F1: SetupRound original EU/USA y continuo de inicio, sin juego ni emulador. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_inicio.py, iw_mips/disparo_viewer_inicio.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_seguimiento.py` | F1: rama de seguimiento de Char_PoseUpdateSteer y entrada de pose2. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_arranque.py; estudios: 2 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_viewer_agotamiento.py` | F1: agotamiento 7D8 y continuidad Active -> espera -> resultado, offline. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_viewer_inicio.py, iw_mips/disparo_viewer_input.py, iw_mips/disparo_viewer_orbita.py (+2); estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_viewer_cuadro.py` | F1: enlace offline estado(Input incluye orbita) -> Viewer_Update EU/USA. | ent: --elf-eu, --elf-us; sal: --salida | estudios: 1 | 2026-11-10 | OBSOLETO |
| `iw_mips/disparo_viewer_inicio.py` | F1: Start/Intro/Countdown/SetupRound/Ready Viewer7D8, banco offline EU/USA. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_viewer_input.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_viewer_input.py` | F1: Viewer Input/ClearPrompt originales y continuidad hasta resultado EU/USA. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_viewer_input_orbita.py, iw_mips/disparo_viewer_update.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_viewer_input_orbita.py` | F1: enlace original Input -> orbita7D8 EU/USA en un mismo estado EE. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_viewer_cuadro.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_viewer_orbita.py` | F1: decisiones de orbita Viewer7D8 EU/USA, sin juego ni C++. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_viewer_input_orbita.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_viewer_planificador.py` | F1: planificador/azar Viewer EU/USA y consumidor de pose con RNG original. | ent: --elf-eu, --elf-us; sal: --salida | estudios: 1 | 2026-11-10 | OBSOLETO |
| `iw_mips/disparo_viewer_pose.py` | F1: consumidor de pose7D8 EU/USA, geometria y entradas1/2 originales. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_viewer_orbita.py, iw_mips/disparo_viewer_planificador.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_viewer_resultado.py` | F1: resultado y espera de camara 7D8 originales EU/USA, offline. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_viewer_agotamiento.py, iw_mips/disparo_viewer_pose.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/disparo_viewer_update.py` | F1: umbrales/eventos Viewer_Update originales EU/USA y enlace con estados. | ent: --elf-eu, --elf-us; sal: --salida | tools: iw_mips/disparo_viewer_cuadro.py; estudios: 1 | 2026-11-10 | INTERNO |
| `iw_mips/ee.py` | Interprete propio (MIT) del EE R5900 de PS2, subconjunto entero + COP1 + VU0 macro. | sin args; sal: pantalla | tools: _iw_cotejo_focos.py, b2_oraculo/README.md, b2_oraculo/oraculo_b2.py (+60); docs: 04_herramientas/TOOLS.md; estudios: 203 | 2026-11-13 | USAR |
| `iw_mips/fpu_hw.py` | dia1E6: la FPU del interprete (ee.py y src/iw_mips.cpp) frente a los vectores de HARDWARE de ps2autotests. | sin args; sal: pantalla | tools: iw_mips/ee.py, prueba_rutas.py; estudios: 3 | 2026-11-07 | INTERNO |
| `iw_mips/fpu_hw_vectores.json` | (sin descripción) | — | estudios: 1 | 2026-11-06 | OBSOLETO |
| `iw_mips/freezer.py` | Esquiva ORIGINAL de Freezer (IW EU 0x7D7, Char_PoseInputTransition 0x35DF50) ejecutada desde el ELF con ee.py. | ent: --log, --cap; sal: pantalla | tools: bateria_noche.py, iw_mips/piccolo.py, listo_noche.py (+1); estudios: 3 | 2026-11-07 | INTERNO |
| `iw_mips/g3_hojas.py` | R23 G3: hojas PCSX2 / port en cuadros exactos. El port se pausa en 4 cuadros separados 200 (G3_<clave>.toml); las | sin args; sal: pantalla | estudios: 2 | 2026-11-21 | OBSOLETO |
| `iw_mips/g3_pantalla.py` | R23 G3 en pantalla: que partes de la semantica del GS usan las primitivas 2D del original (oraculo, 4250..5050) y cuales NO reproduce el pintor del port (src/iw | sin args; sal: pantalla | estudios: 2 | 2026-11-20 | OBSOLETO |
| `iw_mips/gs_captura.py` | TRAD/1: captura del dibujo del oraculo. Cada envio de DMA del juego al GS (canal 2, GIF) o al VIF1 (canal 1) se recorre (cadena de DMA incluida) y se traduce a  | sin args | tools: b2_oraculo/oraculo_b2.py, b2_oraculo/volcar_b2.py, iw_mips/orac_g23.py (+1); estudios: 2 | 2026-11-13 | INTERNO |
| `iw_mips/gs_primitivas.py` | TRAD/2-3: gemelo de referencia de src/iw_gs_traductor.cpp (ordenes GS -> primitivas con su contexto) y prueba P3. | ent: --exe; sal: pantalla | tools: b2_oraculo/volcar_b2.py, iw_mips/comparar_trad.py, iw_mips/g3_pantalla.py; estudios: 3 | 2026-11-13 | INTERNO |
| `iw_mips/iw_mips_mapa.inl` | (sin descripción) | — | nadie | 2026-11-08 | OBSOLETO |
| `iw_mips/mapa_banco.py` | (sin descripción) | sin args; sal: pantalla | tools: iw_mips/mapa_casos.py, iw_mips/mapa_espejo.py, iw_mips/mapa_log.py (+4); estudios: 6 | 2026-11-10 | INTERNO |
| `iw_mips/mapa_casos.py` | tanda4 iw-mapa (10/11): banco SIN JUEGO de los flujos del mapa que el dorado de PCSX2 no cubre. El dorado de `mapa_pares.py` pulsa A/L1/R1 pero su estado (saga  | ent: --region, --verbose; sal: pantalla | estudios: 1 | 2026-11-10 | OBSOLETO |
| `iw_mips/mapa_espejo.py` | DMD (DATA_CMN 1093, hijo '#DMD' del #AMB) reubicado + #SCD de capsulas (DATA_CMN 1127) + punteros globales. Sin savestate. | sin args; sal: pantalla | tools: _iw_cotejo_focos.py, _iw_cotejo_neon.py, iw_campana.py (+6); estudios: 3 | 2026-11-12 | INTERNO |
| `iw_mips/mapa_log.py` | tanda4 iw-mapa (8/11): reejecuta en ee.py (espejo desde cero) un log del juego con DBZ3_TEST_IWMINI=1 y compara posicion de Goku, camara y casilla elegida cuadr | sin args; sal: pantalla | tools: iw_niwa/replay.py | 2026-11-08 | INTERNO |
| `iw_mips/mapa_pares.py` | tanda4 iw-mapa (8/11; region/cobertura 10/11): reejecuta en ee.py las parejas A->B que captura cap_mapa.py en PCSX2 (mandos del mapa GeneralMapScripts 0x2FE270  | ent: --region, --fn, --elf, --p2s, --pad…; sal: pantalla | estudios: 2 | 2026-11-10 | OBSOLETO |
| `iw_mips/mapa_prueba.py` | tanda4 iw-mapa (8/11): el mismo recorrido corto del mapa (aparecer, mover con palanca/cruceta/correr, quedarse sobre una casilla, confirmar) sobre (a) el savest | sin args; sal: pantalla | estudios: 1 | 2026-11-10 | OBSOLETO |
| `iw_mips/mapa_recompensas.py` | tanda4 iw-mapa (10/11): banco SIN JUEGO de las recompensas de una mision de IW (IW-A03 e IW-D01). El oraculo es el ELF del jugador ejecutado en ee.py, no una ta | ent: --region, --verbose; sal: pantalla | tools: iw_niwa/original.py | 2026-11-12 | INTERNO |
| `iw_mips/mapa_usa.py` | tanda4 iw-mapa (10/11): manifest y verificacion USA de las funciones/datos del mapa y de las recompensas de IW (IW-U01 en lo que toca a S3). No ejecuta el juego | ent: --cpp, --todo, --ventana; sal: pantalla | nadie | 2026-11-10 | OBSOLETO |
| `iw_mips/msn019.py` | MSN019 (0x7E1, Videl): reparto ORIGINAL de cada fila (Memory(32) % N = objeto oculto y Results_RespawnItem 0x2EB000 por objeto) ejecutado desde el ELF con ee.py | ent: --cap, --log; sal: pantalla | tools: prueba_rutas.py; docs: 14_frentes/escenarios_pruebas/final/s1_7e1.toml; estudios: 6 | 2026-11-07 | USAR |
| `iw_mips/orac_g23.py` | R23 G2/G3: referencia del original (oraculo) por el MISMO camino que el juego. | sin args; sal: pantalla | estudios: 2 | 2026-11-20 | OBSOLETO |
| `iw_mips/oraculo.py` | TRAD/1 (plan PLAN_TRADUCIR_NO_RECREAR): oraculo sin emulador de IW. Ejecuta el JUEGO ENTERO en ee.py desde la entrada del ELF del jugador (EU SLES_553.47) con e | ent: --limite, --pulsa, --desde, --parar, --captura…; sal: --guardar | tools: b2_oraculo/oraculo_b2.py, b2_oraculo/sdk_firmas.py, b2_oraculo/volcar_b2.py (+1); estudios: 16 | 2026-11-17 | INTERNO |
| `iw_mips/persecucion.py` | CPU ORIGINAL de Piccolo en el 0x7DD (IW EU, Piccolo_sCPUScript 0x3638C0) ejecutada desde el ELF con ee.py. | ent: --cap, --p2s, --wcf, --log, --pcsx2…; sal: pantalla | tools: _iw_cotejo_neon.py, iw_7dd.py, iw_cotejo.py (+3); docs: 04_herramientas/TOOLS.md; estudios: 12 | 2026-11-12 | USAR |
| `iw_mips/piccolo.py` | dia1E4: esquiva ORIGINAL de Piccolo (IW EU 0x7D8, Viewer_UpdatePoseRotationInput 0x32DC80) ejecutada del ELF con ee.py. | ent: --log, --cap; sal: pantalla | tools: prueba_rutas.py; estudios: 2 | 2026-11-07 | INTERNO |
| `iw_mips/raiz7dd.py` | Raiz animada de Piccolo en el 0x7DD (= src/iw_mips.cpp persecucion::Raiz). Lee la copia del jugador; nada al repo. | sin args; sal: pantalla | tools: iw_mips/persecucion.py; estudios: 2 | 2026-11-07 | INTERNO |
| `iw_mips/rayo7dd.cpp` | SPDX-License-Identifier: MIT | — | tools: iw_7dd.py, iw_mips/persecucion.py; estudios: 2 | 2026-11-07 | INTERNO |
| `iw_mips/sintetica7dd.py` | Sesion sintetica del espejo del 0x7DD (iw_7dd_raiz, 7/11): jugador QUIETO donde estaba en el dorado del tick y Piccolo entrando donde entro en el original. El c | ent: --campos, --sin-raiz, --raiz-previa, --sin-raiz-previa, --cintura…; sal: --salida | estudios: 5 | 2026-11-12 | OBSOLETO |
| `iw_mips/sonda_meta.py` | Fase 1 (7/11): lee en el ORIGINAL (PCSX2 del pool, solo lectura por PINE) el estado de la meta de los minijuegos de campo (MSNMW): objeto oculto +0x16A4/+0x16A6 | ent: --pool, --solo-ancho, --sal; sal: pantalla | estudios: 1 | 2026-11-07 | OBSOLETO |
| `iw_mips/trad_escenarios.py` | (sin descripción) | sin args; sal: pantalla | tools: iw_mips/orac_g23.py | 2026-11-20 | INTERNO |
| `iw_mips/tramo7dd.py` | Tramo libre del espejo del 0x7DD desde un estado del dorado del tick (iw_7dd_raiz, 7/11). Copia el estado A de la pareja --desde (Piccolo, su work, la tarea, la | ent: --desde, --hasta, --sin-raiz, --col-original, --extra…; sal: --salida | estudios: 3 | 2026-11-10 | OBSOLETO |
| `iw_niwa/niwa.py` | NIWA: flujo M11 sin emulador y cotejo de un log del port. | ent: --repo, --self-check, --afs, --sin-7d0, --paso…; sal: pantalla | iw.py/b2.py; tools: iw.py; docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `iw_niwa/original.py` | Sondas de Dragon Mission sobre el ELF PAL: sólo lógica de frontera, sin juego. | sin args | tools: b2_oraculo/banco.py, iw_niwa/niwa.py, iw_niwa/replay.py | 2026-11-24 | INTERNO |
| `iw_niwa/replay.py` | Adaptador del log existente mapa_log: repite el mando grabado, no inventa ticks. | sin args | tools: iw_niwa/niwa.py | 2026-11-24 | INTERNO |
| `iw_niwb/_focos.py` | Productores de pares: entradas idénticas, salidas EE y C++ independientes. | sin args | tools: iw_niwb/cotejo.py | 2026-11-24 | INTERNO |
| `iw_niwb/_sonda_cpp.py` | Compila únicamente los fragmentos C++ medidos (la copia conserva los bytes). | sin args | tools: iw_niwb/_focos.py, iw_niwb/cotejo.py, iw_niwd/_limites.py (+1) | 2026-11-24 | INTERNO |
| `iw_niwb/cotejo.py` | Cotejo IW: bancos PAL vs C++ compilado, con acceso a los modos de HIWB. | ent: --todos, --listar, --autoprueba, --legado, --foco…; sal: --json | iw.py/b2.py; tools: iw.py; docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `iw_niwc/catalogo.txt` | (sin descripción) | — | nadie | 2026-11-24 | OBSOLETO |
| `iw_niwc/iw_activos.py` | NIWC: inventario de activos IW y sondas de su ELF PAL, sin juego ni PCSX2. | ent: --raiz, --pal, --idioma, --catalogo, --autoprueba; sal: --salida | iw.py/b2.py; tools: iw.py; docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `iw_niwd/_limites.py` | Nuevos bancos NIWD: original ejecutado y fragmentos del port compilados. | sin args | iw.py/b2.py; tools: iw.py | 2026-11-24 | USAR |
| `iw_niwd/_rango.py` | Banco de rango 7D7: vectores de disparo_banco, respaldo C++ real. | sin args | nadie | 2026-11-24 | OBSOLETO |
| `iw_oraculos_elf.py` | Infinite World: oraculos offline de los ELF EU (SLES_553.47) y USA (SLUS_218.42). | sin args; sal: pantalla | docs: 04_herramientas/TOOLS.md; estudios: 1 | 2026-11-24 | USAR |
| `iw_original_lote.py` | iw_original_lote.py (B4, studies 5) - graba en el IW ORIGINAL (PCSX2 por PINE) los 18 minijuegos, uno tras otro, sin humano. | sin args; sal: pantalla | tools: comparar_iw_lote.py, prueba_rutas.py; estudios: 2 | 2026-10-24 | INTERNO |
| `iw_revision_Z.py` | Evidencia IW por contador; instancia zeta privada, sin cambiar sonda compartida. | ent: --claves, --instancia, --copia, --etapa; sal: pantalla | tools: dif_mapa_iw_eu.py, prueba_rutas.py; estudios: 9 | 2026-11-06 | INTERNO |
| `iw_sol9.py` | Evidencia reproducible de sol-IW9; nunca borra ni abre mas de dos juegos. | ent: --fallo, --saltar, --clave, --personaje, --completo…; sal: pantalla | tools: campo_F_evidencias.md, iw_sol9_fuentes.md, iw_sol9_original.py (+2); estudios: 3 | 2026-10-31 | INTERNO |
| `iw_sol9_fuentes.md` | sol-IW9: referencias verificadas y límites de las medidas | — | estudios: 1 | 2026-10-31 | OBSOLETO |
| `iw_sol9_original.py` | IW9: medir el original por campos, con la reserva PCSX2 y sin contar ventanas ajenas. | ent: --clave, --meta-x, --meta-z, --pid, --padre; sal: pantalla | tools: iw_sol9.py, iw_sol9_fuentes.md; estudios: 5 | 2026-11-06 | INTERNO |
| `iw_sol9c.py` | Arnes IW9c: evidencia aislada, ejecutables fijados y registro de comandos. | ent: --clave, --pasos, --exito, --continuo, --edad…; sal: pantalla | tools: campo_F_evidencias.md, prueba_rutas.py; estudios: 1 | 2026-10-31 | INTERNO |
| `iw_sol9c_audio.py` | Inventario AP/SESQ retail de IW9c (offline, sin reproduccion sonora). | ent: --juego, --assembly, --inicio, --fin; sal: --salida | nadie | 2026-10-31 | OBSOLETO |
| `iw_sol9c_original.py` | IW9c: campo y fracaso retail, instancia propia y contador PAL por PINE. | ent: --instancia, --pose, --exito; sal: pantalla | tools: prueba_rutas.py | 2026-10-31 | INTERNO |
| `iw_sol9c_pose.py` | Oraculo de puntos de cuerpo: RAM EE de estados originales conservados. | ent: --original, --port; sal: pantalla | tools: prueba_rutas.py | 2026-10-31 | INTERNO |
| `iw_temblor.py` | Curvas de camara IW por cuadro, con entrada de mando (sin piloto). | ent: --claves, --instancia, --copia, --etapa, --plan…; sal: --salida | tools: dif_mapa_iw_eu.py, iw_revision_Z.py; estudios: 6 | 2026-11-06 | INTERNO |
| `iw_temblor_resumen.py` | Resume curvas IW: cambios de signo dentro de un plano, nunca entre cortes. | ent: --datos, --antecedentes, --tabla; sal: --salida | tools: iw_revision_Z.py; estudios: 2 | 2026-10-31 | INTERNO |
| `iw_visual_original.py` | iw_visual_original.py (fase 1, 7/11) - graba en video el minijuego ORIGINAL de IW desde su savestate del pool de PCSX2. | sin args; sal: pantalla | docs: 14_frentes/escenarios_pruebas/final/c1-iw-escenas/LEEME.md; estudios: 11 | 2026-11-07 | USAR |
| `iwx_altura_cell.cpp` | Lectura real del ELF del jugador y rechazos de entradas incompatibles. | — | estudios: 2 | 2026-11-03 | OBSOLETO |
| `iwx_ancla.py` | Identidad del ancla corporal: RAM original retenida o muestreo B3 de lectura sola. | ent: --serie; sal: --salida | tools: iwx_ancla_focal.py; estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_ancla_focal.py` | Una partida para cotejar el cache corporal B3 con su matriz de hueso real. | ent: --clave, --candidato; sal: pantalla | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_audio_consumidor.py` | Cruza el consumidor ADX original con instantaneas retenidas de Serpiente. | ent: --elf, --original, --bancos, --oraculo, --capturas; sal: --salida | estudios: 5 | 2026-11-03 | OBSOLETO |
| `iwx_audio_fases.py` | Solicitudes ADX de las fases de Serpiente: instrucciones EU, entradas sinteticas. | ent: --elf, --inventario, --bancos, --oraculo; sal: --salida | estudios: 4 | 2026-11-03 | OBSOLETO |
| `iwx_bubbles_audio.py` | Lectura pura de voz/boca BBR; no confunde pedir ADX con oirlo en la salida. | ent: --serie, --continuacion; sal: --salida | tools: iwx_original_cuadros.py; estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_bubbles_audio_cpp.cpp` | Reproduce la orden/tiempo BBR contra RAM retenida y prueba PCM sin altavoces. | — | estudios: 2 | 2026-11-03 | OBSOLETO |
| `iwx_bubbles_audio_focal.py` | Una focal del inicio de voz BBR: recursos, fase y solicitud unica. | ent: --revisar; sal: pantalla | estudios: 2 | 2026-11-03 | OBSOLETO |
| `iwx_bubbles_caza.py` | Bubbles 7D1: el jugador se acerca de verdad y se mide la maquina. | ent: --tecla, --ms, --clave, --gp2, --esperar…; sal: pantalla | estudios: 5 | 2026-11-04 | OBSOLETO |
| `iwx_bubbles_dibujo.py` | Lee IWPB1 del dibujo real; compara LIVE por codigo y cuadro PAL exacto. | ent: --original, --primera-entrada; sal: --salida | estudios: 1 | 2026-11-03 | OBSOLETO |
| `iwx_bubbles_eventos.py` | Contraste acotado de las solicitudes de objetos BBR contra instrucciones EE. | sin args; sal: pantalla | tools: iwx_audio_consumidor.py, iwx_audio_fases.py, iwx_bubbles_objetos.py (+3); estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_bubbles_eventos_cpp.cpp` | Solicitudes BBR contra fixture externo producido por instrucciones del ELF. | — | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_bubbles_evidencia.py` | Contrasta STAGED47 con RAM original y ejecuta C++ en una salida propia nueva. | ent: --origen, --fin9, --matrices; sal: --salida | tools: iwx_bubbles_inicio.py, prueba_rutas.py; estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_bubbles_fin9.cpp` | Replay del limite UPDATE fin9 de Maquina::Paso con LIVE47 del callback original. | — | tools: iwx_bubbles_evidencia.py; estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_bubbles_focal.py` | Una focal Bubbles candidato; CSV por tick, fuente EU explicita, sin habilitar normal. | ent: --analizar, --presentacion; sal: --salida | tools: _opusbb_caza.py, iwx_ancla_focal.py, iwx_bubbles_audio_focal.py (+18); estudios: 3 | 2026-11-03 | INTERNO |
| `iwx_bubbles_ia.cpp` | Una decision de IA con anclas/estado del campo PAL previo a EE17796. | — | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_bubbles_ia.py` | eIW6: sonda de la IA de Bubbles (EU s_len_3_2f 0x31A940) en el PCSX2 original. | sin args; sal: pantalla | tools: iw_mips/bubbles.py, iw_mips/cap_7d7.py, iw_mips/cap_ia.py (+1); estudios: 6 | 2026-11-06 | INTERNO |
| `iwx_bubbles_inicio.py` | Audita la entrada natural de Bubbles desde una serie PAL con --bubbles47. | ent: --cpp; sal: --salida | tools: prueba_rutas.py; estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_bubbles_jerarquia.cpp` | Contrasta el adaptador de dibujo con la paleta WORLD guardada por el original. | — | estudios: 2 | 2026-11-03 | OBSOLETO |
| `iwx_bubbles_matrices.cpp` | Diagnostico del puente LIVE47 -> matrices; usa solo fixtures externos. | — | tools: iwx_bubbles_evidencia.py, iwx_bubbles_inicio.py; estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_bubbles_objetos.py` | Inspeccion y ejecucion acotada del creador de objetos Bubbles IW EU. | ent: --elf, --inventario, --ventanas, --oraculo; sal: --salida | estudios: 2 | 2026-11-03 | OBSOLETO |
| `iwx_bubbles_objetos_cpp.cpp` | Reproduce fixtures EE de la fase anterior al dibujo; no inicia el juego. | — | estudios: 2 | 2026-11-03 | OBSOLETO |
| `iwx_bubbles_pose.cpp` | Contraste del codigo de produccion con TARGET/LIVE externos de PCSX2. | — | estudios: 2 | 2026-11-03 | OBSOLETO |
| `iwx_bubbles_proyectiles.py` | Contrasta 31A2F0 antes del dibujo contra un candidato C++ sin integrar. | ent: --elf, --oraculo, --cpp; sal: --salida | estudios: 2 | 2026-11-03 | OBSOLETO |
| `iwx_carga_focal.py` | Carga de Goku/Cell: cuadrado con energia llena y, despues, gastada jugando. | ent: --antes, --clave, --original; sal: pantalla | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_cell_focal.py` | Altura READY de Cell, antes/despues y camara realmente dibujada. | ent: --antes; sal: pantalla | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_censo.py` | Censo IW desde ELF/AFS del jugador; no confunde banco cargado y recurso usado. | sin args; sal: pantalla | tools: iwx_escenarios.py, iwx_fondo_bancos.py, iwx_fondo_bin.py (+3); estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_chr_fade.py` | Cotejo del color de impacto: tabla y consumidores EU; no simula el rasterizador. | ent: --elf, --probar-cpp; sal: --salida | tools: iwx_chr_fade_focal.py; estudios: 3 | 2026-11-03 | INTERNO |
| `iwx_chr_fade_cpp.cpp` | (sin descripción) | — | tools: iwx_chr_fade.py; estudios: 1 | 2026-11-03 | INTERNO |
| `iwx_chr_fade_focal.py` | Un impacto 7D8: colores reales publicados al consumidor y foto a media escala. | ent: --elf; sal: pantalla | iw.py/b2.py; tools: iw.py; estudios: 2 | 2026-11-03 | USAR |
| `iwx_cielo_fov.py` | eIW: prueba del FOV del cielo de Serpiente (IW 884) en el port. Solo prueba, copia smoke_e. | ent: --indice, --fov, --calentar, --copia; sal: pantalla | estudios: 3 | 2026-11-06 | OBSOLETO |
| `iwx_escenarios.py` | Censo offline de las intros instaladas; salidas y bytes solo fuera del repo. | ent: --mods, --original-iw; sal: pantalla | tools: iwx_intro_guion.py, iwx_serpiente_focal.py, prueba_rutas.py; estudios: 4 | 2026-11-03 | INTERNO |
| `iwx_esquiva_focal.py` | 7D7 (Freezer): cadencia y variantes de la esquiva, medidas en el juego. | ent: --ms, --intentos, --log; sal: pantalla | estudios: 4 | 2026-11-04 | OBSOLETO |
| `iwx_estados.cpp` | Replay de acciones contra estados/ancla observados en el original. | — | tools: iwx_estados.py; estudios: 1 | 2026-11-03 | INTERNO |
| `iwx_estados.py` | Coteja estados/ancla con escrituras del ELF EU y prueba el selector C++. | ent: --elf, --decomp, --inventario; sal: --salida | tools: iwx_lava.py; estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_estados_focal.py` | Una partida: frenada con ancla corporal -> carga con pies, sin forzar RAM. | sin args; sal: pantalla | estudios: 2 | 2026-11-03 | OBSOLETO |
| `iwx_fondo_bancos.py` | Identifica bancos candidatos del sonido de intro sin reproducirlos. | ent: --fuente, --original; sal: --salida | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_fondo_bin.py` | Contrasta bin_campo884 completo en memoria, sin instalar ni escribir arte. | ent: --fuente, --montaje; sal: --salida | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_fondo_focal.py` | Una intro de escenario: observa UV/posicion del fondo y banco ambiental en RAM. | ent: --indice, --mod, --esperar, --referencia, --candidato; sal: pantalla | estudios: 2 | 2026-11-03 | OBSOLETO |
| `iwx_fondo_imagenes.py` | Extrae imagen y reloj/camara del MISMO estado IW retenido; no inventa pares HD. | ent: --referencia, --estado, --csv, --comparar-captura; sal: --salida | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_fondo_modelos.py` | Relaciona el paquete de Serpiente con los slots de fondo originales retenidos. | ent: --fuente, --original; sal: --salida | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_fondo_montaje.py` | Audita en memoria el montaje884 y su reparto UV en el conversor vigente. | ent: --fuente, --modelos, --uv, --base; sal: --salida | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_fondo_original.py` | Camara y estado del fondo original: lectura pura de instantaneas propias. | ent: --elf, --estado, --ventanas; sal: --salida | tools: iwx_audio_consumidor.py, iwx_audio_fases.py, iwx_fondo_bancos.py (+5); estudios: 3 | 2026-11-03 | INTERNO |
| `iwx_fondo_transformacion.py` | Reejecucion EE acotada del fondo IW con RAM propia retenida. | ent: --elf, --original, --oraculo; sal: --salida | estudios: 4 | 2026-11-03 | OBSOLETO |
| `iwx_fondo_uv.py` | Contraste acotado del reparto UV del fondo884 con instrucciones IW EU. | ent: --elf, --modelos, --oraculo; sal: --salida | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_fondo_uv_focal.py` | Una focal UV884: cambia solo el reparto durante la prueba y lo restaura. | ent: --indice, --montaje, --imagenes-originales, --reproducir-uv-original; sal: pantalla | tools: iwx_fondo_imagenes.py; estudios: 8 | 2026-11-04 | INTERNO |
| `iwx_fondo_uv_guardas.py` | Comprueba los limites opt-in del candidato UV884 sin abrir juegos ni mods. | ent: ; sal: --salida | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_freezer.py` | eIW6: lectura pura del 7D7 original por campo (esquiva de Freezer y huesos), para iwx_original_cuadros --freezer. Globales de la esquiva (EU Char_PoseInputTrans | sin args | tools: iwx_original_cuadros.py; estudios: 2 | 2026-11-06 | INTERNO |
| `iwx_fundido_port.py` | Mide el fundido de entrada de la intro de Serpiente (campo IW 884) en el port. | ent: --indice, --segundos, --cada; sal: pantalla | estudios: 3 | 2026-11-04 | OBSOLETO |
| `iwx_halo_focal.py` | Modelo B3 Goku traje4: tabla/carga nativa y ausencia del aro superpuesto. | ent: --claves; sal: pantalla | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_intro_analizar.py` | Resume la sonda de intro por paso del guest; una pose fija no es por si sola un fallo. | ent: --censo, --censo-vivo, --referencia, --amc-original, --campo; sal: --salida | tools: iwx_intro_censo.py, iwx_original_analizar.py, iwx_serpiente_cortes.py (+1); estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_intro_censo.py` | Recoge intros de las altas censadas usando solo la copia fija y solcam_pruebas. | ent: --copia, --censo, --registro, --entradas; sal: --salida | estudios: 2 | 2026-11-03 | OBSOLETO |
| `iwx_intro_guion.py` | Inventaria llamadas del SPX donante sin ejecutarlo ni cambiar recursos. | ent: --mods, --campo; sal: pantalla | tools: prueba_rutas.py; estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_lava.py` | Contrasta los predicados C++ de lava con instrucciones del ELF EU autenticado. | ent: --elf, --captura; sal: --salida | tools: iwx_chr_fade.py, iwx_lava_focal.py, iwx_piccolo.py (+1); estudios: 4 | 2026-11-03 | INTERNO |
| `iwx_lava_cpp.cpp` | El oraculo suministra casos desde las dos funciones del ELF, no de este codigo. | — | tools: iwx_lava.py; estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_lava_focal.py` | Una partida Namek: contacto registrado sin forzar posicion, suelo o vida. | ent: --elf, --esperar; sal: pantalla | estudios: 7 | 2026-11-04 | OBSOLETO |
| `iwx_marcha_focal.py` | Goku/Cell: marcha lenta con palanca -64, codigo/tiempo y salida al soltar. | ent: --original, --clave, --revisar; sal: pantalla | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_original_analizar.py` | Resume series EE consecutivas y contrasta AMC/port sin ocultar cortes. | ent: --original, --continuacion, --amc, --campo, --port; sal: --salida | tools: iwx_serpiente_cortes.py; estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_original_cuadros.py` | IW EU: RAM por pasos, con reloj de video opcional, instancia solIWX aislada. | ent: --claves, --fase, --pasos, --mando, --mando-desde…; sal: pantalla | tools: diferencial.py, dorados/iw_estados.json, iw_estados.py (+4); estudios: 32 | 2026-11-06 | INTERNO |
| `iwx_piccolo.py` | Lectura pura del rival 7D8 y su tabla de huesos/impactos EU autenticada. | ent: --elf, --captura, --esqueleto; sal: --salida | tools: iwx_original_cuadros.py, iwx_piccolo_reaccion_focal.py, iwx_piccolo_replay.py; estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_piccolo_acuse_cpp.cpp` | Regresion del limite cola/motor: no fabricar un cuadro0 ni un avance+1. | — | estudios: 2 | 2026-11-03 | OBSOLETO |
| `iwx_piccolo_reaccion.py` | Tabla ELF, giro de una reaccion natural y guardas de la cola del motor. | ent: --elf, --captura; sal: --salida | estudios: 2 | 2026-11-03 | OBSOLETO |
| `iwx_piccolo_reaccion_cpp.cpp` | Replay original acotado y guardas del adaptador asincrono de reaccion. | — | tools: iwx_piccolo_reaccion.py; estudios: 3 | 2026-11-03 | INTERNO |
| `iwx_piccolo_reaccion_focal.py` | Piccolo7D8 opt-in: animacion corporal original, reinicio y retorno en el motor. | ent: --original, --rol, --acuse; sal: pantalla | estudios: 4 | 2026-11-03 | OBSOLETO |
| `iwx_piccolo_replay.py` | Extrae una reaccion natural desde estados propios, autenticados por campo. | ent: --captura, --elf; sal: --salida | tools: iwx_piccolo_reaccion.py; estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_platano_focal.py` | Platano y resbalon de 7D1 con platanos NATURALES de Bubbles. | ent: --retardo, --ms; sal: pantalla | estudios: 4 | 2026-11-04 | OBSOLETO |
| `iwx_reloj_original.py` | Auditoria offline de relojes IW: instrucciones ELF y estados ya capturados. | ent: --estado, --elf, --comparar, --serie; sal: --salida | tools: iwx_bubbles_audio.py, iwx_carga_focal.py, iwx_fondo_imagenes.py (+3); estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_seguimiento.cpp` | Fixture externa de RAM PS2: referencia anterior/actual, seguido anterior/nuevo. | — | estudios: 2 | 2026-11-03 | OBSOLETO |
| `iwx_seguimiento.py` | Lectura pura del ancla y filtro de EU299A70; no modifica la RAM original. | ent: --serie, --fixture, --estados, --coeficiente; sal: --salida | tools: iwx_ancla_focal.py, iwx_estados_focal.py, iwx_original_cuadros.py (+1); estudios: 2 | 2026-11-03 | INTERNO |
| `iwx_seguimiento_focal.py` | Una focal de seguimiento: fase/filtro, sin habilitar candidatos en normal. | ent: --clave, --original; sal: pantalla | iw.py/b2.py; tools: iw.py; estudios: 3 | 2026-11-03 | USAR |
| `iwx_serpiente_cortes.py` | Contrasta la vista publicada en los cortes, sin confundirla con el reloj nuevo. | ent: --comparacion, --amc; sal: --salida | estudios: 3 | 2026-11-03 | OBSOLETO |
| `iwx_serpiente_focal.py` | Focal unica del candidato de esperas; restaura el override al cerrar el juego. | ent: --offline; sal: pantalla | iw.py/b2.py; tools: iw.py, prueba_rutas.py; estudios: 3 | 2026-11-03 | USAR |

## Budokai 2 (b2*)

| Archivo | Qué hace | Entradas / salidas | Quién lo llama | Modificado | Recomendación |
|---|---|---|---|---|---|
| `b2.py` | Tablero B2 (Dragon World): entrada unica CLI para las herramientas offline, autopruebas, inventario y auditoria de cvars OFF. | ent: --repo, --self-check, --comprobar-help, --comprobar-autoprueba, --solo-off…; sal: --json, --md, --json | tools: aceptacion.py, assets_censo.py, assets_censo_detalle.py (+301); docs: 02_mods/COMO_HACER_MODS.md, 03_formatos/CAPSULAS_B3.md (+35); estudios: 1007; mod center: 23 | 2026-11-29 | USAR |
| `b2_babidi_estados.py` | b2_babidi_estados.py N piso : desde el estado 23 (selector de pisos de Babidi) recorre piso -> elegir personajes -> estadio -> combate y guarda slot 40+piso (el | sin args; sal: pantalla | tools: dorados/b2_estados.json; estudios: 2 | 2026-11-06 | INTERNO |
| `b2_cierre11.py` | Genera y juzga una prueba dirigida del cierre 11 de B2 sin lanzar el juego. | sin args; sal: pantalla | iw.py/b2.py; tools: b2.py, b2_nb2i/nb2i.py; docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `b2_comparar_figuras.py` | Compara fichas B2 en capturas, con regiones y apoyos revisados explícitamente. | sin args; sal: pantalla | estudios: 14 | 2026-11-14 | OBSOLETO |
| `b2_cotejo_pm23.py` | Cotejo visual B2 offline. Lee el TSV de T16 o un TSV revisado por pm-b2. | ent: --pares, --ref, --port, --inventario, --tabla; sal: --json | tools: b2_pm23_f8.py; estudios: 1 | 2026-11-22 | INTERNO |
| `b2_diag_recursos.py` | Mide el radar PAL y los recursos de Shenron de una ISO local; no dibuja ni ejecuta el juego. | ent: --self-check, --iso, --estado; sal: --salida | iw.py/b2.py; tools: b2.py, b2_nb2b/b2_anim.py; docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `b2_escenario.py` | Prepara guiones cortos de tablero B2; nunca lanza el juego. | ent: --self-check, --fase, --ps2-games, --preflight; sal: --salida | iw.py/b2.py; tools: b2.py, b2_cierre11.py, b2_nb2i/nb2i.py (+1); docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `b2_f4_final.py` | F4: escenario final para Z. Adquisicion HD solo en fase 3; no emulador. La prueba funcional no acredita igualdad visual ni restauracion del renderer. Paredes: I | sin args | tools: b2_fotos.py, escenario_nuevo.py, pruebas.py; estudios: 7 | 2026-11-12 | INTERNO |
| `b2_fotos.py` | B2-P04: fotos 30/120/300 de una transicion de escenario B2 del port y tabla frente al original. | sin args; sal: pantalla | estudios: 16 | 2026-11-12 | OBSOLETO |
| `b2_huesos.py` | Evaluador de huesos B2 (HD vs original PAL), reconstruido el 7/11 tras perder D:/tmp/dia1B. | ent: --autoprueba, --slot, --grupo, --campos, --pal…; sal: --salida, --json, --salida | tools: b2_nav_practice.py, dorados/b2_ik_tabla_pal.json, prueba_rutas.py; docs: 14_frentes/escenarios_pruebas/apartados/s5-b2-huesos/LEEME.md, 14_frentes/escenarios_pruebas/apartados/s5-b2-huesos/ik.toml (+4); estudios: 25 | 2026-11-10 | USAR |
| `b2_juez.py` | b2_juez.py (J0, R20) - juez diferencial del tablero B2: diferencia dos volcados b2-state-v1. | sin args; sal: pantalla | iw.py/b2.py; tools: b2.py, b2_juez_bateria.py, b2_nb2c/b2_eventos.py (+7); docs: 04_herramientas/TOOLS.md; estudios: 96 | 2026-11-24 | USAR |
| `b2_juez_bateria.py` | Bateria del juez B2: corre tools/b2_juez.py sobre parejas A/B y resume OK / FAIL / [H]. | sin args; sal: pantalla | iw.py/b2.py; tools: b2.py, b2_nb2e.py, b2_pm23_carga.py (+1); docs: 04_herramientas/TOOLS.md; estudios: 23 | 2026-11-23 | USAR |
| `b2_nav_practice.py` | Navegacion de PCSX2 (plaza 2, B2 PAL) hasta un combate de PRACTICA (el COM no ataca) con dos personajes, y guarda un savestate en --slot. Tal como se uso el 7/1 | sin args; sal: pantalla | estudios: 3 | 2026-11-07 | OBSOLETO |
| `b2_nb2a/banco_cpp.py` | Compila rutas extraídas del C++ del port; observa entradas a la capa de dibujo. | sin args | tools: b2_nb2a/censo.py, b2_nb2d/b2.py | 2026-11-24 | INTERNO |
| `b2_nb2a/censo.py` | Censo PAL del tablero B2: carga AFS, selección de dibujo y rutas C++. | ent: --repo, --iso, --loc, --estado, --ghidra…; sal: --json, --md | iw.py/b2.py; tools: b2.py, b2_nb2d/b2.py, b2_nb2f/inventario.py; docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `b2_nb2a/sonda_pal.py` | Adaptadores focales PAL para el intérprete existente; no ejecutan el GS. | sin args | tools: b2_nb2a/censo.py | 2026-11-24 | INTERNO |
| `b2_nb2b/b2_anim.py` | Coteja curvas focales del tablero B2 (ELF PAL vs. funciones C++ del port). Sin juego ni emulador. | ent: --self-check, --raiz, --estado, --iso, --src…; sal: --salida | iw.py/b2.py; tools: b2.py, b2_nb2d/b2.py, b2_nb2f/bancos.py; docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `b2_nb2b/sonda.cpp.in` | (sin descripción) | — | nadie | 2026-11-24 | OBSOLETO |
| `b2_nb2c/b2_eventos.py` | Entrada única al juez focal NB2C y al juez PM-23 existente. | ent: --proyecto, --autoprueba, --caso, --estado, --ajuste…; sal: --salida, --salida | iw.py/b2.py; tools: b2.py, b2_nb2d/b2.py, b2_nb2i/nb2i.py (+1); docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `b2_nb2c/cpp.py` | Compila y ejecuta fragmentos literales del port, con servicios aislados. | sin args | tools: b2_nb2c/b2_eventos.py, b2_nb2d/b2.py, b2_nb2d/popo.py (+3) | 2026-11-24 | INTERNO |
| `b2_nb2c/pal.py` | Sondas focales: cada caso parte de RAM privada y declara sus puentes. | sin args | tools: b2_nb2c/b2_eventos.py, b2_nb2d/b2.py, b2_nb2d/popo.py (+3) | 2026-11-24 | INTERNO |
| `b2_nb2d/b2.py` | Entrada única del banco B2 offline. Reutiliza las sondas instaladas NB2A/B/C. | ent: --repo, --self-check, --estado, --estados, --cxx…; sal: --salida | iw.py/b2.py; tools: b2.py, b2_nb2e.py; docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `b2_nb2d/popo.cpp.in` | (sin descripción) | — | nadie | 2026-11-24 | OBSOLETO |
| `b2_nb2d/popo.py` | Coteja los huecos de aterrizaje de Popo en la ruta T1 real 5 → 24 (IX). | sin args | tools: b2_nb2d/b2.py | 2026-11-24 | INTERNO |
| `b2_nb2d/radar.cpp.in` | (sin descripción) | — | nadie | 2026-11-24 | OBSOLETO |
| `b2_nb2d/radar.py` | Banco de solicitudes del radar: D_RADAR del ELF vs. bloque literal de DibHud. | sin args | tools: b2_nb2d/b2.py, b2_nb2d/popo.py | 2026-11-24 | INTERNO |
| `b2_nb2e.py` | Ronda 3 de B2: diagnóstico del juez y láminas de capturas archivadas, sin arrancar juegos. | ent: --repo, --self-check, --estados, --iso, --cxx…; sal: --salida | iw.py/b2.py; tools: b2.py; docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `b2_nb2f/b2_batalla.py` | NB2F: censo y cotejos focales de los combates de Mundo Dragón, sin abrir el juego. | ent: --repo, --iso, --estado, --ghidra, --idioma…; sal: --salida | iw.py/b2.py; tools: b2.py; docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `b2_nb2f/bancos.py` | Bancos focales: ensamblado PAL verificado por palabra vs fragmentos C++ compilados. | sin args | tools: b2_nb2f/b2_batalla.py | 2026-11-24 | INTERNO |
| `b2_nb2f/inventario.py` | Inventario focal del combate de tablero; no instala ni extrae recursos. | sin args | tools: b2_nb2f/b2_batalla.py, b2_nb2f/bancos.py | 2026-11-24 | INTERNO |
| `b2_nb2f/sonda_musica.cpp.in` | (sin descripción) | — | nadie | 2026-11-24 | OBSOLETO |
| `b2_nb2i/nb2i.py` | NB2I: regenera el cotejo de eventos, prepara capturas cortas y separa cierre dirigido de orden 42. | ent: --proyecto, --self-check, --estado, --compilador, --caso…; sal: --salida, --salida, --salida | tools: b2_nb2j/nb2j.py; docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `b2_nb2i/sondas.py` | Extensión focal: ejecuta fragmentos C++ literales y reutiliza el ELF de NB2C. | sin args | tools: b2_nb2i/nb2i.py, b2_nb2j/nb2j.py | 2026-11-24 | INTERNO |
| `b2_nb2j/nb2j.py` | NB2J: cotejos offline de combate, Dende PAL y diálogo en B2; nunca lanza el juego. | ent: --proyecto, --self-check, --estado, --grupo, --compilador…; sal: --salida, --salida | docs: 04_herramientas/TOOLS.md | 2026-11-24 | USAR |
| `b2_nb2j/pal_nb2j.py` | Sondas PAL: amplía el banco NB2C, con RAM privada y servicios explícitos. | sin args | tools: b2_nb2j/nb2j.py | 2026-11-24 | INTERNO |
| `b2_nb2j/sonda.cpp` | Servicios aislados para compilar los bloques literales insertados por nb2j.py. | — | tools: iw_original_lote.py; estudios: 39 | 2026-11-24 | INTERNO |
| `b2_oraculo/README.md` | Oráculo B2 PAL del tablero | — | estudios: 1 | 2026-11-12 | OBSOLETO |
| `b2_oraculo/banco.py` | Ejecutar: python -B tools/b2_oraculo/banco.py --ayuda. | ent: --ayuda, --estado, --area, --caso, --todos-estados…; sal: --salida | iw.py/b2.py; tools: b2.py, b2_oraculo/README.md, verificar_todo.py; estudios: 1 | 2026-11-12 | USAR |
| `b2_oraculo/fuentes.py` | Sello de los fragmentos C++ revisados, independiente del resto del archivo. | sin args; sal: pantalla | tools: b2_oraculo/banco.py, b2_oraculo/verificar.py; estudios: 1 | 2026-11-23 | INTERNO |
| `b2_oraculo/inventario_b2.py` | B2-3: INVENTARIO.md del volcado de B2 (volcar_b2.py) con el cruce contra lo recreado a mano en src/pasarela_b2.cpp. El cruce es por ENTRADA DEL AFS: el original | sin args; sal: pantalla | estudios: 1 | 2026-11-13 | OBSOLETO |
| `b2_oraculo/modelo_port.py` | Modelos Python de fragmentos C++ leidos; NO ejecutan el port compilado. | sin args | tools: b2_oraculo/banco.py | 2026-11-12 | INTERNO |
| `b2_oraculo/oraculo_b2.py` | B2-2 (plan PLAN_TRADUCIR_NO_RECREAR, paso 4): oraculo sin emulador de Budokai 2 PAL (SLES-51839). Es el oraculo de IW (tools/iw_mips/oraculo.py: nucleo de hilos | ent: --limite, --pulsa, --desde, --parar, --captura…; sal: --guardar | tools: b2_oraculo/inventario_b2.py, b2_oraculo/volcar_b2.py; estudios: 2 | 2026-11-13 | INTERNO |
| `b2_oraculo/original.py` | B2 PAL: funciones del ELF sobre una copia aislada de un savestate. | sin args | tools: b2_diag_recursos.py, b2_nb2a/censo.py, b2_nb2b/b2_anim.py (+8); estudios: 1 | 2026-11-27 | INTERNO |
| `b2_oraculo/resumen_bolas.py` | PM-21: grupo de capsula del resumen con <7 Bolas. ELF original (FUN_0029EDD0 en ee.py) vs el modelo del port (RankLider/RankGrupo). | sin args; sal: pantalla | nadie | 2026-11-22 | OBSOLETO |
| `b2_oraculo/sdk_firmas.py` | B2-1: localiza en el ELF de B2 PAL las funciones del SDK/CRI que el oraculo de IW sustituye, por firma. Firma = primeras N instrucciones de la funcion en el ELF | sin args; sal: pantalla | estudios: 1 | 2026-11-13 | OBSOLETO |
| `b2_oraculo/verificar.py` | Validar y resumir una evidencia local; no vuelve a ejecutar el original. | sin args; sal: pantalla | tools: b2_oraculo/README.md; estudios: 1 | 2026-11-12 | INTERNO |
| `b2_oraculo/volcar_b2.py` | B2-2/B2-3: volcado del original de Budokai 2 con el oraculo (oraculo_b2.py). Gemelo de E:/DBZ3HD_trabajo/iw_volcado (volcar.py + texturas.py), del que reutiliza | ent: --limite, --pulsa, --desde, --parar, --captura-desde; sal: --guardar | estudios: 3 | 2026-11-13 | OBSOLETO |
| `b2_pm23_carga.py` | PM-23: cotejo offline de la carga de las nueve fases, con el ELF PAL y C++ del port. | ent: --self-check, --sstates, --src, --slot-pal, --cxx; sal: --salida | iw.py/b2.py; tools: b2.py, b2_nb2b/b2_anim.py, b2_nb2e.py (+1); docs: 04_herramientas/TOOLS.md | 2026-11-27 | USAR |
| `b2_pm23_f8.py` | PM-23 vía corta: empareja la matriz F8 de cierres con 0–6 Bolas y mide con E8. | ent: --f8, --ref, --port, --revision, --tabla; sal: --json | nadie | 2026-11-22 | OBSOLETO |
| `b2_quads_original.py` | B2-P07a: quads 2D del ORIGINAL de B2 (b2-quads-v1) a partir de un savestate de PCSX2, sin emulador. | ent: --campo, --solo, --amas, --antes, --sin-vaciar…; sal: pantalla | tools: pruebas.py; estudios: 17 | 2026-11-12 | INTERNO |
| `b2_rivales.py` | Bancos reproducibles S3-B2-RIVALES. Lee la ISO PAL sin modificarla. | ent: --iso, --iso, --inventario, --iso, --carpeta…; sal: --salida, --salida | estudios: 1 | 2026-11-12 | OBSOLETO |
| `b2_tope_nodo_verificar.py` | Valida ocupacion b2-state-v1; exige estados y evidencia de recolocacion. | sin args; sal: pantalla | estudios: 8 | 2026-11-17 | OBSOLETO |
| `b2s_medir.py` | Medidas B2S: estados PCSX2 propios, RAM y registros GS; nunca estima alfa por color. | sin args; sal: pantalla | tools: b2s_verificar.py, prueba_rutas.py; estudios: 5 | 2026-10-31 | INTERNO |
| `b2s_verificar.py` | Verificacion B2S con el arnes del proyecto; copia fija smoke_e y exe identificado. | sin args; sal: pantalla | estudios: 4 | 2026-10-31 | OBSOLETO |
| `b2t_medir.py` | Medidas propias solB2T. Evidencia fuera del repositorio, sin alterar estados base. | sin args; sal: pantalla | tools: b2t_verificar.py, b2u_medir.py, dif_mapa_b2_pal.py (+1); estudios: 6 | 2026-10-31 | INTERNO |
| `b2t_verificar.py` | Pruebas dirigidas B2T con copias fijas y restauracion de la partida. | sin args; sal: pantalla | tools: b2u_verificar.py; estudios: 5 | 2026-10-31 | INTERNO |
| `b2u_medir.py` | Medidas solB2U: datos del jugador y trazas originales, sin arte en el repo. | sin args; sal: pantalla | tools: b2u_verificar.py, dif_mapa_b2_pal.py, prueba_rutas.py; estudios: 1 | 2026-10-31 | INTERNO |
| `b2u_verificar.py` | Verificacion dirigida de solB2U; ejecutables fijados y copias fijas del arnes. | sin args; sal: pantalla | tools: prueba_rutas.py; estudios: 2 | 2026-10-31 | INTERNO |

## Propuesta de limpieza: 91 OBSOLETOS

**No ejecutado.** Decide el coordinador. Mueve (no borra) a `tools/_archivo/`, conservando subcarpetas, dentro del mismo disco; para devolver un archivo basta con moverlo de vuelta. Antes de ejecutar, corre `python tools/iw.py autotest` y `python tools/b2.py autotest` y repítelos después: deben seguir en OK.

Desde la raíz del proyecto, en PowerShell:

```powershell
$obsoletos = @(
  'b2_comparar_figuras.py'
  'b2_fotos.py'
  'b2_nav_practice.py'
  'b2_nb2b/sonda.cpp.in'
  'b2_nb2d/popo.cpp.in'
  'b2_nb2d/radar.cpp.in'
  'b2_nb2f/sonda_musica.cpp.in'
  'b2_oraculo/README.md'
  'b2_oraculo/inventario_b2.py'
  'b2_oraculo/resumen_bolas.py'
  'b2_oraculo/sdk_firmas.py'
  'b2_oraculo/volcar_b2.py'
  'b2_pm23_f8.py'
  'b2_rivales.py'
  'b2_tope_nodo_verificar.py'
  'b2s_verificar.py'
  'iw_ap_F_integracion.md'
  'iw_capsulas_F4_entrega.md'
  'iw_capsulas_F5_entrega.md'
  'iw_codigo_Z.py'
  'iw_libre.py'
  'iw_mips/alcance7dd.py'
  'iw_mips/campo.py'
  'iw_mips/campo_espejo.py'
  'iw_mips/cap_7de.py'
  'iw_mips/cap_ia.py'
  'iw_mips/cap_mapa.py'
  'iw_mips/cell.py'
  'iw_mips/detector.py'
  'iw_mips/disparo_continuo.py'
  'iw_mips/disparo_inicio.py'
  'iw_mips/disparo_matematica.py'
  'iw_mips/disparo_resultado.py'
  'iw_mips/disparo_viewer_cuadro.py'
  'iw_mips/disparo_viewer_planificador.py'
  'iw_mips/fpu_hw_vectores.json'
  'iw_mips/g3_hojas.py'
  'iw_mips/g3_pantalla.py'
  'iw_mips/iw_mips_mapa.inl'
  'iw_mips/mapa_casos.py'
  'iw_mips/mapa_pares.py'
  'iw_mips/mapa_prueba.py'
  'iw_mips/mapa_usa.py'
  'iw_mips/orac_g23.py'
  'iw_mips/sintetica7dd.py'
  'iw_mips/sonda_meta.py'
  'iw_mips/tramo7dd.py'
  'iw_niwc/catalogo.txt'
  'iw_niwd/_rango.py'
  'iw_sol9_fuentes.md'
  'iw_sol9c_audio.py'
  'iwx_altura_cell.cpp'
  'iwx_ancla_focal.py'
  'iwx_audio_consumidor.py'
  'iwx_audio_fases.py'
  'iwx_bubbles_audio_cpp.cpp'
  'iwx_bubbles_audio_focal.py'
  'iwx_bubbles_caza.py'
  'iwx_bubbles_dibujo.py'
  'iwx_bubbles_eventos_cpp.cpp'
  'iwx_bubbles_ia.cpp'
  'iwx_bubbles_jerarquia.cpp'
  'iwx_bubbles_objetos.py'
  'iwx_bubbles_objetos_cpp.cpp'
  'iwx_bubbles_pose.cpp'
  'iwx_bubbles_proyectiles.py'
  'iwx_carga_focal.py'
  'iwx_cell_focal.py'
  'iwx_cielo_fov.py'
  'iwx_esquiva_focal.py'
  'iwx_estados_focal.py'
  'iwx_fondo_bancos.py'
  'iwx_fondo_bin.py'
  'iwx_fondo_focal.py'
  'iwx_fondo_imagenes.py'
  'iwx_fondo_modelos.py'
  'iwx_fondo_montaje.py'
  'iwx_fondo_transformacion.py'
  'iwx_fondo_uv.py'
  'iwx_fondo_uv_guardas.py'
  'iwx_fundido_port.py'
  'iwx_halo_focal.py'
  'iwx_intro_censo.py'
  'iwx_lava_focal.py'
  'iwx_marcha_focal.py'
  'iwx_piccolo_acuse_cpp.cpp'
  'iwx_piccolo_reaccion.py'
  'iwx_piccolo_reaccion_focal.py'
  'iwx_platano_focal.py'
  'iwx_seguimiento.cpp'
  'iwx_serpiente_cortes.py'
)
foreach ($r in $obsoletos) {
  $origen = Join-Path 'tools' $r
  if (-not (Test-Path -LiteralPath $origen)) { continue }
  $destino = Join-Path 'tools\_archivo' $r
  New-Item -ItemType Directory -Force -Path (Split-Path $destino) | Out-Null
  Move-Item -LiteralPath $origen -Destination $destino
}
```
