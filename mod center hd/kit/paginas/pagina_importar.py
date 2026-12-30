# -*- coding: utf-8 -*-
"""Importar personaje (B1, B2, IW, comunidad y ports).

Sacado tal cual de modkit_gui.py (KIT-05). Los nombres comunes (C, F, T, Page, widgets, cmd_*...) vienen de
kit/nucleo.py; el idioma vivo es nucleo.LANG y el modulo del Kit (el `g` de las piezas de kit/) es nucleo.G."""
from __future__ import annotations

from kit import nucleo, validar
from kit.nucleo import *  # noqa: F401,F403


def _boton(parent, text, command, tip, style="Small.TButton"):
    b = ttk.Button(parent, text=text, command=command, style=style)
    Tooltip(b, tip)
    return b


def _info_fabrica(base=None, raiz=None):
    """Detección dinámica de la Fábrica SDBH (v1/v2): nunca lanza."""
    try:
        comp = validar.detectar_componentes(base, raiz)
        fabs = validar.fabricas_disponibles(base, raiz)
    except Exception:  # noqa: BLE001
        comp, fabs = {}, []
    msgs = []
    if not fabs:
        msgs.append(T("No se encontró la Fábrica SDBH (fabrica_sdbh.py / fabrica_sdbh_v2.py).",
                      "The SDBH Factory was not found (fabrica_sdbh.py / fabrica_sdbh_v2.py)."))
    elif not comp.get("fabrica_sdbh_v2"):
        msgs.append(T("Solo está la Fábrica v1; la v2 aparecerá aquí en cuanto esté disponible.",
                      "Only Factory v1 is present; v2 will appear here as soon as it is available."))
    return {"disponibles": fabs, "v1": bool(comp.get("fabrica_sdbh")), "v2": bool(comp.get("fabrica_sdbh_v2")),
            "calibrar_altura": bool(comp.get("calibrar_altura")), "mensaje": " ".join(msgs)}


def _info_xv2(base=None, raiz=None):
    """Detección dinámica del importador Xenoverse 2 E3 y sus verificadores: nunca lanza."""
    try:
        comp = validar.detectar_componentes(base, raiz)
        rutas = validar.rutas_componentes(base, raiz)
    except Exception:  # noqa: BLE001
        comp, rutas = {}, {}
    return {"importar": bool(comp.get("xv2_importar")), "verificar": bool(comp.get("xv2_verificar")),
            "cac": bool(comp.get("xv2_cac")), "rutas": rutas}


def _panel_fabrica(parent, page):
    """Tarjeta reutilizable de la Fábrica SDBH (Importar y diálogo de Personajes)."""
    T_, C_ = T, C
    info = _info_fabrica()
    fabs = list(info["disponibles"])
    card = Card(parent, T_("Fábrica SDBH (personajes offline)", "SDBH Factory (offline characters)"),
                T_("Elige una receta TOML o genera un borrador, y construye/valida paquetes offline. "
                   "La plaza lógica no es la fila física de combate y los paquetes siempre salen con .disabled.",
                   "Pick a TOML recipe or generate a draft, then build/validate offline packages. "
                   "The logical slot is not the physical battle row and packages always ship with .disabled."))
    card.pack(fill="x", pady=(0, 12))
    g = card.body
    g.columnconfigure(1, weight=1)
    nota = tk.Label(g, text=T_(
        "Plaza lógica (64–299 en plaza_nueva/custom; 0–43 en transformacion_nativa) ≠ fila física de combate "
        "(44–63, reservada a SDB1). Cada paquete se crea con .disabled (no se activa solo): actívalo en Mis mods "
        "cuando lo quieras probar.", "Logical slot (64–299 in plaza_nueva/custom; 0–43 in transformacion_nativa) "
        "≠ physical battle row (44–63, reserved for SDB1). Each package is created with .disabled (it does not "
        "activate itself): enable it in My mods when you want to test it."),
        bg=C_["accent_soft"], fg=C_["warn"], font=F["small"], anchor="w", justify="left", wraplength=900,
        padx=8, pady=6)
    nota.grid(row=0, column=0, columnspan=2, sticky="ew", pady=(0, 8))
    estado_var = tk.StringVar(value="")
    estado_lbl = label(g, "", fg=C_["dim"], font=F["small"], bg=C_["card"], wrap=880)
    estado_lbl.grid(row=1, column=0, columnspan=2, sticky="w", pady=(0, 4))

    def actualizar_estado():
        txt = "   ·   ".join("%s: %s" % (f["nombre"], f["ruta"]) for f in fabs) if fabs else T_(
            "No se encontró la Fábrica SDBH en este Kit.", "The SDBH Factory was not found in this Kit.")
        estado_lbl.configure(text=txt, fg=C_["dim"] if fabs else C_["warn"])

    actualizar_estado()
    row = tk.Frame(g, bg=C_["card"])
    row.grid(row=2, column=0, columnspan=2, sticky="ew", pady=(0, 4))
    label(row, T_("Fábrica", "Factory"), bg=C_["card"]).pack(side="left", padx=(0, 8))
    fab_var = tk.StringVar()
    fab_cb = ttk.Combobox(row, textvariable=fab_var, values=[f["nombre"] for f in fabs], state="readonly",
                          width=24)
    if fabs:
        fab_cb.current(0)
    fab_cb.pack(side="left")

    def refrescar_fab():
        fabs[:] = _info_fabrica()["disponibles"]
        fab_cb.configure(values=[f["nombre"] for f in fabs])
        if fabs:
            fab_cb.current(0)
        else:
            fab_var.set("")
        actualizar_estado()
        for b in botones:
            b.configure(state="normal" if fabs else "disabled")

    _boton(row, T_("Refrescar", "Refresh"), refrescar_fab,
           T_("Vuelve a detectar la Fábrica SDBH v1/v2 en el Kit.", "Detects SDBH Factory v1/v2 again in the Kit.")
           ).pack(side="left", padx=6)

    def fab_actual():
        if not fabs:
            page.set_status(page.fab_status, "warn", T_("No hay Fábrica SDBH disponible en este Kit.",
                                                       "No SDBH Factory available in this Kit."))
            return ""
        i = max(0, fab_cb.current())
        ruta = fabs[i]["ruta"] if i < len(fabs) else ""
        if not ruta or not os.path.isfile(ruta):
            refrescar_fab()
            page.set_status(page.fab_status, "warn", T_("La fábrica elegida ya no está en disco.",
                                                       "The selected factory is no longer on disk."))
            return ""
        return ruta

    # fila 3: código / modo / nombre / paquete / plaza / donante
    f = tk.Frame(g, bg=C_["card"])
    f.grid(row=3, column=0, columnspan=2, sticky="ew", pady=2)
    label(f, T_("Código SDBH (bcXXX)", "SDBH code (bcXXX)"), bg=C_["card"]).pack(side="left", padx=(0, 6))
    fab_codigo = tk.StringVar(value="")
    ttk.Entry(f, textvariable=fab_codigo, width=9).pack(side="left", padx=(0, 10))
    label(f, T_("Modo", "Mode"), bg=C_["card"]).pack(side="left", padx=(0, 6))
    modos = [("plaza_nueva", T_("Plaza nueva (64–299)", "New slot (64–299)")),
             ("transformacion_nativa", T_("Transformación nativa (0–43)", "Native transformation (0–43)")),
             ("personaje_custom", T_("Personaje custom (64–299)", "Custom character (64–299)"))]
    fab_modo = ttk.Combobox(f, values=[m[1] for m in modos], state="readonly", width=26)
    fab_modo.current(0)
    fab_modo.pack(side="left")
    hint(g, T_("plantilla acepta --codigo GKB (o bcGKB) o una carpeta --custom; construir/validar/lote usan la receta TOML.",
               "plantilla takes --codigo GKB (or bcGKB) or a --custom folder; construir/validar/lote use the TOML recipe."),
         bg=C_["card"], wrap=880).grid(row=4, column=0, columnspan=2, sticky="w")

    f2 = tk.Frame(g, bg=C_["card"])
    f2.grid(row=5, column=0, columnspan=2, sticky="ew", pady=2)
    for txt, width, default in ((T_("Nombre", "Name"), 16, ""), (T_("Paquete", "Package"), 18, ""),
                                (T_("Plaza", "Slot"), 5, ""), (T_("Donante", "Donor"), 5, "0"),
                                (T_("Variantes (ej. 0 1)", "Variants (e.g. 0 1)"), 10, "")):
        label(f2, txt, bg=C_["card"]).pack(side="left", padx=(0, 4))
        v = tk.StringVar(value=default)
        ttk.Entry(f2, textvariable=v, width=width).pack(side="left", padx=(0, 8))
        if txt == T_("Nombre", "Name"):
            fab_nombre = v
        elif txt == T_("Paquete", "Package"):
            fab_paquete = v
        elif txt == T_("Plaza", "Slot"):
            fab_plaza = v
        elif txt == T_("Donante", "Donor"):
            fab_donante = v
        else:
            fab_variantes = v
    fab_custom = tk.StringVar()
    f3 = tk.Frame(g, bg=C_["card"])
    f3.grid(row=6, column=0, columnspan=2, sticky="ew", pady=2)
    label(f3, T_("Carpeta custom (opcional)", "Custom folder (optional)"), bg=C_["card"]).pack(side="left",
                                                                                           padx=(0, 6))
    PathEntry(f3, fab_custom, "dir", width=44, bg=C_["card"]).pack(side="left", fill="x", expand=True)
    fab_borrador = tk.StringVar()
    fab_receta = tk.StringVar()
    fab_recetas_lote = tk.StringVar()
    fab_salida = tk.StringVar(value=page.env.mods)
    fab_mods = tk.StringVar(value=page.env.mods)
    fab_informe = tk.StringVar()
    for r, (txt, var, mode, ft) in enumerate((
            (T_("Borrador TOML (plantilla)", "TOML draft (plantilla)"), fab_borrador, "save",
             [("TOML", "*.toml"), (T_("Todos", "All"), "*.*")]),
            (T_("Receta TOML (construir/validar)", "TOML recipe (construir/validar)"), fab_receta, "file",
             [("TOML", "*.toml"), (T_("Todos", "All"), "*.*")]),
            (T_("Carpeta de salida (paquetes)", "Output folder (packages)"), fab_salida, "dir", None),
            (T_("Carpeta mods (reservas, solo lectura)", "Mods folder (reservations, read-only)"), fab_mods, "dir",
             None),
            (T_("Informe JSON (opcional)", "JSON report (optional)"), fab_informe, "save",
             [("JSON", "*.json"), (T_("Todos", "All"), "*.*")]))):
        label(g, txt, bg=C_["card"]).grid(row=7 + r, column=0, sticky="w", padx=(0, 10), pady=2)
        PathEntry(g, var, mode, filetypes=ft, width=52, bg=C_["card"]).grid(row=7 + r, column=1, sticky="ew",
                                                                           pady=2)
    lote_row = tk.Frame(g, bg=C_["card"])
    lote_row.grid(row=12, column=0, columnspan=2, sticky="ew", pady=2)
    label(lote_row, T_("Recetas para lote (separadas por ;)", "Batch recipes (separated by ;)"), bg=C_["card"]
          ).pack(side="left", padx=(0, 8))
    ttk.Entry(lote_row, textvariable=fab_recetas_lote, width=60).pack(side="left", fill="x", expand=True)

    def _entero(var, nombre, obligatorio=False):
        txt = var.get().strip()
        if not txt:
            if obligatorio:
                raise ValueError(T_("Falta %s.", "Missing %s.") % nombre)
            return None
        try:
            return int(txt)
        except ValueError:
            raise ValueError(T_("%s debe ser un número entero.", "%s must be an integer.") % nombre) from None

    def _fab_plantilla():
        script = fab_actual()
        if not script:
            return
        try:
            borrador = fab_borrador.get().strip()
            if not borrador:
                raise ValueError(T_("Elige el archivo TOML de salida del borrador.", "Pick the output TOML file for "
                                    "the draft."))
            variantes = []
            for x in re.split(r"[\s,;]+", fab_variantes.get().strip()):
                if x:
                    variantes.append(int(x))
            cmd = validar.cmd_fabrica(
                script, "plantilla", python=page.env.python, codigo=fab_codigo.get().strip() or None,
                custom=fab_custom.get().strip() or None, modo=modos[max(0, fab_modo.current())][0],
                variantes=variantes or None, plaza=_entero(fab_plaza, T_("plaza", "slot")),
                donante=_entero(fab_donante, T_("donante", "donor")),
                nombre=fab_nombre.get().strip() or None, paquete=fab_paquete.get().strip() or None,
                salida=borrador)
        except ValueError as ex:
            page.set_status(page.fab_status, "warn", str(ex))
            return

        def done(job):
            if not page.alive:
                return
            filas = validar.parsear_salida_fabrica(job.text, job.rc, nucleo.LANG == "en")
            errores = [x for x in filas if x[0] == "error"]
            if errores:
                page.set_status(page.fab_status, "err", T_("No se pudo crear el borrador: ", "Could not create the "
                                                          "draft: ") + (errores[0][2] or errores[0][1]))
            elif job.rc == 0:
                page.set_status(page.fab_status, "ok", T_("Borrador TOML creado: %s. Revísalo antes de construir.",
                                                         "TOML draft created: %s. Check it before building.") % borrador)
        page.run(cmd, T_("Fábrica SDBH: borrador", "SDBH Factory: draft"), done, page.fab_status)

    def _fab_orden(orden):
        script = fab_actual()
        if not script:
            return
        try:
            salida = fab_salida.get().strip()
            if not salida:
                raise ValueError(T_("Elige la carpeta de salida de los paquetes.", "Pick the packages output folder."))
            if orden == "lote":
                recs = [x.strip().strip('"') for x in re.split(r";+", fab_recetas_lote.get()) if x.strip()]
                if not recs and fab_receta.get().strip():
                    recs = [fab_receta.get().strip()]
                cmd = validar.cmd_fabrica(script, "lote", python=page.env.python, recetas=recs, salida=salida,
                                          mods=fab_mods.get().strip() or None, informe=fab_informe.get().strip() or None)
            else:
                receta = fab_receta.get().strip()
                if not receta:
                    raise ValueError(T_("Elige la receta TOML.", "Pick the TOML recipe."))
                cmd = validar.cmd_fabrica(script, orden, python=page.env.python, receta=receta, salida=salida,
                                          mods=fab_mods.get().strip() or None, informe=fab_informe.get().strip() or None)
        except ValueError as ex:
            page.set_status(page.fab_status, "warn", str(ex))
            return
        titulo = {"construir": T_("Fábrica SDBH: construir", "SDBH Factory: build"),
                  "validar": T_("Fábrica SDBH: validar", "SDBH Factory: validate"),
                  "lote": T_("Fábrica SDBH: lote", "SDBH Factory: batch")}[orden]

        def done(job):
            if not page.alive:
                return
            filas = validar.parsear_salida_fabrica(job.text, job.rc, nucleo.LANG == "en")
            errores = [x for x in filas if x[0] == "error"]
            if errores:
                det = errores[0][2] or errores[0][1]
                page.set_status(page.fab_status, "err", T_("Fábrica: %s", "Factory: %s") % det)
            elif job.rc == 0:
                n = sum(1 for x in filas if x[0] == "ok")
                page.set_status(page.fab_status, "ok", T_(
                    "Fábrica: %d paquete(s) correcto(s). Salen con .disabled: actívalos en Mis mods para probarlos.",
                    "Factory: %d package(s) OK. They ship with .disabled: enable them in My mods to test them.") % n)
        page.run(cmd, titulo, done, page.fab_status)

    botones = []
    bf = tk.Frame(g, bg=C_["card"])
    bf.grid(row=13, column=0, columnspan=2, sticky="w", pady=(8, 0))
    for txt, fn, tip in (
            (T_("Crear borrador", "Create draft"), _fab_plantilla,
             T_("Genera un borrador TOML revisable con la fuente indicada.", "Generates a reviewable TOML draft from "
               "the given source.")),
            (T_("Construir", "Build"), lambda: _fab_orden("construir"),
             T_("Construye un paquete .disabled desde la receta TOML.", "Builds a .disabled package from the TOML "
               "recipe.")),
            (T_("Validar", "Validate"), lambda: _fab_orden("validar"),
             T_("Valida la receta y el paquete (mutaciones y doble reconstrucción).", "Validates the recipe and "
               "package (mutations and double rebuild).")),
            (T_("Lote", "Batch"), lambda: _fab_orden("lote"),
             T_("Reserva filas y construye/valida varias recetas juntas.", "Reserves rows and builds/validates "
               "several recipes together."))):
        b = _boton(bf, txt, fn, tip)
        b.pack(side="left", padx=(0, 6))
        botones.append(b)
    if not fabs:
        for b in botones:
            b.state(["disabled"])
    page.fab_status = page.status_label(g)
    page.fab_status.grid(row=14, column=0, columnspan=2, sticky="ew", pady=(8, 0))
    return card


def _panel_xv2(body, page):
    """Sección Xenoverse 2 E3 (importador, verificación, catálogo CaC y pieza suelta)."""
    T_ = T
    info = _info_xv2()
    rutas = info["rutas"]
    hay_imp, hay_ver, hay_cac = info["importar"], info["verificar"], info["cac"]
    aviso = tk.Label(body, text=T_(
        "Uso local con tu copia de Xenoverse 2 (Steam, solo lectura). El mod resultante sale desactivado (.disabled) "
        "con aviso «No distribuir»: no lo compartas. Motor: xv2/xv2_importar.py · verificación: xv2/xv2_verificar.py "
        "· piezas CaC: xv2/xv2_cac.py.", "Local use with your own Xenoverse 2 copy (Steam, read-only). The resulting "
        "mod ships disabled (.disabled) marked 'Do not distribute': do not share it. Engine: xv2/xv2_importar.py · "
        "verification: xv2/xv2_verificar.py · CaC pieces: xv2/xv2_cac.py."),
        bg=C["accent_soft"], fg=C["warn"], font=F["small"], anchor="w", justify="left", wraplength=900, padx=8,
        pady=6)
    aviso.pack(fill="x", pady=(0, 8))
    if not (hay_imp or hay_ver or hay_cac):
        hint(body, T_("El importador de Xenoverse 2 (xv2/xv2_importar.py) no está en este Kit. Puedes seguir "
                      "importando de los otros juegos de arriba.", "The Xenoverse 2 importer (xv2/xv2_importar.py) "
                      "is not in this Kit. You can still import from the other games above."), bg=C["card"],
             wrap=880).pack(fill="x")
        return
    g = tk.Frame(body, bg=C["card"])
    g.pack(fill="x")
    g.columnconfigure(1, weight=1)
    r = 0
    label(g, T_("Personaje XV2", "XV2 character"), bg=C["card"]).grid(row=r, column=0, sticky="w", padx=(0, 10),
                                                                    pady=2)
    fr = tk.Frame(g, bg=C["card"])
    fr.grid(row=r, column=1, sticky="w", pady=2)
    xv2_char = tk.StringVar(value="GOK")
    xv2_sobre = tk.StringVar(value="0")
    xv2_cpk = tk.StringVar()
    ttk.Entry(fr, textvariable=xv2_char, width=8).pack(side="left")
    label(fr, T_("Sobre B3 (ID)", "B3 target (ID)"), bg=C["card"]).pack(side="left", padx=(10, 4))
    ttk.Entry(fr, textvariable=xv2_sobre, width=6).pack(side="left")
    label(fr, " data.cpk ", fg=C["dim"], bg=C["card"]).pack(side="left", padx=(10, 4))
    PathEntry(fr, xv2_cpk, "file", width=28, bg=C["card"]).pack(side="left")
    r += 1
    hint(g, T_("Código de 3 letras de XV2 (p. ej. GOK) y personaje de B3 al que sustituye (0 Goku, 7 Vegeta, 11 "
               "Piccolo). data.cpk vacío = detectar tu copia de Steam.", "3-letter XV2 code (e.g. GOK) and B3 "
               "character it replaces (0 Goku, 7 Vegeta, 11 Piccolo). Empty data.cpk = detect your Steam copy."),
         bg=C["card"], wrap=880).grid(row=r, column=0, columnspan=2, sticky="w")
    r += 1
    brow = tk.Frame(g, bg=C["card"])
    brow.grid(row=r, column=0, columnspan=2, sticky="w", pady=(4, 2))
    xv2_status = page.status_label(g)
    xv2_status.configure(bg=C["card"])

    def do_xv2_import():
        if not hay_imp:
            page.set_status(xv2_status, "warn", T_("No está xv2/xv2_importar.py en este Kit.",
                                                   "xv2/xv2_importar.py is not in this Kit."))
            return
        try:
            sobre = int(xv2_sobre.get().strip())
        except ValueError:
            page.set_status(xv2_status, "warn", T_("El sobre B3 debe ser un número (0-63).", "B3 target must be a "
                                                   "number (0-63)."))
            return
        personaje = xv2_char.get().strip().upper()
        if not personaje:
            page.set_status(xv2_status, "warn", T_("Escribe el código del personaje XV2 (p. ej. GOK).",
                                                   "Type the XV2 character code (e.g. GOK)."))
            return
        try:
            cmd = validar.cmd_xv2_importar(rutas["xv2_importar"], python=page.env.python, personaje=personaje,
                                           sobre=sobre, mods=page.env.mods, us=page.env.us or None,
                                           cpk=xv2_cpk.get().strip() or None)
        except ValueError as ex:
            page.set_status(xv2_status, "warn", str(ex))
            return
        if not cmd:
            page.set_status(xv2_status, "warn", T_("No está xv2/xv2_importar.py en este Kit.",
                                                  "xv2/xv2_importar.py is not in this Kit."))
            return

        def done(job):
            page.app.cache.pop("mods", None)
            if not page.alive:
                return
            lvl, txt = page.app.outcome(job, T_("Mod local creado y desactivado (.disabled). Actívalo en Mis mods "
                                                "para probarlo. No distribuir.", "Local mod created and disabled "
                                                "(.disabled). Enable it in My mods to test it. Do not distribute."))
            page.set_status(xv2_status, lvl, txt)
        page.run(cmd, T_("Importando de Xenoverse 2: %s", "Importing from Xenoverse 2: %s") % personaje, done,
                 xv2_status)

    b = _boton(brow, T_("Importar de XV2", "Import from XV2"), do_xv2_import,
               T_("Convierte el personaje de tu copia de Xenoverse 2 en un mod local desactivado.",
                 "Converts the character from your Xenoverse 2 copy into a disabled local mod."))
    b.pack(side="left")
    if not hay_imp:
        b.state(["disabled"])
    brow2 = tk.Frame(g, bg=C["card"])
    brow2.grid(row=r + 1, column=0, columnspan=2, sticky="w", pady=(2, 0))
    xv2_bin = tk.StringVar()
    label(brow2, T_("Bin XV2 convertido", "Converted XV2 bin"), bg=C["card"]).pack(side="left", padx=(0, 6))
    PathEntry(brow2, xv2_bin, "file", [("Bin #AMB", "*.bin *.amb"), (T_("Todos", "All"), "*.*")], width=42,
              bg=C["card"]).pack(side="left")

    def do_xv2_verificar():
        if not hay_ver:
            page.set_status(xv2_status, "warn", T_("No está xv2/xv2_verificar.py en este Kit.",
                                                   "xv2/xv2_verificar.py is not in this Kit."))
            return
        try:
            cmd = validar.cmd_xv2_verificar(rutas["xv2_verificar"], xv2_bin.get().strip() or None,
                                            python=page.env.python)
        except ValueError as ex:
            page.set_status(xv2_status, "warn", str(ex))
            return
        if not cmd:
            page.set_status(xv2_status, "warn", T_("No está xv2/xv2_verificar.py en este Kit.",
                                                   "xv2/xv2_verificar.py is not in this Kit."))
            return

        def done(job):
            if not page.alive:
                return
            filas = validar.parsear_salida_validador("xv2_verificar", job.text, job.rc, nucleo.LANG == "en")
            errores = [x for x in filas if x[0] == "error"]
            if errores:
                page.set_status(xv2_status, "err", "; ".join(x[1] for x in errores[:3]))
            else:
                page.set_status(xv2_status, "ok", filas[0][1] + (("  " + filas[0][2]) if filas[0][2] else ""))
        page.run(cmd, T_("Verificar bin XV2", "Check XV2 bin"), done, xv2_status)

    b = _boton(brow2, T_("Verificar bin", "Check bin"), do_xv2_verificar,
               T_("Revisa un bin #AMB convertido (draw_oracle, skin_slots y bind).", "Checks a converted #AMB bin "
                 "(draw_oracle, skin_slots and bind)."))
    b.pack(side="left", padx=(6, 0))
    if not hay_ver:
        b.state(["disabled"])
    xv2_status.grid(row=r + 2, column=0, columnspan=2, sticky="ew", pady=(4, 0))
    r += 3
    # Catálogo CaC y pieza suelta
    tk.Frame(g, bg=C["line"], height=1).grid(row=r, column=0, columnspan=2, sticky="ew", pady=(8, 6))
    r += 1
    craw = tk.Frame(g, bg=C["card"])
    craw.grid(row=r, column=0, columnspan=2, sticky="ew", pady=2)
    label(craw, T_("Catálogo CaC", "CaC catalogue"), bg=C["card"]).pack(side="left", padx=(0, 6))
    raza_var = tk.StringVar(value="HUM")
    ttk.Combobox(craw, textvariable=raza_var, values=["HUM", "HUF", "NMC", "FRI", "MAM", "MAF"], state="readonly",
                 width=6).pack(side="left")
    xv2_juego = tk.StringVar(value=page.env.game or "")
    label(craw, T_("Carpeta del juego B3", "B3 game folder"), bg=C["card"]).pack(side="left", padx=(10, 4))
    PathEntry(craw, xv2_juego, "dir", width=34, bg=C["card"]).pack(side="left")
    cac_status = page.status_label(g)
    cac_status.configure(bg=C["card"])
    cac_status.grid(row=r + 1, column=0, columnspan=2, sticky="ew", pady=(2, 0))

    def do_xv2_cac():
        if not hay_imp:
            page.set_status(cac_status, "warn", T_("No está xv2/xv2_importar.py en este Kit.",
                                                  "xv2/xv2_importar.py is not in this Kit."))
            return
        try:
            cmd = validar.cmd_xv2_cac(rutas["xv2_importar"], python=page.env.python, juego=xv2_juego.get().strip(),
                                      raza=raza_var.get(), cpk=xv2_cpk.get().strip() or None)
        except ValueError as ex:
            page.set_status(cac_status, "warn", str(ex))
            return
        if not cmd:
            page.set_status(cac_status, "warn", T_("No está xv2/xv2_importar.py en este Kit.",
                                                  "xv2/xv2_importar.py is not in this Kit."))
            return

        def done(job):
            if not page.alive:
                return
            lvl, txt = page.app.outcome(job, T_("Catálogo local preparado en res/datos/xv2_cac.toml (sin tocar XV2).",
                                                "Local catalogue prepared in res/datos/xv2_cac.toml (XV2 untouched)."))
            page.set_status(cac_status, lvl, txt)
        page.run(cmd, T_("Catálogo CaC XV2 (%s)", "XV2 CaC catalogue (%s)") % raza_var.get(), done, cac_status)

    b = _boton(craw, T_("Preparar catálogo CaC", "Prepare CaC catalogue"), do_xv2_cac,
               T_("Prepara el catálogo local de piezas (HUM por defecto) usando xv2/xv2_cac.py.",
                 "Prepares the local piece catalogue (HUM by default) using xv2/xv2_cac.py."))
    b.pack(side="left", padx=(8, 0))
    if not hay_imp:
        b.state(["disabled"])
    r += 2
    prow = tk.Frame(g, bg=C["card"])
    prow.grid(row=r, column=0, columnspan=2, sticky="ew", pady=2)
    label(prow, T_("Pieza suelta", "Single piece"), bg=C["card"]).pack(side="left", padx=(0, 6))
    xv2_pieza = tk.StringVar(value="Bust:300")
    ttk.Entry(prow, textvariable=xv2_pieza, width=12).pack(side="left")
    xv2_plantilla = tk.StringVar()
    label(prow, " plantilla ", fg=C["dim"], bg=C["card"]).pack(side="left", padx=(6, 4))
    PathEntry(prow, xv2_plantilla, "file", width=26, bg=C["card"]).pack(side="left")
    xv2_salida = tk.StringVar()
    label(prow, " salida ", fg=C["dim"], bg=C["card"]).pack(side="left", padx=(6, 4))
    PathEntry(prow, xv2_salida, "save", width=24, bg=C["card"]).pack(side="left")
    pieza_status = page.status_label(g)
    pieza_status.configure(bg=C["card"])
    pieza_status.grid(row=r + 1, column=0, columnspan=2, sticky="ew", pady=(2, 0))

    def do_xv2_pieza():
        if not hay_imp:
            page.set_status(pieza_status, "warn", T_("No está xv2/xv2_importar.py en este Kit.",
                                                    "xv2/xv2_importar.py is not in this Kit."))
            return
        try:
            pieza = xv2_pieza.get().strip()
            if not pieza or ":" not in pieza:
                raise ValueError(T_("Indica la pieza como TIPO:MODELO (p. ej. Bust:300).", "Type the piece as "
                                    "TYPE:MODEL (e.g. Bust:300)."))
            if not xv2_salida.get().strip():
                raise ValueError(T_("Elige el archivo de salida de la pieza.", "Pick the output file for the piece."))
            cmd = validar.cmd_xv2_importar(rutas["xv2_importar"], python=page.env.python,
                                           pieza=pieza, raza=raza_var.get(),
                                           plantilla=xv2_plantilla.get().strip() or None,
                                           salida=xv2_salida.get().strip(), cpk=xv2_cpk.get().strip() or None)
            if not cmd:
                raise ValueError(T_("No está xv2/xv2_importar.py en este Kit.",
                                    "xv2/xv2_importar.py is not in this Kit."))
        except ValueError as ex:
            page.set_status(pieza_status, "warn", str(ex))
            return

        def done(job):
            if not page.alive:
                return
            lvl, txt = page.app.outcome(job, T_("Pieza exportada.", "Piece exported."))
            page.set_status(pieza_status, lvl, txt)
        page.run(cmd, T_("Pieza XV2: %s", "XV2 piece: %s") % xv2_pieza.get().strip(), done, pieza_status)

    b = _boton(prow, T_("Probar pieza", "Try piece"), do_xv2_pieza,
               T_("Genera un bin de una pieza del catálogo CaC (xv2/xv2_cac.py).", "Generates a bin for one catalogue "
                 "CaC piece (xv2/xv2_cac.py)."))
    b.pack(side="left", padx=(8, 0))
    if not hay_imp or not hay_cac:
        b.state(["disabled"])
    if not hay_cac:
        hint(g, T_("No está el módulo de piezas xv2/xv2_cac.py.", "The catalogue module xv2/xv2_cac.py is missing."),
             bg=C["card"], wrap=880).grid(row=r + 2, column=0, columnspan=2, sticky="w")


# --------------------------------------------------------------------------------- importar
class ImporterPage(Page):
    key = "importer"

    def build(self):
        self.header(T("Importar personaje de otro juego", "Import a character from another game"),
                    T("Elige el juego, después el personaje, revisa el nombre y pulsa Importar. Se añade al juego "
                      "al pulsar JUGAR (o con «Reconstruir ahora»).",
                      "Pick the game, then the character, check the name and press Import. It is added to the "
                      "game when you press PLAY (or with 'Rebuild now')."))
        sf, body = self.scroll_body()
        self.src, self.sel = None, None
        c1 = Card(body, "1. " + T("Elige el juego", "Pick the game"),
                  T("Pon TUS copias en la carpeta ps2_games (mira «Comprobar instalación»).",
                    "Put YOUR copies in the ps2_games folder (see 'Check installation')."))
        c1.pack(fill="x", pady=(0, 12))
        self.tiles = tk.Frame(c1.body, bg=C["card"])
        self.tiles.pack(fill="x")
        bf = tk.Frame(c1.body, bg=C["card"])
        bf.pack(fill="x", pady=(8, 0))
        ttk.Button(bf, text="⟳  " + T("Buscar de nuevo", "Look again"), style="Small.TButton",
                   command=lambda: self.query(True)).pack(side="left")
        ttk.Button(bf, text=T("Abrir ps2_games", "Open ps2_games"), style="Small.TButton",
                   command=lambda: (os.makedirs(self.env.ps2, exist_ok=True), open_path(self.env.ps2))).pack(
            side="left", padx=6)
        self.c1_status = self.status_label(c1.body)
        self.c1_status.pack(fill="x", pady=(6, 0))

        c2 = Card(body, "2. " + T("Elige el personaje", "Pick the character"))
        c2.pack(fill="x", pady=(0, 12))
        sr = tk.Frame(c2.body, bg=C["card"])
        sr.pack(fill="x", pady=(0, 6))
        self.search = tk.StringVar()
        self.search.trace_add("write", lambda *_: self.fill_entries())
        label(sr, "⌕", fg=C["dim"], font=F["h3"], bg=C["card"]).pack(side="left")
        ttk.Entry(sr, textvariable=self.search, width=34).pack(side="left", padx=6)
        self.count = label(sr, "", fg=C["dim"], bg=C["card"])
        self.count.pack(side="left", padx=8)
        if self.adv:
            self.v_folder = tk.StringVar()
            label(sr, T("--carpeta (b3)", "Extra folder (B3)"), fg=C["dim"], bg=C["card"]).pack(side="left", padx=(16, 4))
            PathEntry(sr, self.v_folder, "dir", width=30, bg=C["card"]).pack(side="left")
            Tooltip(sr.winfo_children()[-1], T("Carpeta extra con modelos de la comunidad (.amb / .amo+.amt) para la "
                                               "fuente Budokai 3.", "Extra folder with community models (.amb / "
                                               ".amo+.amt) for the Budokai 3 source."))
        tf = tk.Frame(c2.body, bg=C["card"])
        tf.pack(fill="x")
        self.tree = ttk.Treeview(tf, columns=("contenido", "base"), show="tree headings", height=10,
                                 selectmode="browse")
        self.tree.heading("#0", text=T("Personaje", "Character"))
        self.tree.heading("contenido", text=T("Contenido", "Content"))
        self.tree.heading("base", text=T("Golpes", "Moves"))
        self.tree.column("#0", width=260, minwidth=140)
        self.tree.column("contenido", width=240, minwidth=120)
        self.tree.column("base", width=260, minwidth=120)
        vsb = ttk.Scrollbar(tf, orient="vertical", command=self.tree.yview)
        self.tree.configure(yscrollcommand=vsb.set)
        self.tree.pack(side="left", fill="x", expand=True)
        vsb.pack(side="right", fill="y")
        self.tree.bind("<<TreeviewSelect>>", lambda _e: self.pick_entry())
        self.c2_status = self.status_label(c2.body)
        self.c2_status.pack(fill="x", pady=(6, 0))

        c3 = Card(body, "3. " + T("Nombre y golpes base", "Name and base moves"))
        c3.pack(fill="x", pady=(0, 12))
        g = c3.body
        g.columnconfigure(1, weight=1)
        self.name = tk.StringVar()
        label(g, T("Nombre en el select", "Select-screen name"), bg=C["card"]).grid(row=0, column=0, sticky="w",
                                                                                  padx=(0, 12), pady=4)
        ttk.Entry(g, textvariable=self.name, width=34).grid(row=0, column=1, sticky="w", pady=4)
        self.banner = BannerPreview(g, 360, 42)
        self.banner.grid(row=1, column=1, sticky="w")
        self.name.trace_add("write", lambda *_: self._name_changed())
        label(g, T("Golpes de (personaje base)", "Moves from (base character)"), bg=C["card"]).grid(row=2, column=0, sticky="w",
                                                                                    padx=(0, 12), pady=4)
        self.donor = tk.StringVar()
        self.donor_cb = ttk.Combobox(g, textvariable=self.donor, state="readonly", width=40, height=20)
        self.donor_cb.grid(row=2, column=1, sticky="w", pady=4)
        hint(g, T("El personaje del juego del que toma lo que le falte (agarres, modo hiper...).",
                  "The game character it takes whatever it lacks from (throws, hyper mode...)."),
             bg=C["card"]).grid(row=3, column=1, sticky="w")
        # preset de presets_importar.toml (respeta el juego de origen / solo el modelo) + opciones
        label(g, T("Preset", "Preset"), bg=C["card"]).grid(row=4, column=0, sticky="w", padx=(0, 12), pady=4)
        # la lista sale de presets_importar.toml (importar.py lista FUENTE): un preset nuevo aparece solo
        self.preset_keys = ["original", "solo_modelos"]
        self.preset = tk.StringVar(value=preset_label("original"))
        self.preset_cb = ttk.Combobox(g, textvariable=self.preset, values=[preset_label(k) for k in self.preset_keys],
                                      state="readonly", width=40)
        self.preset_cb.grid(row=4, column=1, sticky="w", pady=4)
        self.preset_cb.bind("<<ComboboxSelected>>", self.preset_sync)
        self.v_ground = tk.BooleanVar(value=True)
        self.v_pose = tk.BooleanVar(value=True)
        self.v_combo_tech = tk.BooleanVar(value=True)
        # fisica del pelo y la ropa: la del preset, la del donante o ninguna (--opcion fisica)
        self.physics_opts = [(T("Física: la del preset", "Physics: as the preset says"), None),
                             (T("Física del pelo y la ropa del donante", "Donor hair and cloth physics"), "donante"),
                             (T("Sin física (pelo y ropa rígidos)", "No physics (rigid hair and cloth)"), "ninguna")]
        self.physics_cb = ttk.Combobox(g, values=[x[0] for x in self.physics_opts], state="readonly", width=40)
        self.physics_cb.current(0)
        self.physics_cb.grid(row=5, column=1, sticky="w", pady=2)
        checks = tk.Frame(g, bg=C["card"])
        checks.grid(row=6, column=1, sticky="w")
        ttk.Checkbutton(checks, text=T("Pies al suelo", "Feet on the ground"), variable=self.v_ground).pack(side="left")
        ttk.Checkbutton(checks, text=T("Pose del select propia", "Own select pose"), variable=self.v_pose).pack(
            side="left", padx=(12, 0))
        ttk.Checkbutton(checks, text=T("Técnica al final de los combos", "Technique at combo end"),
                        variable=self.v_combo_tech).pack(side="left", padx=(12, 0))
        # golpes y voces: lo que diga el preset o cambiarlo aqui (--opcion golpes / voces de importar.py)
        self.moves_opts = [(T("Golpes: los del preset", "Moves: as the preset says"), None),
                           (T("Golpes: los del juego original", "Moves: the original game's"), "fuente"),
                           (T("Golpes: los del personaje base", "Moves: the base character's"), "donante")]
        self.voice_opts = [(T("Voces: las del preset", "Voices: as the preset says"), None),
                           (T("Voces: las del juego original", "Voices: the original game's"), "fuente"),
                           (T("Voces: las del personaje base", "Voices: the base character's"), "donante"),
                           (T("Sin voces", "No voices"), "ninguna")]
        self.moves_cb = ttk.Combobox(g, values=[x[0] for x in self.moves_opts], state="readonly", width=40)
        self.moves_cb.current(0)
        self.moves_cb.grid(row=7, column=1, sticky="w", pady=2)
        self.voice_cb = ttk.Combobox(g, values=[x[0] for x in self.voice_opts], state="readonly", width=40)
        self.voice_cb.current(0)
        self.voice_cb.grid(row=8, column=1, sticky="w", pady=2)
        # --calibrar-altura: iguala la guardia a la de Goku HD (opcional, apagado por defecto)
        cal = tk.Frame(g, bg=C["card"])
        cal.grid(row=9, column=1, sticky="w", pady=(6, 0))
        self.v_calibrar = tk.BooleanVar(value=False)
        self.cal_umbral = tk.StringVar(value="1.5")
        cal_ok = True
        try:
            cal_ok = bool(validar.detectar_componentes().get("calibrar_altura", False))
        except Exception:  # noqa: BLE001
            cal_ok = True
        cal_cb = ttk.Checkbutton(cal, text=T("Calibrar altura en guardia (Goku HD)", "Calibrate guard height (HD "
                                             "Goku)"), variable=self.v_calibrar, style="Card.TCheckbutton")
        cal_cb.pack(side="left")
        label(cal, T("umbral %", "threshold %"), fg=C["dim"], bg=C["card"]).pack(side="left", padx=(10, 4))
        cal_en = ttk.Entry(cal, textvariable=self.cal_umbral, width=5)
        cal_en.pack(side="left")
        Tooltip(cal_cb, T("Añade --calibrar-altura al importar: ajusta la altura en guardia a la de Goku HD si la "
                          "cabeza se desvía más que el umbral. Solo para complexiones parecidas (no Krillin, Cell "
                          "gigante...).", "Adds --calibrar-altura on import: matches the guard height to HD Goku "
                          "when the head deviates more than the threshold. Similar builds only (not Krillin, giant "
                          "Cell...)."))
        Tooltip(cal_en, T("Desviación máxima de la cabeza en % (por defecto 1.5).", "Maximum head deviation in % "
                          "(default 1.5)."))
        if not cal_ok:
            cal_cb.state(["disabled"])
            cal_en.state(["disabled"])
        hint(g, T("Opcional: deja la guardia a la altura de Goku HD; solo si el personaje tiene complexión parecida.",
                  "Optional: sets guard height to HD Goku; only for a similar body build."), bg=C["card"],
             wrap=520).grid(row=10, column=1, sticky="w")
        r = 11
        if self.adv:
            self.slot = tk.StringVar()
            self.after_var = tk.StringVar()
            self.mod = tk.StringVar()
            label(g, "--id (" + T("plaza", "slot") + ")", bg=C["card"]).grid(row=r, column=0, sticky="w", pady=4)
            self.slot_cb = ttk.Combobox(g, textvariable=self.slot, state="readonly", width=40, height=20,
                                        values=[T("Automática", "Automatic")] + slot_values())
            self.slot_cb.grid(row=r, column=1, sticky="w", pady=4)
            self.slot.set(T("Automática", "Automatic"))
            r += 1
            label(g, T("--despues-de", "Cell after"), bg=C["card"]).grid(row=r, column=0, sticky="w", pady=4)
            self.after_cb = ttk.Combobox(g, textvariable=self.after_var, state="readonly", width=40, height=20,
                                         values=donor_values(T("Automática (tras su personaje base)",
                                                               "Automatic (after its base character)")))
            self.after_cb.grid(row=r, column=1, sticky="w", pady=4)
            self.after_var.set(T("Automática (tras su personaje base)", "Automatic (after its base character)"))
            r += 1
            label(g, "--mod (" + T("carpeta", "folder") + ")", bg=C["card"]).grid(row=r, column=0, sticky="w", pady=4)
            ttk.Entry(g, textvariable=self.mod, width=40).grid(row=r, column=1, sticky="w", pady=4)
            r += 1
            hint(g, T("Vacío = automática (imp_<juego>_<nombre>, como el launcher).",
                      "Empty = automatic (imp_<game>_<name>, like the launcher)."), bg=C["card"]).grid(
                row=r, column=1, sticky="w")
            r += 1
        bf = tk.Frame(g, bg=C["card"])
        bf.grid(row=r, column=0, columnspan=2, sticky="w", pady=(12, 0))
        self.import_btn = ttk.Button(bf, text="⇩  " + T("Importar", "Import"), style="Big.Accent.TButton",
                                     command=self.do_import)
        self.import_btn.pack(side="left")
        self.after_frame = tk.Frame(bf, bg=C["card"])
        ttk.Button(self.after_frame, text="⟳  " + T("Reconstruir ahora", "Rebuild now"),
                   command=self.rebuild).pack(side="left", padx=(12, 0))
        ttk.Button(self.after_frame, text=T("Ver en Personajes nuevos", "Show in New characters"),
                   command=lambda: self.app.goto("characters", mod=getattr(self, "last_mod", None))).pack(
            side="left", padx=6)
        self.c3_status = self.status_label(g)
        self.c3_status.grid(row=r + 1, column=0, columnspan=2, sticky="ew", pady=(8, 0))
        self._set_donor_choices(None)

        # 4. ports del proyecto con su receta estandar (ports_oficiales.toml): se recrean con TUS discos
        c4 = Card(body, "4. " + T("Ports oficiales", "Official ports"))
        c4.pack(fill="x", pady=(0, 12))
        hint(c4.body, T("Los personajes portados del proyecto con su receta estándar, que respeta el juego de "
                        "origen. Se crean desde tus juegos de ps2_games; si ya lo tienes, el anterior va a "
                        "mods_respaldo.",
                        "The project's ported characters with their standard recipe, faithful to the source "
                        "game. They are built from your games in ps2_games; an existing one is moved to "
                        "mods_respaldo."), bg=C["card"]).pack(anchor="w")
        self.off_list, self.off_status = {}, {}
        self.off_list["oficiales"] = tk.Frame(c4.body, bg=C["card"])
        self.off_list["oficiales"].pack(fill="x", pady=(6, 0))
        self.off_status["oficiales"] = self.status_label(c4.body)
        self.off_status["oficiales"].pack(fill="x", pady=(6, 0))

        # 5. personajes de la vision (ports_vision.toml): propuestas, mismas recetas y mismos botones
        c5 = Card(body, "5. " + T("Personajes de la visión (beta)", "Vision characters (beta)"))
        c5.pack(fill="x", pady=(0, 12))
        hint(c5.body, T("Propuestas de personajes nuevos: trajes de otras épocas, fusiones de Budokai 2 y Goku de "
                        "Heroes. No son oficiales y pueden tener fallos. Se crean desde tus juegos de ps2_games.",
                        "Proposed new characters: costumes from other eras, Budokai 2 fusions and Heroes Goku. "
                        "They are not official and may have bugs. Built from your games in ps2_games."),
             bg=C["card"]).pack(anchor="w")
        self.off_list["vision"] = tk.Frame(c5.body, bg=C["card"])
        self.off_list["vision"].pack(fill="x", pady=(6, 0))
        self.off_status["vision"] = self.status_label(c5.body)
        self.off_status["vision"].pack(fill="x", pady=(6, 0))

        # 6. Xenoverse 2 E3 (uso local con tu copia de XV2, no distribuir)
        c6 = Card(body, "6. " + T("Xenoverse 2 (E3, uso local)", "Xenoverse 2 (E3, local use)"))
        c6.pack(fill="x", pady=(0, 12))
        _panel_xv2(c6.body, self)

        # 7. Fábrica SDBH (v1/v2): borradores, construir, validar y lote offline
        _panel_fabrica(body, self)

    # catalogo -> --recetas de importar.py oficial(es) (None = ports_oficiales.toml)
    CATALOGS = {"oficiales": None, "vision": "ports_vision.toml"}

    def _recetas(self, cat):
        return ["--recetas", self.CATALOGS[cat]] if self.CATALOGS[cat] else []

    def load_official(self, force=False, cat="oficiales"):
        if not self.env.tools_installed():
            return
        nxt = "vision" if cat == "oficiales" else None       # las dos listas, una detras de otra
        if not force and cat in self.app.cache:
            self.render_official(cat)
            if nxt:
                self.load_official(False, nxt)
            return

        def done(job):
            rows = [ln.split("\t") for ln in job.text.splitlines() if ln.startswith("oficial\t")]
            self.app.cache[cat] = [dict(mod=r[1], name=r[2], src=r[3], ready=r[4] == "listo") for r in rows if len(r) >= 6]
            if self.alive:
                self.render_official(cat)
                if job.rc != 0:
                    self.set_status(self.off_status[cat], "err", T("No se pudo leer la lista: ", "Could not read the "
                                                                   "list: ") + last_line(job.text))
                if nxt and not force:
                    self.load_official(False, nxt)
        self.run(cmd_importer(self.env, ["oficiales"] + self._recetas(cat)),
                 T("Ports oficiales", "Official ports") if cat == "oficiales" else
                 T("Personajes de la visión", "Vision characters"), done, quiet=True)

    def render_official(self, cat="oficiales"):
        box = self.off_list[cat]
        for w in box.winfo_children():
            w.destroy()
        rows = self.app.cache.get(cat) or []
        names = {"iw": "Infinite World", "sb1": "Shin Budokai", "sb2": "Another Road", "b1": "Budokai 1",
                 "b2": "Budokai 2", "sdbh": "Heroes"}
        for i, r in enumerate(rows):
            have = os.path.isdir(os.path.join(self.env.mods, r["mod"]))    # en TU carpeta de mods
            label(box, r["name"], bg=C["card"]).grid(row=i, column=0, sticky="w", padx=(0, 12), pady=2)
            hint(box, names.get(r["src"], r["src"]) + ("" if r["ready"] else T("  (falta el juego)",
                                                                               "  (game missing)")),
                 bg=C["card"]).grid(row=i, column=1, sticky="w", padx=(0, 12))
            b = ttk.Button(box, text=T("Rehacer", "Rebuild") if have else T("Crear", "Create"),
                           command=lambda m=r["mod"]: self.make_official(m, cat))
            b.grid(row=i, column=2, sticky="w", pady=2)
            if not r["ready"]:
                b.state(["disabled"])
        if rows:
            ttk.Button(box, text=T("Crear todos", "Create all"), command=lambda: self.make_official(None, cat)).grid(
                row=len(rows), column=2, sticky="w", pady=(8, 0))

    def make_official(self, mod, cat="oficiales"):
        args = ["oficial"] + self._recetas(cat) + ([mod] if mod else ["--todos"]) + ["--mods", self.env.mods] + \
            self.env.us_args()

        def done(job):
            self.app.cache.pop("mods", None)
            if self.alive:
                lvl, txt = self.app.outcome(job, last_line(job.text) + T(
                    ".  Se añade al juego al pulsar JUGAR en el launcher.",
                    ".  It is added to the game when you press PLAY in the launcher."))
                self.set_status(self.off_status[cat], lvl, txt)
                self.render_official(cat)
        self.run(cmd_importer(self.env, args), T("Creando %s", "Creating %s") % (
            T("ports oficiales", "official ports") if cat == "oficiales" else
            T("personajes de la visión", "vision characters")), done, status=self.off_status[cat])

    def on_show(self):
        self.load_official()
        if "sources" not in self.app.cache:
            self.query(False)
        else:
            self.render_tiles()
            if self.src:
                self.fill_entries()

    def query(self, force):
        if not self.env.tools_installed():
            self.set_status(self.c1_status, "err", T(
                "Para importar instala el «Kit de modding»: cópialo junto a dbz3.exe y sigue su LEEME_KIT.txt.",
                "To import, install the 'Modding kit': copy it next to dbz3.exe and follow its LEEME_KIT.txt."))
            return
        if force:
            self.app.cache.pop("sources", None)
            self.app.cache.pop("entries", None)
        self.render_tiles()

        def done(job):
            srcs = parse_sources(job.text)
            if srcs:
                self.app.cache["sources"] = srcs
            if self.alive:
                self.render_tiles()
                if not srcs:
                    self.set_status(self.c1_status, "err", last_line(job.text) or T("No se encontró nada.",
                                                                                    "Nothing found."))
                else:
                    self.set_status(self.c1_status, "dim", "")
        self.run(cmd_importer(self.env, ["fuentes"]), T("Buscando juegos", "Looking for games"), done, quiet=True)

    def render_tiles(self):
        for w in self.tiles.winfo_children():
            w.destroy()
        srcs = self.app.cache.get("sources")
        if not srcs:
            hint(self.tiles, T("Buscando juegos…", "Looking for games…"), bg=C["card"]).pack(anchor="w")
            return
        cols = 4
        for c in range(cols):
            self.tiles.columnconfigure(c, weight=1, uniform="tiles")
        for i, s in enumerate(srcs):
            ready, dev = s["state"] == "listo", s["state"] == "desarrollo"
            sel = s["id"] == self.src
            bg = C["accent_soft"] if sel else C["frame"]
            t = tk.Frame(self.tiles, bg=bg, highlightthickness=2 if sel else 1,
                         highlightbackground=C["accent"] if sel else C["line"])
            t.grid(row=i // cols, column=i % cols, sticky="nsew", padx=4, pady=4)
            nm = T("Budokai 3 (mods de la comunidad)", "Budokai 3 (community mods)") if s["id"] == "b3" else s["name"]
            tk.Label(t, text=nm, bg=bg, fg=C["text"] if ready else C["dim"], font=F["bold"], anchor="w").pack(
                fill="x", padx=12, pady=(9, 0))
            st = ("✔  " + T("Listo para importar", "Ready to import")) if ready else \
                ("⚠  " + T("En desarrollo", "In development")) if dev else \
                ("✖  " + T("No encontrado en ps2_games", "Not found in ps2_games"))
            tk.Label(t, text=st, bg=bg, fg=C["ok"] if ready else C["warn"] if dev else C["dim"], font=F["small"],
                     anchor="w").pack(fill="x", padx=12, pady=(2, 9))
            Tooltip(t, source_note(s["id"]) + ("\n" + s["path"] if s["path"] else ""))
            make_clickable(t, lambda sid=s["id"]: self.pick_source(sid), bg, C["hover"] if not sel else bg)

    def pick_source(self, sid):
        s = next((x for x in self.app.cache.get("sources") or [] if x["id"] == sid), None)
        if not s:
            return
        if s["state"] != "listo":
            self.src = None
            self.render_tiles()
            self.set_status(self.c1_status, "warn", source_note(sid) + (
                "" if s["state"] == "desarrollo" else "  " + T("(no está en ps2_games)", "(not in ps2_games)")))
            return
        self.src, self.sel = sid, None
        self.set_status(self.c1_status, "dim", source_note(sid))
        self.render_tiles()
        self.search.set("")
        ent = (self.app.cache.get("entries") or {}).get(self._entries_key())
        if ent is not None:
            self.fill_entries()
            return
        self.tree.delete(*self.tree.get_children())
        self.count.configure(text=T("Leyendo el juego… (la primera vez puede tardar un poco)",
                                    "Reading the game… (the first time can take a moment)"))
        args = ["lista", sid]
        if self.adv and sid == "b3" and self.v_folder.get().strip():
            args += ["--carpeta", self.v_folder.get().strip()]
        key = self._entries_key()

        def done(job):
            lst = parse_entries(job.text)
            pres = [ln.split("	")[1] for ln in job.text.splitlines() if ln.startswith("preset	")]
            if job.rc == 0:
                self.app.cache.setdefault("entries", {})[key] = lst
                self.app.cache.setdefault("presets", {})[key] = pres
            if self.alive and self.src == sid:
                self.fill_entries()
                if not lst:
                    help_text = (T("B3 comunidad: el disco PS2 no alimenta esta lista. Pon modelos .amb/.amo en modding resources o elige su carpeta.",
                                   "B3 community: this list does not read the PS2 disc. Place .amb/.amo models in modding resources or choose their folder.")
                                 if sid == "b3" else
                                 T("IW: comprueba la carpeta USR o ISO y que el Kit incluya iw_modelos.json. Mira el detalle del error abajo.",
                                   "IW: check the USR folder or ISO and that the Kit includes iw_modelos.json. See the error details below.")
                                 if sid == "iw" else T("No hay personajes en la fuente elegida; revisa la carpeta.",
                                                                      "No characters in the selected source; check the folder."))
                    detail = last_line(job.text) if job.rc != 0 else ""
                    self.set_status(self.c2_status, "err", help_text + ("  " + detail if detail else ""))
        self.run(cmd_importer(self.env, args), T("Leyendo %s", "Reading %s") % s["name"], done, quiet=True)

    PRESET_CHECKS = (("v_ground", "altura"), ("v_pose", "pose_select"), ("v_combo_tech", "combos_tecnica"))

    def preset_sync(self, _event=None):
        """Las casillas toman los valores del preset elegido (presets_importar.toml; sin clave = si)."""
        i = max(0, self.preset_cb.current())
        key = self.preset_keys[i] if i < len(self.preset_keys) else ""
        vals = read_toml(os.path.join(HERE, "presets_importar.toml")).get(self.src or "", {}).get(key, {})
        for var, k in self.PRESET_CHECKS:
            getattr(self, var).set(vals.get(k, True) is not False)

    def _entries_key(self):
        extra = self.v_folder.get().strip() if self.adv and self.src == "b3" else ""
        return "%s|%s" % (self.src, extra)

    def fill_entries(self):
        pres = (self.app.cache.get("presets") or {}).get(self._entries_key()) or ["original"]
        if pres != self.preset_keys:
            self.preset_keys = pres
            self.preset_cb.configure(values=[preset_label(k) for k in pres])
            self.preset_cb.current(0)
            self.preset_sync()
        self.tree.delete(*self.tree.get_children())
        lst = (self.app.cache.get("entries") or {}).get(self._entries_key()) or []
        needle = self.search.get().lower().strip()
        n = 0
        for i, e in enumerate(lst):
            if needle and needle not in e["name"].lower():
                continue
            if e["kind"] == "b1":
                note = T("%d modelos  ·  golpes, combos y gritos de B1", "%d models  ·  B1 moves, combos and yells") \
                    % e["count"]
            elif e["kind"] == "trajes":
                note = T("1 traje", "1 costume") if e["count"] == 1 else T("%d trajes", "%d costumes") % e["count"]
            elif e["kind"] == "sb":
                note = (T("1 modelo", "1 model") if e["count"] == 1 else T("%d formas", "%d forms") % e["count"]) + \
                    T("  ·  golpes de Shin Budokai", "  ·  Shin Budokai moves")
            else:
                note = T("1 modelo", "1 model") if e["count"] == 1 else T("%d formas", "%d forms") % e["count"]
            base = T("golpes propios (port de la comunidad)", "own moves (community port)") if e["port"] else (
                T("base: ", "base: ") + donor_name(e["donor"]) if e["donor"] >= 0 else T("base: automática",
                                                                                         "base: automatic"))
            self.tree.insert("", "end", iid=str(i), text="  " + e["name"], values=(note, base))
            n += 1
        self.count.configure(text=(T("%d personajes", "%d characters") % n) if self.src else "")

    def pick_entry(self):
        s = self.tree.selection()
        lst = (self.app.cache.get("entries") or {}).get(self._entries_key()) or []
        if not s or int(s[0]) >= len(lst):
            return
        self.sel = lst[int(s[0])]
        self.name.set(self.sel["suggested"] or self.sel["name"])
        self._set_donor_choices(self.sel)
        self.after_frame.pack_forget()
        self.set_status(self.c3_status, "dim", "")

    def _set_donor_choices(self, e):
        auto = T("Automático", "Automatic")
        if e and e["donor"] >= 0:
            auto += " (%s)" % donor_name(e["donor"])
        self.donor_cb.configure(values=donor_values(auto))
        self.donor.set(auto)

    def _name_changed(self):
        self.banner.set(self.name.get())

    def do_import(self):
        e, name = self.sel, self.name.get().strip()
        if not self.src or not e:
            self.set_status(self.c3_status, "warn", T("Elige primero un juego y un personaje.",
                                                      "Pick a game and a character first."))
            return
        if not name:
            self.set_status(self.c3_status, "warn", T("Escribe el nombre.", "Type the name."))
            return
        donor = donor_from_index(self.donor_cb.current(), True)
        i = max(0, self.preset_cb.current())
        extra = ["--preset", self.preset_keys[i]] if i < len(self.preset_keys) else []
        for var, key in self.PRESET_CHECKS:   # siempre explicito: la casilla manda sobre el preset
            extra += ["--opcion", "%s=%s" % (key, "true" if getattr(self, var).get() else "false")]
        for cb, opts, key in ((self.moves_cb, self.moves_opts, "golpes"), (self.voice_cb, self.voice_opts, "voces"),
                              (self.physics_cb, self.physics_opts, "fisica")):
            v = opts[max(0, cb.current())][1]
            if v:
                extra += ["--opcion", "%s=%s" % (key, v)]
        try:
            extra += validar.flags_calibrar_altura(getattr(self, "v_calibrar", None) is not None and
                                                   self.v_calibrar.get(),
                                                   self.cal_umbral.get() if hasattr(self, "cal_umbral") else None)
        except ValueError as ex:
            self.set_status(self.c3_status, "warn", str(ex))
            return
        mod = ""
        if self.adv:
            mod = self.mod.get().strip()
            si = self.slot_cb.current()
            if si > 0:
                extra += ["--id", str(FREE_SLOTS[si - 1][0])]
            ai = donor_from_index(max(0, self.after_cb.current()), True)
            if ai >= 0:
                extra += ["--despues-de", str(ai)]
            if self.src == "b3" and self.v_folder.get().strip():
                extra += ["--carpeta", self.v_folder.get().strip()]
            if mod and os.path.exists(os.path.join(self.env.mods, mod)):
                if not self.app.ask(T("La carpeta %s ya existe y se sobrescribirá. ¿Seguir?",
                                      "Folder %s already exists and will be overwritten. Continue?") % mod):
                    return
        if not mod:
            mod = unique_mod_name(self.env.mods, mod_slug(self.src, name))
        self.last_mod = mod
        cmd = cmd_import_character(self.env, self.src, e["key"], mod, name, donor, extra)

        def done(job):
            ok = job.rc == 0 and "listo: " in job.text   # el texto solo no basta: un fallo tardio tambien lo imprime
            self.app.cache.pop("mods", None)
            if not self.alive:
                return
            if ok:
                self.set_status(self.c3_status, "ok", T(
                    "Importado en mods\\%s. Se añade al juego al pulsar JUGAR (o con «Reconstruir ahora»).",
                    "Imported into mods\\%s. It is added to the game when you press PLAY (or with 'Rebuild now').")
                                % mod)
                self.after_frame.pack(side="left")
            else:
                lvl, txt = self.app.outcome(job)
                self.set_status(self.c3_status, "err", T("No se pudo importar: ", "Import failed: ") + (
                    last_line(job.text) or txt))
        self.run(cmd, T("Importando %s", "Importing %s") % name, done, self.c3_status)

    def rebuild(self):
        self.run(cmd_roster_build(self.env, True), T("Reconstruir personajes nuevos", "Rebuild new characters"),
                 None, self.c3_status, T("Listo: personajes nuevos montados.", "Done: new characters built."))
