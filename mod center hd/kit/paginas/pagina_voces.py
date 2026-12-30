# -*- coding: utf-8 -*-
"""«Voces» (K2, 25/12): las 50 situaciones de un personaje propio. Se oye la original del personaje de partida (con la
copia de Budokai 3 de PS2 del jugador), se asigna un .wav propio (<mod>/voces/NN_*.wav + voces = "wav:voces"), se
igualan los volumenes y se avisa de lo que falta. Todo con copia antes de tocar."""
from __future__ import annotations

import math
import os
import re
import shutil
import tempfile

from kit import nucleo
from kit.nucleo import (C, F, Page, T, Tooltip, backup_file, cmd_roster_build, filedialog, label, open_path, read_toml, tk,
                        toml_set_keys, ttk)

SITUACIONES = 50
# Solo los nombres comprobados (sb_voces.SITUACIONES); el resto se reconoce escuchando la original.
NOMBRES = {0: ("Derrota", "Defeat"), 24: ("Derrota", "Defeat")}
NOMBRES.update({i: ("Entrada al combate", "Battle intro") for i in (20, 21, 25, 26, 30)})
NOMBRES.update({i: ("Victoria", "Victory") for i in (22, 23, 27, 28, 29, 31)})
RMS_DEFECTO = 6500.0     # ponytail: volumen de referencia si no se pueden leer las originales


def propias(carpeta):
    """{situacion: ruta} de los NN*.wav de <mod>/voces (la misma regla que voces.wav_block)."""
    d, out = os.path.join(carpeta, "voces"), {}
    for f in sorted(os.listdir(d)) if os.path.isdir(d) else []:
        m = re.match(r"(\d+)", f)
        if m and f.lower().endswith(".wav") and int(m.group(1)) < SITUACIONES:
            out[int(m.group(1))] = os.path.join(d, f)
    return out


def quitar(carpeta, n, env):
    p = propias(carpeta).get(n)
    while p:                             # puede haber varios NN_*.wav de la misma situacion
        backup_file(p, env)
        os.remove(p)
        p = propias(carpeta).get(n)


def asignar(carpeta, n, origen, env):
    """Copia `origen` como voces/NN_<nombre>.wav y deja voces = "wav:voces" en personaje.toml (con copia)."""
    import voces  # noqa: PLC0415
    voces.leer_wav(origen)               # si no es un WAV legible, falla antes de tocar nada
    nombre = re.sub(r"^\d+[_ -]*", "", os.path.splitext(os.path.basename(origen))[0]) or "frase"
    tmp = os.path.join(tempfile.gettempdir(), "dbz3kit_voz.wav")
    shutil.copyfile(origen, tmp)         # por si el origen es el que se va a quitar
    quitar(carpeta, n, env)
    os.makedirs(os.path.join(carpeta, "voces"), exist_ok=True)
    shutil.copyfile(tmp, os.path.join(carpeta, "voces", "%02d_%s.wav" % (n, nombre)))
    activar(carpeta, env)


def igualar(carpeta, env, objetivo=RMS_DEFECTO):
    """Deja cada frase propia al mismo volumen (RMS), sin recortar picos. Devuelve cuantas cambio."""
    import numpy as np  # noqa: PLC0415
    import sb_voces  # noqa: PLC0415
    import voces  # noqa: PLC0415
    hechas = 0
    for p in propias(carpeta).values():
        x = voces.leer_wav(p).astype(np.float64)
        rms = float(np.sqrt((x * x).mean())) if x.size else 0.0
        if rms < 1:
            continue
        g = min(objetivo / rms, 32000.0 / float(np.abs(x).max()))
        if abs(g - 1) < 0.05:
            continue
        backup_file(p, env)
        sb_voces.write_wav(p, np.round(x * g).astype(np.int16), sb_voces.ADX_RATE)
        hechas += 1
    return hechas


def medir(x, rate):
    """(x sin silencios en los extremos, duracion, volumen RMS, arranque en segundos)."""
    import numpy as np  # noqa: PLC0415
    a = np.abs(x.astype(np.int32))
    if not a.size or not a.max():
        return x, 0.0, 0.0, 0.0
    k = np.nonzero(a > 0.02 * a.max())[0]
    x = x[max(0, k[0] - rate // 100):k[-1] + rate // 100 + 1]
    ataque = float(np.argmax(np.abs(x.astype(np.int32)) > 0.3 * a.max())) / rate
    return x, len(x) / rate, float(np.sqrt((x.astype(np.float64) ** 2).mean())), ataque


def repartir(carpeta, clips, originales, env):
    """Cada situacion de `originales` {n: (pcm, frecuencia)} recibe el clip que mas se le parece en duracion,
    volumen y arranque (regla V6, validada contra pares B3/Heroes), sin repetir de mas. Devuelve cuantas puso."""
    import numpy as np  # noqa: PLC0415
    import sb_voces  # noqa: PLC0415
    import voces  # noqa: PLC0415
    mios = []
    for p in clips:
        try:
            mios.append((p,) + medir(voces.leer_wav(p), sb_voces.ADX_RATE))
        except Exception:  # noqa: BLE001  un archivo ilegible no estropea el resto
            continue
    mios = [c for c in mios if c[2] > 0]
    if not mios or not originales:
        return 0
    usos, ultimo, plan = [0] * len(mios), -1, []
    for n in sorted(originales):
        _x, d, r, a = medir(*originales[n])
        def coste(k):
            _p, _y, cd, cr, ca = mios[k]
            return (abs(math.log((cd + 0.05) / (d + 0.05))) + 0.6 * abs(math.log((cr + 1) / (r + 1)))
                    + 0.25 * abs(ca - a) / 0.05 + 0.6 * usos[k] + (1.5 if k == ultimo else 0))
        ultimo = min(range(len(mios)), key=coste)
        usos[ultimo] += 1
        plan.append((n, ultimo, r))
    os.makedirs(os.path.join(carpeta, "voces"), exist_ok=True)
    for n, k, r in plan:                 # los clips ya estan en memoria: quitar no puede perder el origen
        p, y, _d, cr, _a = mios[k]
        g = min(2.0, max(0.5, r / cr), 32000.0 / float(np.abs(y.astype(np.int32)).max()))
        quitar(carpeta, n, env)
        nombre = re.sub(r"^\d+[_ -]*", "", os.path.splitext(os.path.basename(p))[0]) or "frase"
        sb_voces.write_wav(os.path.join(carpeta, "voces", "%02d_%s.wav" % (n, nombre)),
                           np.round(y * g).astype(np.int16), sb_voces.ADX_RATE)
    activar(carpeta, env)
    return len(plan)


def activar(carpeta, env):
    toml = os.path.join(carpeta, "personaje.toml")
    if read_toml(toml).get("personaje", {}).get("voces") != "wav:voces":
        backup_file(toml, env)
        toml_set_keys(toml, "personaje", {"voces": '"wav:voces"'})


class VocesPage(Page):
    key = "voices"

    def build(self):
        self.ingles = nucleo.LANG == "en"
        self.mods, self.originales = {}, {}
        self.header(T("Voces", "Voices"),
                    T("Las frases de combate de tus personajes: escucha la original, pon la tuya e iguala el volumen.",
                      "Your characters' battle lines: hear the original, add yours and even out the volume."))
        arriba = tk.Frame(self, bg=C["bg"])
        arriba.pack(fill="x", padx=22)
        label(arriba, T("Personaje:", "Character:")).pack(side="left")
        self.cb = ttk.Combobox(arriba, state="readonly", width=44)
        self.cb.pack(side="left", padx=8)
        self.cb.bind("<<ComboboxSelected>>", lambda _e: self.pintar())
        b = ttk.Button(arriba, text=T("Abrir su carpeta", "Open its folder"), style="Small.TButton", command=self.abrir)
        Tooltip(b, T("La carpeta del mod; tus frases están en «voces».", "The mod's folder; your lines are in “voces”."))
        b.pack(side="left")
        self.aviso = label(self, "", fg=C["warn"], wrap=900)
        self.aviso.pack(fill="x", padx=22, pady=(6, 4))
        pie = tk.Frame(self, bg=C["bg"])
        pie.pack(side="bottom", fill="x", padx=22, pady=(4, 12))
        fila = tk.Frame(pie, bg=C["bg"])
        fila.pack(fill="x")
        for es, en, cmd, ayuda_es, ayuda_en in (
                ("Oír la original", "Play the original", self.oir_original,
                 "Suena la frase del personaje de partida.", "Plays the base character's line."),
                ("Oír la mía", "Play mine", self.oir_mia, "Suena tu .wav.", "Plays your .wav."),
                ("Poner mi .wav…", "Use my .wav…", self.poner,
                 "Copia tu archivo en la situación elegida.", "Copies your file into the selected situation."),
                ("Repartir carpeta…", "Share out a folder…", self.de_carpeta,
                 "Reparte los .wav de una carpeta entre las frases, por parecido con las originales.",
                 "Shares a folder of .wav files among the lines, by likeness to the originals."),
                ("Quitar la mía", "Remove mine", self.borrar,
                 "Quita tu .wav de esa situación (queda copia).", "Removes your .wav there (backup kept)."),
                ("Igualar volumen", "Even out volume", self.nivelar,
                 "Deja todas tus frases igual de altas (con copia).", "Makes all your lines equally loud (backed up)."),
                ("Montar en el juego", "Build into the game", self.montar,
                 "Prepara tus personajes para que el juego use los cambios.", "Builds your characters with the changes."),
                ("Probar", "Test", lambda: self.app.goto("obra_probar"),
                 "Abre la prueba en el juego.", "Opens the in-game test.")):
            b = ttk.Button(fila, text=T(es, en), command=cmd, **({"style": "Accent.TButton"} if cmd == self.poner else {}))
            Tooltip(b, T(ayuda_es, ayuda_en))
            b.pack(side="left", padx=(0, 6))
        self.estado = self.status_label(pie)
        self.estado.pack(fill="x", pady=(6, 0))
        marco = tk.Frame(self, bg=C["bg"])
        marco.pack(fill="both", expand=True, padx=22, pady=4)
        self.tabla = ttk.Treeview(marco, columns=("n", "s", "q"), show="headings", selectmode="browse")
        for col, es, en, ancho in (("n", "N.º", "No.", 50), ("s", "Situación", "Situation", 240),
                                   ("q", "Qué suena", "What plays", 420)):
            self.tabla.heading(col, text=T(es, en))
            self.tabla.column(col, width=ancho, stretch=col == "q", anchor="w")
        barra = ttk.Scrollbar(marco, orient="vertical", command=self.tabla.yview)
        self.tabla.configure(yscrollcommand=barra.set)
        barra.pack(side="right", fill="y")
        self.tabla.pack(side="left", fill="both", expand=True)

    def on_show(self):
        base, self.mods = self.env.mods, {}
        for d in sorted(os.listdir(base)) if os.path.isdir(base) else []:
            t = os.path.join(base, d, "personaje.toml")
            if os.path.isfile(t):
                p = read_toml(t).get("personaje", {})
                self.mods["%s  (%s)" % (p.get("nombre", d), d)] = os.path.join(base, d)
        self.cb.configure(values=list(self.mods))
        if self.cb.get() not in self.mods:
            self.cb.set(next(iter(self.mods), ""))
        self.pintar()

    # ---------------------------------------------------------------- datos
    @property
    def carpeta(self):
        return self.mods.get(self.cb.get())

    def _personaje(self):
        return read_toml(os.path.join(self.carpeta, "personaje.toml")).get("personaje", {})

    def _bloque(self):
        """Indices ADX de las 50 frases del personaje de partida, o None sin la copia de B3 de PS2."""
        try:
            import voces  # noqa: PLC0415
            donante = int(self._personaje().get("donante"))
            if donante not in self.originales:
                self.originales[donante] = voces.b3_block(donante)
            return self.originales[donante]
        except Exception:  # noqa: BLE001
            return None

    def pintar(self):
        sel = self.tabla.selection()
        self.tabla.delete(*self.tabla.get_children())
        if not self.carpeta:
            self.aviso.configure(text=T("Todavía no hay personajes nuevos en tus mods. Crea o importa uno primero.",
                                        "There are no new characters in your mods yet. Create or import one first."))
            return
        mias, bloque = propias(self.carpeta), self._bloque()
        voces = self._personaje().get("voces", "donante")
        usa_wav = voces == "wav:voces"
        for n in range(SITUACIONES):
            es, en = NOMBRES.get(n, ("Otra (escúchala)", "Other (listen to it)"))
            if n in mias:
                que = T("La tuya: ", "Yours: ") + os.path.basename(mias[n])
            elif bloque and bloque[n] >= 0:
                que = T("La del personaje de partida", "The base character's line")
            elif usa_wav:
                que = T("Nada (muda)", "Nothing (silent)")
            else:
                que = "—"
            self.tabla.insert("", "end", iid=str(n), values=(n, T(es, en), que))
        if sel:
            self.tabla.selection_set(sel)
        avisos = []
        if mias and not usa_wav:
            avisos.append(T("Hay .wav tuyos pero el personaje usa otras voces (%s): no sonarán. Vuelve a poner uno para "
                            "activarlos.", "You have .wav files but the character uses other voices (%s): they will "
                            "not play. Add one again to enable them.") % voces)
        if bloque is None:
            avisos.append(T("Sin tu Budokai 3 de PS2 (ELEGIR ISO) no se oyen las originales, y en un personaje con "
                            "voces propias las situaciones sin .wav quedan mudas.",
                            "Without your PS2 Budokai 3 (choose ISO) the originals cannot be played and, with your "
                            "own voices, situations without a .wav stay silent."))
        del_otro = [n for n in NOMBRES if n not in mias and bloque and bloque[n] >= 0]
        if mias and del_otro:
            avisos.append(T("%d frases de entrada, victoria o derrota siguen con la voz del personaje de partida.",
                            "%d intro, victory or defeat lines still use the base character's voice.") % len(del_otro))
        self.aviso.configure(text="\n".join(avisos))

    def _elegida(self):
        if not self.carpeta:
            self.set_status(self.estado, "warn", T("Elige antes un personaje.", "Pick a character first."))
        elif not self.tabla.selection():
            self.set_status(self.estado, "warn", T("Elige una situación de la lista.", "Pick a situation in the list."))
        else:
            return int(self.tabla.selection()[0])
        return None

    # ---------------------------------------------------------------- botones
    def _sonar(self, ruta):
        import winsound  # noqa: PLC0415
        winsound.PlaySound(ruta, winsound.SND_FILENAME | winsound.SND_ASYNC)

    def oir_mia(self):
        n = self._elegida()
        if n is None:
            return
        p = propias(self.carpeta).get(n)
        if p:
            self._sonar(p)
        else:
            self.set_status(self.estado, "warn", T("En esa situación no has puesto ninguna.", "You added none there."))

    def _originales(self, cuales):
        """{situacion: (pcm, frecuencia)} de las frases del personaje de partida que existen."""
        import gritos  # noqa: PLC0415
        import voces  # noqa: PLC0415
        bloque = self._bloque()
        afs = os.path.join(self.env.us, voces.VOICE_AFS[0])
        indice = voces.afs_index(afs)
        return {n: gritos.adx_decode(voces.afs_read(afs, indice, bloque[n])) for n in cuales if bloque[n] >= 0}

    def de_carpeta(self):
        if not self.carpeta:
            self.set_status(self.estado, "warn", T("Elige antes un personaje.", "Pick a character first."))
            return
        try:
            originales = self._originales(range(SITUACIONES))
        except Exception:  # noqa: BLE001
            originales = {}
        if not originales:
            self.set_status(self.estado, "warn", T("Para repartir hacen falta las originales: tu Budokai 3 de PS2 y "
                                                   "la carpeta del juego.", "Sharing out needs the originals: your "
                                                   "PS2 Budokai 3 and the game folder."))
            return
        d = filedialog.askdirectory(parent=self, mustexist=True)
        if not d or (propias(self.carpeta) and not self.app.ask(T(
                "Se sustituirán tus frases actuales (queda copia). ¿Seguir?",
                "Your current lines will be replaced (a backup is kept). Continue?"))):
            return
        clips = sorted(os.path.join(d, f) for f in os.listdir(d) if f.lower().endswith(".wav"))
        self.set_status(self.estado, "warn", T("Repartiendo…", "Sharing out…"))
        self.update_idletasks()
        try:
            n = repartir(self.carpeta, clips, originales, self.env)
        except Exception as e:  # noqa: BLE001
            self.set_status(self.estado, "err", str(e))
            return
        self.pintar()
        if n:
            self.set_status(self.estado, "ok", T("Repartidas %d frases con %d archivos. Escúchalas y pulsa «Montar en "
                                                 "el juego».", "%d lines filled from %d files. Listen and press "
                                                 "“Build into the game”.") % (n, len(clips)))
        else:
            self.set_status(self.estado, "warn", T("En esa carpeta no hay .wav que se puedan leer.",
                                                   "There are no readable .wav files in that folder."))

    def oir_original(self):
        n = self._elegida()
        if n is None:
            return
        try:
            import sb_voces  # noqa: PLC0415
            x, rate = self._originales([n])[n]
            tmp = os.path.join(tempfile.gettempdir(), "dbz3kit_original.wav")
            sb_voces.write_wav(tmp, x, rate)
            self._sonar(tmp)
        except Exception:  # noqa: BLE001  sin copia de PS2, sin datos o sin frase ahi
            self.set_status(self.estado, "warn", T("No hay original que oír ahí (hace falta tu Budokai 3 de PS2 y la "
                                                   "carpeta del juego).", "No original to play there (needs your PS2 "
                                                   "Budokai 3 and the game folder)."))

    def poner(self):
        n = self._elegida()
        if n is None:
            return
        p = filedialog.askopenfilename(parent=self, filetypes=[("WAV", "*.wav")])
        if not p:
            return
        antes = self._personaje().get("voces", "donante")
        if antes not in ("wav:voces", "donante") and not self.app.ask(
                T("Este personaje usa las voces «%s». Se cambiarán por tus .wav. ¿Seguir?",
                  "This character uses the voices “%s”. They will be replaced by your .wav files. Continue?") % antes):
            return
        try:
            asignar(self.carpeta, n, p, self.env)
        except Exception as e:  # noqa: BLE001
            self.set_status(self.estado, "err", T("No se pudo usar ese archivo: %s", "Could not use that file: %s") % e)
            return
        self.pintar()
        self.set_status(self.estado, "ok", T("Puesta. Pulsa «Montar en el juego» para oírla en combate.",
                                             "Added. Press “Build into the game” to hear it in a fight."))

    def borrar(self):
        n = self._elegida()
        if n is None:
            return
        quitar(self.carpeta, n, self.env)
        self.pintar()
        self.set_status(self.estado, "ok", T("Quitada (queda copia).", "Removed (a backup is kept)."))

    def nivelar(self):
        if not self.carpeta or not propias(self.carpeta):
            self.set_status(self.estado, "warn", T("Aún no has puesto ningún .wav.", "You have not added any .wav."))
            return
        try:
            n = igualar(self.carpeta, self.env)
        except Exception as e:  # noqa: BLE001
            self.set_status(self.estado, "err", str(e))
            return
        self.set_status(self.estado, "ok", T("Volumen igualado en %d archivos (con copia).",
                                             "Volume evened out in %d files (backed up).") % n)

    def montar(self):
        self.run(cmd_roster_build(self.env), T("Montando personajes", "Building characters"), status=self.estado,
                 ok_text=T("Montado. Pulsa «Probar».", "Built. Press “Test”."))

    def abrir(self):
        if self.carpeta:
            open_path(self.carpeta)


__all__ = ["VocesPage"]
