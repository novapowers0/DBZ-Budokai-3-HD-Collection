# -*- coding: utf-8 -*-
"""De una imagen a un traje o a un personaje nuevo (motor: trajes_imagen.py).

El Kit propone los colores de cada zona; el usuario los corrige con un clic sobre la imagen. Nada sale del PC."""
from __future__ import annotations

import json
import shutil

from kit import nucleo
from kit.nucleo import *  # noqa: F401,F403
from kit.paginas.generador import TRABAJO, bombear


def _motor():
    import trajes_imagen          # numpy/PIL: solo al usar la pagina
    return trajes_imagen


# Plantillas de detalle: v = altura dentro de la zona (0 abajo, 1 arriba); x = 0 en el centro, + = izquierda del personaje
def _plantillas(col):
    osc = "#141018"
    return [
        (T("Escote en V", "V-neck"), {"tipo": "poligono", "zona": "torso", "puntos": [[-1.2, 1.1], [1.2, 1.1], [0, 0.5]],
                                      "color": "piel", "lado": "frente"}),
        (T("Pechera", "Chest panel"), {"tipo": "poligono", "zona": "torso", "lado": "frente", "color": col,
                                       "puntos": [[-0.8, 1.1], [0.8, 1.1], [0.9, 0], [-0.9, 0]]}),
        (T("Franja", "Band"), {"tipo": "banda", "zona": "torso", "v0": 0.0, "v1": 0.3, "color": col}),
        (T("Ribete", "Trim"), {"tipo": "linea", "zona": "torso", "eje": "v", "en": 0.3, "grosor_v": 0.03, "color": col}),
        (T("Puño o muñequera", "Cuff or wristband"), {"tipo": "banda", "zona": "antebrazo", "v0": 0.0, "v1": 0.3, "color": col}),
        (T("Caña de la bota", "Boot shaft"), {"tipo": "banda", "zona": "pierna", "v0": 0.0, "v1": 0.45, "color": col}),
        (T("Rayas", "Stripes"), {"tipo": "rayas", "zona": "muslo", "color": osc, "paso": 0.17}),
        (T("Emblema en la espalda", "Back emblem"), {"tipo": "poligono", "zona": "torso", "lado": "espalda", "color": col,
                                                     "borde": osc, "puntos": [[-0.6, 0.8], [0.6, 0.8], [0.6, 0.4], [-0.6, 0.4]]}),
    ]


def _con_ayuda(raiz):
    """Ayuda emergente de los botones de esta pagina (la exige la autoprueba del Kit)."""
    ayudas = {T(es, en): T(tes, ten) for es, en, tes, ten in (
        ("Elegir imagen…", "Choose image…", "Abre un dibujo o captura de cuerpo entero; el Kit propone los colores.",
         "Open a full-body drawing or screenshot; the Kit proposes the colours."),
        ("Abrir ficha…", "Open sheet…", "Sigue un trabajo guardado o abre la ficha que te dio un asistente.",
         "Continue saved work or open the sheet an assistant gave you."),
        ("Guardar ficha…", "Save sheet…", "Guarda colores y detalles para seguir otro día o compartirlos.",
         "Save colours and details to continue later or share them."),
        ("Buscar el cuerpo que más se parece", "Find the closest body", "Compara la imagen con los personajes del juego y elige la mejor base.",
         "Compare the picture with the game's characters and pick the best base."),
        ("✚ Añadir", "✚ Add", "Añade el detalle elegido con el color de la zona marcada; luego puedes ajustarlo.",
         "Add the chosen detail in the selected area's colour; you can adjust it afterwards."),
        ("Crear y ver", "Create and preview", "Pinta el traje y lo enseña al lado de tu imagen. No cambia el juego.",
         "Paint the costume and show it next to your picture. The game is not changed."),
        ("Añadir a mis mods", "Add to my mods", "Copia el resultado a tus mods. Si ya existía, guarda antes la versión anterior.",
         "Copy the result to your mods. An existing version is backed up first."),
        ("✚ Añadir pieza", "✚ Add part", "Pone en relieve una pieza de un traje del juego (hombreras, capa, turbante, rastreador).",
         "Add a 3D part from a game costume (shoulder pads, cape, turban, scouter)."),
        ("Otro…", "Other…", "Elige el color de esta zona a mano.", "Pick this area's colour by hand."),
        ("Piel", "Skin", "Deja esta zona al descubierto, con el tono de piel del juego.", "Leave this area bare, with the game's skin tone."),
        ("No tocar", "Leave as is", "Conserva lo que el personaje base lleva en esta zona.", "Keep what the base character wears here."))}
    for w in raiz.winfo_children():
        if isinstance(w, ttk.Button) and not getattr(w, "_con_tip", False) and str(w.cget("text")) in ayudas:
            Tooltip(w, ayudas[str(w.cget("text"))])
        _con_ayuda(w)


class ImagePage(Page):
    key = "image"
    ALTO = 460

    def build(self):
        self.ficha = self.im = self.foto = self.vista_foto = self.mod = None
        self.escala, self.sel, self.filas, self._bases, self.ocupado = 1.0, "torso", {}, [], False
        self.header(T("Colores desde una imagen", "Colours from an image"),
                    T("Recolorea un personaje del juego con los colores de tu imagen. Es un cambio rápido: no crea prendas "
                      "nuevas. Para un traje hecho a medida hay que modelarlo y pintarlo. Todo se hace en tu PC.",
                      "Recolours a game character with the colours of your image. It is a quick change: it does not create new "
                      "garments. A custom costume has to be modelled and painted. Everything runs on your PC."))
        _sf, body = self.scroll_body()
        try:
            _motor()
        except ImportError as ex:
            label(body, T("Falta una pieza de Python (%s). Instálala desde «Entorno» y vuelve a abrir esta página.",
                          "A Python module is missing (%s). Install it from 'Environment' and reopen this page.") % ex.name,
                  fg=C["warn"]).pack(fill="x")
            return

        c = Card(body, T("1. Imagen y personaje", "1. Image and character"))
        c.pack(fill="x", pady=(0, 12))
        g = c.body
        g.columnconfigure(1, weight=1)
        self.ruta, self.nombre = tk.StringVar(), tk.StringVar()
        b = tk.Frame(g, bg=C["card"])
        b.grid(row=0, column=0, columnspan=2, sticky="w", pady=(0, 6))
        ttk.Button(b, text=T("Elegir imagen…", "Choose image…"), style="Accent.TButton", command=self.elegir).pack(side="left")
        ttk.Button(b, text=T("Abrir ficha…", "Open sheet…"), style="Small.TButton", command=self.abrir_ficha).pack(side="left", padx=8)
        ttk.Button(b, text=T("Guardar ficha…", "Save sheet…"), style="Small.TButton", command=self.guardar_ficha).pack(side="left")
        label(g, T("Nombre", "Name"), bg=C["card"]).grid(row=1, column=0, sticky="w", padx=(0, 12), pady=4)
        ttk.Entry(g, textvariable=self.nombre, width=42).grid(row=1, column=1, sticky="w", pady=4)
        label(g, T("Cuerpo de partida", "Starting body"), bg=C["card"]).grid(row=2, column=0, sticky="w", padx=(0, 12), pady=4)
        self.pers = ttk.Combobox(g, values=donor_values(), state="readonly", width=40, height=20)
        self.pers.current(0)
        self.pers.grid(row=2, column=1, sticky="w", pady=4)
        self.pers.bind("<<ComboboxSelected>>", lambda _e: self._trajes())
        label(g, T("Traje de partida", "Starting costume"), bg=C["card"]).grid(row=3, column=0, sticky="w", padx=(0, 12), pady=4)
        self.base = ttk.Combobox(g, state="readonly", width=40)
        self.base.grid(row=3, column=1, sticky="w", pady=4)
        self.es_nuevo = tk.BooleanVar(value=False)
        ttk.Checkbutton(g, text=T("Es un personaje nuevo (no un traje del que has elegido)",
                                  "This is a new character (not a costume for the chosen one)"), variable=self.es_nuevo, style="Card.TCheckbutton",
                        command=self._nuevo).grid(row=4, column=0, columnspan=2, sticky="w", pady=(6, 2))
        self.fn = tk.Frame(g, bg=C["card"])
        self.fn.grid(row=5, column=0, columnspan=2, sticky="w")
        label(self.fn, T("Pelo de", "Hair from"), bg=C["card"]).grid(row=0, column=0, sticky="w", padx=(22, 12), pady=3)
        self.pelo = ttk.Combobox(self.fn, state="readonly", width=36, height=20,
                                 values=donor_values(T("El mismo cuerpo", "Same body")))
        self.pelo.grid(row=0, column=1, sticky="w")
        label(self.fn, T("Golpes y voz de", "Moves and voice from"), bg=C["card"]).grid(row=1, column=0, sticky="w", padx=(22, 12), pady=3)
        self.golpes = ttk.Combobox(self.fn, state="readonly", width=36, height=20,
                                   values=donor_values(T("El mismo cuerpo", "Same body")))
        self.golpes.grid(row=1, column=1, sticky="w")
        ttk.Button(self.fn, text=T("Buscar el cuerpo que más se parece", "Find the closest body"), style="Small.TButton",
                   command=self.buscar_cuerpo).grid(row=2, column=1, sticky="w", pady=4)
        self.pelo.current(0)
        self.golpes.current(0)

        c2 = Card(body, T("2. Colores", "2. Colours"), T(
            "Elige una zona a la derecha y haz clic en la imagen sobre su color. Las marcadas con «?» conviene revisarlas.",
            "Pick a zone on the right, then click its colour on the image. Check the ones marked '?'."))
        c2.pack(fill="x", pady=(0, 12))
        self.lienzo = tk.Canvas(c2.body, width=360, height=self.ALTO, bg=C["frame"], highlightthickness=1,
                                highlightbackground=C["line"], cursor="crosshair")
        self.lienzo.pack(side="left", anchor="n")
        self.lienzo.bind("<Button-1>", self.clic)
        self.zf = tk.Frame(c2.body, bg=C["card"])
        self.zf.pack(side="left", anchor="n", padx=(16, 0))

        c3 = Card(body, T("3. Detalles (opcional)", "3. Details (optional)"), T(
            "Añade una plantilla y ajusta sus números: v es la altura dentro de la zona (0 abajo, 1 arriba) y x el ancho "
            "(0 es el centro). El color sale de la zona elegida arriba. En «piezas» van los accesorios de otros personajes.",
            "Add a template and adjust its numbers: v is the height inside the zone (0 bottom, 1 top) and x the width "
            "(0 is the centre). Its colour comes from the zone picked above. 'piezas' holds accessories from other characters."))
        c3.pack(fill="x", pady=(0, 12))
        d = tk.Frame(c3.body, bg=C["card"])
        d.pack(fill="x", pady=(0, 6))
        self.plantilla = ttk.Combobox(d, state="readonly", width=30, values=[n for n, _ in _plantillas("#ffffff")])
        self.plantilla.current(0)
        self.plantilla.pack(side="left")
        ttk.Button(d, text="✚ " + T("Añadir", "Add"), style="Small.TButton", command=self.anadir).pack(side="left", padx=8)
        e = tk.Frame(c3.body, bg=C["card"])
        e.pack(fill="x", pady=(0, 6))
        self.pieza = ttk.Combobox(e, state="readonly", width=30, values=[T(a, b) for a, b, _o in _motor().PIEZAS])
        self.pieza.current(0)
        self.pieza.pack(side="left")
        ttk.Button(e, text="✚ " + T("Añadir pieza", "Add part"), style="Small.TButton", command=self.anadir_pieza).pack(side="left", padx=8)
        self.texto = tk.Text(c3.body, height=8, bg=C["frame"], fg=C["text"], insertbackground=C["text"], relief="flat",
                             font=("Consolas", 10), wrap="none", undo=True)
        self.texto.pack(fill="x")
        self._detalles([], [])

        bf = tk.Frame(body, bg=C["bg"])
        bf.pack(fill="x", pady=(0, 8))
        self.bcrear = ttk.Button(bf, text=T("Crear y ver", "Create and preview"), style="Big.Accent.TButton", command=self.crear)
        self.bcrear.pack(side="left")
        self.bponer = ttk.Button(bf, text=T("Añadir a mis mods", "Add to my mods"), command=self.instalar, state="disabled")
        self.bponer.pack(side="left", padx=10)
        self.status = self.status_label(body)
        self.status.configure(bg=C["bg"])
        self.status.pack(fill="x", pady=(0, 8))
        self.explica = label(body, "")
        self.explica.pack(fill="x", pady=(0, 8))
        self.vista = tk.Label(body, bg=C["bg"])
        self.vista.pack(anchor="w", pady=(0, 12))
        self._nuevo()
        self._trajes()
        self._zonas()
        bombear(self)

    # ---- estado
    def _estado(self, nivel, texto):
        self.set_status(self.status, nivel, texto)

    def _error(self, ex):
        """Aviso trae los dos idiomas y dice que hacer; lo demas se ensena tal cual."""
        self._estado("err", getattr(ex, "en" if nucleo.LANG == "en" else "es", None) or str(ex) or type(ex).__name__)

    def _pedir(self, texto, fn, fin):
        if self.ocupado:
            return
        self.ocupado = True
        self.bcrear.state(["disabled"])
        self._estado("warn", texto)

        def listo(ok, r):
            self.ocupado = False
            if not self.alive:
                return
            self.bcrear.state(["!disabled"])
            fin(r) if ok else self._error(r)
        TRABAJO.pedir(0, fn, listo)

    def _juego(self):
        return os.path.dirname(self.env.us) if self.env.us else None

    def _nuevo(self):
        (self.fn.grid if self.es_nuevo.get() else self.fn.grid_remove)()

    def _trajes(self, elegido="auto"):
        try:
            n = len(_motor().trajes(donor_from_index(self.pers.current(), False)))
        except (Exception, SystemExit) as ex:  # noqa: BLE001  (sin numpy o sin tablas: la pagina se abre igual)
            self._error(ex)
            n = 0
        self.base.configure(values=[T("Automático (el que más se parece)", "Automatic (closest match)")] +
                            [T("Traje %d", "Costume %d") % (i + 1) for i in range(n)])
        self.base.current(elegido + 1 if isinstance(elegido, int) and elegido < n else 0)

    # ---- imagen y colores
    def elegir(self):
        p = filedialog.askopenfilename(filetypes=[(T("Imágenes", "Images"), "*.png *.jpg *.jpeg *.webp *.bmp"),
                                                  (T("Todos", "All"), "*.*")])
        if p:
            self.leer(p)

    def leer(self, p):
        cid = donor_from_index(self.pers.current(), False)
        nombre = self.nombre.get().strip()

        def fin(r):
            self.poner(r[0])
            av = [a[nucleo.LANG == "en"] if isinstance(a, (tuple, list)) else str(a) for a in r[1]]
            self._estado("warn" if av else "ok", "  ".join(av) or T("Imagen leída. Revisa los colores y pulsa «Crear y ver».",
                                                                   "Image read. Check the colours and press 'Create and preview'."))
        self._pedir(T("Leyendo la imagen…", "Reading the image…"), lambda: _motor().proponer(p, cid, nombre or None), fin)

    def poner(self, f):
        """Ensena una ficha (leida de la imagen o abierta de un archivo)."""
        from PIL import ImageTk
        m = _motor()
        if f["personaje"] not in [i for i, _, _ in DONORS]:
            raise ValueError(T("Esta ficha usa un personaje que no está en la lista (%s).",
                               "This sheet uses a character that is not in the list (%s).") % f["personaje"])
        self.ficha, self.mod = f, None
        self.bponer.state(["disabled"])
        self.nombre.set(f["nombre"])
        self.pers.current(donor_index(f["personaje"], False))
        self._trajes(f.get("base", "auto"))
        nv = f.get("nuevo")
        self.es_nuevo.set(nv is not None)
        self._nuevo()
        self.golpes.current(donor_index((nv or {}).get("golpes", -1), True))
        pelo = (nv or {}).get("pelo")
        self.pelo.current(next((donor_index(i, True) for i, _, _ in DONORS if pelo is not None and pelo in m.trajes(i)), 0))
        self._detalles(f.get("detalles", []), f.get("piezas", []))
        self.lienzo.delete("all")
        self.im = None
        if f.get("imagen") and os.path.isfile(f["imagen"]):
            self.im = m.abrir(f["imagen"])
            self.escala = min(360 / self.im.width, self.ALTO / self.im.height)
            t = self.im.resize((max(1, round(self.im.width * self.escala)), max(1, round(self.im.height * self.escala))))
            self.foto = ImageTk.PhotoImage(t)
            self.lienzo.create_image(0, 0, image=self.foto, anchor="nw")
        self._zonas()

    def _zonas(self):
        m = _motor()
        for w in self.zf.winfo_children():
            w.destroy()
        self.lienzo.delete("punto")
        zs = (self.ficha or {}).get("zonas", {})
        self.sel_var = tk.StringVar(value=self.sel)
        for r, (z, txt) in enumerate(m.ZONAS.items()):
            q = zs.get(z) or {"color": None}
            col = q["color"]
            duda = col is not None and q.get("seguro", 1) < 0.5
            tk.Radiobutton(self.zf, text=T(*txt) + (" ?" if duda else ""), variable=self.sel_var, value=z, bg=C["card"],
                           fg=C["warn"] if duda else C["text"], selectcolor=C["frame"], activebackground=C["card"],
                           activeforeground=C["text"], font=F["body"], anchor="w",
                           command=lambda z=z: setattr(self, "sel", z)).grid(row=r, column=0, sticky="w")
            tk.Label(self.zf, bg="#f0c896" if col == "piel" else col or C["card"], width=5, relief="solid", bd=1,
                     text="" if col else "–", fg=C["dim"]).grid(row=r, column=1, padx=8, pady=2)
            ttk.Button(self.zf, text=T("Otro…", "Other…"), style="Small.TButton",
                       command=lambda z=z: self.otro(z)).grid(row=r, column=2, padx=(0, 4))
            ttk.Button(self.zf, text=T("Piel", "Skin"), style="Small.TButton",
                       command=lambda z=z: self.color(z, "piel")).grid(row=r, column=3, padx=(0, 4))
            ttk.Button(self.zf, text=T("No tocar", "Leave as is"), style="Small.TButton",
                       command=lambda z=z: self.color(z, None)).grid(row=r, column=4)
            if self.im is not None and q.get("punto") and col:
                x, y = (v * self.escala for v in q["punto"])
                self.lienzo.create_oval(x - 5, y - 5, x + 5, y + 5, outline="white", width=2, tags="punto",
                                        fill="#f0c896" if col == "piel" else col)
                self.lienzo.create_text(x + 9, y, text=T(*txt), anchor="w", fill="white", font=F["small"], tags="punto")
        _con_ayuda(self)

    def color(self, z, col, punto=None):
        if self.ficha is None:
            self._estado("warn", T("Primero elige una imagen o abre una ficha.", "First choose an image or open a sheet."))
            return
        q = dict(self.ficha["zonas"].get(z, {}), color=col, seguro=1.0)
        if punto:
            q["punto"] = punto
        self.ficha["zonas"][z] = q
        self._zonas()

    def otro(self, z):
        from tkinter import colorchooser
        c = colorchooser.askcolor(parent=self)[1]
        if c:
            self.color(z, c)

    def clic(self, e):
        if self.im is None:
            self._estado("warn", T("Primero elige una imagen.", "Choose an image first."))
            return
        x, y = int(e.x / self.escala), int(e.y / self.escala)
        if not (0 <= x < self.im.width and 0 <= y < self.im.height):
            return
        try:
            self.color(self.sel, _motor().color_en(self.im, x, y), [x, y])
        except ValueError as ex:
            self._error(ex)

    # ---- detalles
    def _detalles(self, det, pie):
        fila = lambda xs: "[\n" + ",\n".join("  " + json.dumps(x, ensure_ascii=False) for x in xs) + "\n]" if xs else "[]"  # noqa: E731
        self.texto.delete("1.0", "end")
        self.texto.insert("1.0", '{"detalles": %s,\n"piezas": %s}' % (fila(det), fila(pie)))

    def _leer_detalles(self):
        try:
            d = json.loads(self.texto.get("1.0", "end"))
            if not isinstance(d, dict) or not all(isinstance(d.get(k, []), list) for k in ("detalles", "piezas")):
                raise ValueError("{}")
        except json.JSONDecodeError as ex:
            raise ValueError(T("Los detalles tienen un error en la línea %d: revisa comas y comillas.",
                               "The details have an error on line %d: check commas and quotes.") % ex.lineno) from ex
        except ValueError as ex:
            raise ValueError(T("Los detalles deben tener las listas \"detalles\" y \"piezas\".",
                               "The details must hold the lists \"detalles\" and \"piezas\".")) from ex
        return d.get("detalles", []), d.get("piezas", [])

    def anadir(self):
        try:
            det, pie = self._leer_detalles()
        except ValueError as ex:
            self._error(ex)
            return
        col = ((self.ficha or {}).get("zonas", {}).get(self.sel) or {}).get("color") or "#ffffff"
        self._detalles(det + [_plantillas(col)[self.plantilla.current()][1]], pie)

    def anadir_pieza(self):
        try:
            det, pie = self._leer_detalles()
        except ValueError as ex:
            self._error(ex)
            return
        self._detalles(det, pie + [dict(o) for o in _motor().PIEZAS[self.pieza.current()][2]])

    # ---- ficha
    def recoger_ficha(self):
        if self.ficha is None:
            raise ValueError(T("Primero elige una imagen o abre una ficha.", "First choose an image or open a sheet."))
        det, pie = self._leer_detalles()
        f = dict(self.ficha, nombre=self.nombre.get().strip(), personaje=donor_from_index(self.pers.current(), False),
                 base="auto" if self.base.current() <= 0 else self.base.current() - 1, detalles=det, piezas=pie)
        previo = f.pop("nuevo", None) or {}
        if self.es_nuevo.get():
            nv = {}
            p, gl = donor_from_index(self.pelo.current(), True), donor_from_index(self.golpes.current(), True)
            if p >= 0:                    # el modelo exacto de la ficha si es de ese mismo personaje
                suyos = _motor().trajes(p)
                nv["pelo"] = previo["pelo"] if previo.get("pelo") in suyos else suyos[0]
            if gl >= 0:
                nv["golpes"] = gl
            f["nuevo"] = nv
        _motor().validar(f)
        return f

    def abrir_ficha(self):
        p = filedialog.askopenfilename(filetypes=[(T("Ficha", "Sheet"), "*.json")])
        if not p:
            return
        try:
            with open(p, encoding="utf-8-sig") as h:
                f = json.load(h)
            im = f.get("imagen")
            if im and not os.path.isabs(im):
                f["imagen"] = os.path.join(os.path.dirname(p), im)
            _motor().validar(f)
            self.poner(f)
            self._estado("ok", T("Ficha abierta.", "Sheet opened."))
        except (OSError, ValueError, AttributeError) as ex:
            self._error(ex)

    def guardar_ficha(self):
        try:
            f = self.recoger_ficha()
            p = filedialog.asksaveasfilename(defaultextension=".json", initialfile="ficha.json",
                                             filetypes=[(T("Ficha", "Sheet"), "*.json")])
            if p:
                f["imagen"] = os.path.basename(f.get("imagen") or "")      # sin rutas del PC: se busca junto a la ficha
                with open(p, "w", encoding="utf-8") as h:
                    json.dump(f, h, ensure_ascii=False, indent=2)
                self._estado("ok", T("Guardada. Para compartirla, envía la imagen en la misma carpeta.",
                                     "Saved. To share it, send the image in the same folder."))
        except (OSError, ValueError) as ex:
            self._error(ex)

    # ---- crear
    def buscar_cuerpo(self):
        if self.ficha is None:
            self._estado("warn", T("Primero elige una imagen.", "Choose an image first."))
            return
        f, juego = dict(self.ficha), self._juego()
        ids = [i for i, _, _ in DONORS]

        def buscar():
            m = _motor()
            r = m.bases(m.abrir_juego(juego), f, ids)
            if not r:
                raise ValueError(T("Ningún cuerpo encaja.", "No body fits."))
            return r

        def fin(r):
            vistos = []
            for n, cid, t, _f in r:
                if cid not in [v[0] for v in vistos]:
                    vistos.append((cid, t, n))
            self.pers.current(donor_index(vistos[0][0], False))
            self._trajes(vistos[0][1])
            self._estado("ok", T("Los más parecidos: ", "Closest bodies: ") +
                         ", ".join("%s (%d)" % (donor_name(c), n) for c, _t, n in vistos[:4]))
        self._pedir(T("Comparando con todos los personajes… (medio minuto la primera vez)",
                      "Comparing with every character… (half a minute the first time)"), buscar, fin)

    def crear(self):
        try:
            f = self.recoger_ficha()
        except ValueError as ex:
            self._error(ex)
            return
        juego, en = self._juego(), nucleo.LANG == "en"
        salida = os.path.join(os.path.dirname(self.env.mods), "trajes_imagen", slug(f["nombre"]))
        self.mod = None
        self.bponer.state(["disabled"])

        def fin(r):
            from PIL import Image, ImageTk
            self.mod = r["mod"]
            self.explica.configure(text=r["explica"][en])
            self.bponer.state(["!disabled"])
            im = Image.open(r["vista"])
            im.thumbnail((max(600, self.winfo_width() - 80), 900))
            self.vista_foto = ImageTk.PhotoImage(im)
            self.vista.configure(image=self.vista_foto)
            z = {k: v for k, v in r["notas"].items() if v is not None}
            flojas = [T(*_motor().ZONAS[k]) for k, v in z.items() if v < 80]
            self._estado("ok" if not flojas else "warn", T("Parecido de color: %d/100.", "Colour match: %d/100.") % r["media"] + (
                " " + T("Revisa: ", "Check: ") + ", ".join(flojas) if flojas else ""))
        self._pedir(T("Creando… (unos segundos)", "Creating… (a few seconds)"),
                    lambda: _motor().crear(f, salida, juego, en=en), fin)

    def instalar(self):
        if not self.mod or not os.path.isdir(self.mod):
            return
        n = os.path.basename(self.mod)
        dst = os.path.join(self.env.mods, n)
        try:
            if os.path.exists(dst):
                if not self.app.ask(T("Ya tienes %s: la versión anterior se guardará en las copias de seguridad. ¿Seguir?",
                                      "You already have %s: the previous version goes to the backups. Continue?") % n):
                    return
                os.makedirs(self.env.backups, exist_ok=True)
                shutil.move(dst, os.path.join(self.env.backups, "%s_%s" % (n, time.strftime("%Y%m%d-%H%M%S"))))
            shutil.copytree(self.mod, dst)
            self._estado("ok", T("Añadido en mods\\%s. Entra en el juego al pulsar JUGAR.",
                                 "Added in mods\\%s. It goes into the game when you press PLAY.") % n)
        except OSError as ex:
            self._error(ex)
