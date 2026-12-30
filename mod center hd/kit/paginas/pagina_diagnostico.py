# -*- coding: utf-8 -*-
"""Diagnostico: lee el log del juego y lo explica.

Sacado tal cual de modkit_gui.py (KIT-05). Los nombres comunes (C, F, T, Page, widgets, cmd_*...) vienen de
kit/nucleo.py; el idioma vivo es nucleo.LANG y el modulo del Kit (el `g` de las piezas de kit/) es nucleo.G."""
from __future__ import annotations

from kit import nucleo, validar
from kit.nucleo import *  # noqa: F401,F403


def _mod_con_definitiva(mods_dir):
    """Primer mod con moveset/heroes.sdb o moveset/xml_camara.bin (para cine_gramatica)."""
    try:
        for n in sorted(os.listdir(mods_dir), key=str.lower):
            d = os.path.join(mods_dir, n)
            mv = os.path.join(d, "moveset")
            if os.path.isdir(d) and (os.path.isfile(os.path.join(mv, "heroes.sdb")) or
                                     os.path.isfile(os.path.join(mv, "xml_camara.bin"))):
                return d
    except OSError:
        pass
    return ""


class DiagPage(Page):
    """Lee el log del juego y explica en sencillo que pasa (diagnostico.py), y revisa que el mod de
    personajes nuevos tenga todos los idiomas (en espanol/aleman/... el juego lee otros ficheros)."""
    key = "diag"

    def build(self):
        self.header(T("Diagnóstico", "Diagnostics"),
                    T("¿Va lento, se cierra o no salen los personajes? Analiza el registro del juego y te dice "
                      "qué pasa y qué hacer.",
                      "Slow, crashing or new characters missing? Analyse the game log and get what is wrong "
                      "and what to do."))
        sf, body = self.scroll_body()
        c = Card(body, T("Registro del juego", "Game log"),
                 T("El juego guarda uno por partida en la carpeta logs (dbz3_XXX.log). También vale el log "
                   "que te pase otro jugador.",
                   "The game writes one per session in the logs folder (dbz3_XXX.log). A log from another "
                   "player works too."), accent=True)
        c.pack(fill="x", pady=(12, 12))
        row = tk.Frame(c.body, bg=C["card"])
        row.pack(fill="x")
        ttk.Button(row, text=T("Analizar mi último registro", "Analyse my latest log"), style="Accent.TButton",
                   command=self.latest).pack(side="left")
        ttk.Button(row, text=T("Abrir otro registro…", "Open another log…"), style="Small.TButton",
                   command=self.pick).pack(side="left", padx=8)
        ttk.Button(row, text=T("Copiar informe", "Copy report"), style="Small.TButton",
                   command=self.copy).pack(side="left")
        self.src = label(c.body, "", fg=C["dim"], bg=C["card"], font=F["small"])
        self.src.pack(fill="x", pady=(8, 0))
        self.out = tk.Frame(body, bg=C["bg"])
        self.out.pack(fill="x")
        self.report = ""
        m = Card(body, T("Mod de personajes nuevos", "New characters mod"),
                 T("Comprueba que esté montado para todos los idiomas del juego.",
                   "Checks it is built for every game language."))
        m.pack(fill="x", pady=(12, 12))
        self.mods_lbl = label(m.body, "", bg=C["card"], wrap=820)
        self.mods_lbl.pack(fill="x")
        self.val_report = ""
        self._build_validadores(body)

    # ------------------------------------------------------------ validadores del proyecto
    def _val_boton(self, parent, text, cmd, tip, style="Small.TButton"):
        b = ttk.Button(parent, text=text, command=cmd, style=style)
        Tooltip(b, tip)
        return b

    def _val_fila(self, parent, n, titulo, desc, boton, tip):
        """Fila de validador: cabecera, controles y caja de resultados propia."""
        row = tk.Frame(parent, bg=C["card"])
        row.pack(fill="x", pady=(8, 0))
        head = tk.Frame(row, bg=C["card"])
        head.pack(fill="x")
        label(head, "%d. %s" % (n, titulo), font=F["bold"], bg=C["card"]).pack(side="left")
        result = tk.Frame(row, bg=C["frame"], highlightthickness=1, highlightbackground=C["line"])
        result.pack(side="bottom", fill="x", pady=(3, 0))
        label(result, "  " + desc, fg=C["dim"], font=F["small"], bg=C["frame"], wrap=820).pack(fill="x", pady=(4, 0))
        return row, head, result

    def _val_pintar(self, frame, filas, trabajando=False):
        """Pinta filas (nivel, mensaje, detalle) en la caja de resultados de un validador."""
        if not self.alive:
            return
        try:
            for w in frame.winfo_children():
                w.destroy()
        except tk.TclError:
            return
        if trabajando:
            label(frame, "  " + T("Trabajando… (el detalle sale en el registro)",
                                  "Working… (details in the log)"), fg=C["dim"], font=F["small"],
                  bg=C["frame"]).pack(fill="x", pady=4)
            return
        if not filas:
            label(frame, "  " + T("Sin resultados.", "No results."), fg=C["dim"], font=F["small"],
                  bg=C["frame"]).pack(fill="x", pady=4)
            return
        color = {"ok": C["ok"], "aviso": C["warn"], "error": C["err"]}
        marca = {"ok": "✔", "aviso": "⚠", "error": "✖"}
        for nivel, msg, det in filas:
            lf = tk.Frame(frame, bg=C["frame"])
            lf.pack(fill="x", padx=8, pady=2)
            tk.Label(lf, text=marca.get(nivel, "·"), bg=C["frame"], fg=color.get(nivel, C["dim"]),
                     font=F["bold_sm"], width=2).pack(side="left", anchor="n")
            label(lf, str(msg), fg=color.get(nivel, C["text"]), bg=C["frame"], wrap=760).pack(side="left", fill="x",
                                                                                               expand=True)
            if det:
                label(frame, "     " + str(det), fg=C["dim"], font=F["small"], bg=C["frame"], wrap=800).pack(
                    fill="x", padx=8)
            self.val_report += "%s %s%s\n" % (marca.get(nivel, "·"), msg, ("   [%s]" % det) if det else "")

    def _val_lanzar(self, id_, cmd, titulo, frame, fuentes_clave=None):
        if not cmd:
            self._val_pintar(frame, [("aviso", T("No está disponible %s en este Kit.", "%s is not available in this "
                                                 "Kit.") % id_, "")])
            return
        self._val_pintar(frame, [], trabajando=True)

        def done(job):
            if not self.alive:
                return
            filas = validar.parsear_salida_validador(id_, job.text, job.rc, nucleo.LANG == "en")
            self._val_pintar(frame, filas)
            if fuentes_clave:
                self.app.log_text("[%s]\n" % fuentes_clave, "dim")
        self.run(cmd, titulo, done, quiet=True)

    def _build_validadores(self, body):
        comp = validar.detectar_componentes()
        c = Card(body, T("Validadores del proyecto", "Project validators"),
                 T("Comprueban sin abrir el juego los mods, el roster, la música, las campañas Another Road, las "
                   "definitivas y los bins convertidos. Los resultados salen aquí ordenados; el detalle completo va "
                   "al registro.", "They check mods, roster, music, Another Road campaigns, ultimates and converted "
                   "bins without opening the game. Results appear here sorted; full detail goes to the log."))
        c.pack(fill="x", pady=(12, 12))
        top = tk.Frame(c.body, bg=C["card"])
        top.pack(fill="x")
        self.val_global = self.status_label(c.body)
        self.val_global.configure(bg=C["card"])
        self.val_global.pack(fill="x", pady=(6, 0))
        todo_frame = tk.Frame(c.body, bg=C["card"])
        todo_frame.pack(fill="x", pady=(0, 2))
        self.val_todo_out = tk.Frame(c.body, bg=C["frame"], highlightthickness=1, highlightbackground=C["line"])
        self.val_todo_out.pack(fill="x", pady=(4, 0))
        self.val_report = ""

        def validar_todo():
            script = os.path.abspath(validar.__file__)
            args = ["--proyecto", "--mods", self.env.mods, "--json"] + (self.env.us_args() if self.env.us else [])
            cmd = [self.env.python, script] + args
            self._val_pintar(self.val_todo_out, [], trabajando=True)

            def done(job):
                if not self.alive:
                    return
                datos = validar._ultimo_json(job.text)
                filas = []
                if isinstance(datos, list):
                    for d in datos:
                        if isinstance(d, dict):
                            filas.append((d.get("nivel", "aviso"), "[%s] %s" % (d.get("fuente", ""),
                                                                                d.get("mensaje", "")),
                                          d.get("detalle", "")))
                else:
                    filas = validar.parsear_salida_validador("proyecto", job.text, job.rc, nucleo.LANG == "en")
                errores = sum(1 for x in filas if x[0] == "error")
                self._val_pintar(self.val_todo_out, filas)
                self.set_status(self.val_global, "err" if errores else "ok", T(
                    "Validación consolidada: %d error(es), %d fila(s).", "Consolidated validation: %d error(s), %d "
                    "row(s).") % (errores, len(filas)))
            self.run(cmd, T("Validación consolidada", "Consolidated validation"), done, quiet=True)

        self._val_boton(todo_frame, T("Comprobar todo", "Check everything"), validar_todo,
                        T("Ejecuta roster, música, Another Road y las definitivas de los mods en segundo plano.",
                          "Runs roster, music, Another Road and the mods' ultimates in the background."),
                        "Accent.TButton").pack(side="left")
        hint(c.body, T("Cada validador también se puede lanzar por separado abajo.", "Each validator can also be run "
                       "separately below."), bg=C["card"]).pack(fill="x", pady=(4, 0))

        # 1. Roster
        row, head, res = self._val_fila(c.body, 1, T("Roster: colisiones y límites", "Roster: collisions and limits"),
                                        T("valida_roster.py: plazas, choques, límites y _roster montado.",
                                          "validar_roster.py: slots, clashes, limits and built _roster."),
                                        "Revisar", "")
        v_dir = tk.StringVar(value=self.env.mods)
        in_row = tk.Frame(row, bg=C["card"])
        in_row.pack(fill="x", pady=(2, 0))
        label(in_row, T("Carpeta mods", "Mods folder"), fg=C["dim"], bg=C["card"]).pack(side="left", padx=(0, 6))
        PathEntry(in_row, v_dir, "dir", width=44, bg=C["card"]).pack(side="left", fill="x", expand=True)

        def run_roster():
            try:
                cmd = validar.cmd_validador("validar_roster", python=self.env.python, mods=v_dir.get().strip())
            except ValueError as ex:
                self._val_pintar(res, [("aviso", str(ex), "")])
                return
            self._val_lanzar("validar_roster", cmd, T("Validar roster", "Validate roster"), res)
        b = self._val_boton(head, T("Revisar", "Check"), run_roster,
                            T("Comprueba plazas, colisiones y límites del roster sin abrir el juego.",
                              "Checks roster slots, clashes and limits without opening the game."))
        b.pack(side="right")
        if not comp.get("validar_roster"):
            b.state(["disabled"])

        # 2. Música
        row, head, res = self._val_fila(c.body, 2, T("Packs de música", "Music packs"),
                                        T("validar_musica.py: musica.afs (ADX) y pistas.txt.",
                                          "validar_musica.py: musica.afs (ADX) and pistas.txt."), "Revisar", "")
        vm_dir = tk.StringVar(value=self.env.mods)
        in_row = tk.Frame(row, bg=C["card"])
        in_row.pack(fill="x", pady=(2, 0))
        label(in_row, T("Carpeta mods o del mod", "Mods or mod folder"), fg=C["dim"], bg=C["card"]).pack(
            side="left", padx=(0, 6))
        PathEntry(in_row, vm_dir, "dir", width=44, bg=C["card"]).pack(side="left", fill="x", expand=True)

        def run_musica():
            try:
                cmd = validar.cmd_validador("validar_musica", python=self.env.python, rutas=[vm_dir.get().strip()])
            except ValueError as ex:
                self._val_pintar(res, [("aviso", str(ex), "")])
                return
            self._val_lanzar("validar_musica", cmd, T("Validar música", "Validate music"), res)
        b = self._val_boton(head, T("Revisar", "Check"), run_musica,
                            T("Revisa los packs de música propia (cabeceras ADX y nombres de pistas).",
                              "Checks custom music packs (ADX headers and track names)."))
        b.pack(side="right")
        if not comp.get("validar_musica"):
            b.state(["disabled"])

        # 3. Another Road
        row, head, res = self._val_fila(c.body, 3, T("Campañas Another Road", "Another Road campaigns"),
                                        T("another_road_lint.py: TOML, referencias, atlas y cortafuegos.",
                                          "another_road_lint.py: TOML, references, atlas and firewall."), "Revisar", "")

        def run_ar():
            cmd = validar.cmd_validador("another_road_lint", python=self.env.python)
            self._val_lanzar("another_road_lint", cmd, T("Validar Another Road", "Validate Another Road"), res)
        b = self._val_boton(head, T("Revisar", "Check"), run_ar,
                            T("Revisa el catálogo de campañas Another Road sin dependencias.",
                              "Checks the Another Road campaign catalogue with no dependencies."))
        b.pack(side="right")
        if not (comp.get("another_road_lint") and comp.get("another_road_dir")):
            b.state(["disabled"])

        # 4. Cine gramática
        row, head, res = self._val_fila(c.body, 4, T("Gramática de definitivas", "Ultimate grammar"),
                                        T("cine_gramatica.py: planos, A7, daños, focos y giros de un mod con "
                                          "moveset/heroes.sdb o xml_camara.bin.",
                                          "cine_gramatica.py: shots, A7, damage, focuses and turns of a mod with "
                                          "moveset/heroes.sdb or xml_camara.bin."), "Validar", "")
        vc_dir = tk.StringVar(value=_mod_con_definitiva(self.env.mods) or "")
        in_row = tk.Frame(row, bg=C["card"])
        in_row.pack(fill="x", pady=(2, 0))
        label(in_row, T("Carpeta del mod", "Mod folder"), fg=C["dim"], bg=C["card"]).pack(side="left", padx=(0, 6))
        PathEntry(in_row, vc_dir, "dir", width=44, bg=C["card"]).pack(side="left", fill="x", expand=True)

        def run_cine():
            try:
                cmd = validar.cmd_validador("cine_gramatica", python=self.env.python, mods_fuente=[vc_dir.get().strip()],
                                            mods=self.env.mods)
            except ValueError as ex:
                self._val_pintar(res, [("aviso", str(ex), "")])
                return
            self._val_lanzar("cine_gramatica", cmd, T("Validar gramática de definitivas", "Validate ultimate grammar"),
                             res)
        b = self._val_boton(head, T("Validar", "Validate"), run_cine,
                            T("Valida la escena multiparte de la definitiva (planos, cámara, movimientos y daños).",
                              "Validates the multi-part ultimate scene (shots, camera, moves and damage)."))
        b.pack(side="right")
        if not comp.get("cine_gramatica"):
            b.state(["disabled"])

        # 5. Calibrar postura
        row, head, res = self._val_fila(c.body, 5, T("Altura en guardia", "Guard height"),
                                        T("calibrar_postura.py: mide o aplica (copia nueva) la altura de la guardia "
                                          "contra Goku HD.", "calibrar_postura.py: measures or applies (new copy) the "
                                          "guard height against HD Goku."), "Ejecutar", "")
        vcal = tk.Frame(row, bg=C["card"])
        vcal.pack(fill="x", pady=(2, 0))
        vcal_acc = ttk.Combobox(vcal, values=["medir", "aplicar"], state="readonly", width=8)
        vcal_acc.current(0)
        vcal_acc.pack(side="left", padx=(0, 6))
        vcal_modelo, vcal_banco = tk.StringVar(), tk.StringVar()
        label(vcal, T("Modelo .bin", "Model .bin"), fg=C["dim"], bg=C["card"]).pack(side="left", padx=(0, 4))
        PathEntry(vcal, vcal_modelo, "file", [("Bin #AMB", "*.bin *.amb"), (T("Todos", "All"), "*.*")], width=26,
                  bg=C["card"]).pack(side="left")
        label(vcal, T("Banco anm/xml", "anm/xml bank"), fg=C["dim"], bg=C["card"]).pack(side="left", padx=(6, 4))
        PathEntry(vcal, vcal_banco, "file", [("Banco", "*.bin *.amb"), (T("Todos", "All"), "*.*")], width=26,
                  bg=C["card"]).pack(side="left")
        vcal2 = tk.Frame(row, bg=C["card"])
        vcal2.pack(fill="x", pady=(2, 0))
        vcal_id = tk.StringVar(value="")
        vcal_umbral = tk.StringVar(value="1.5")
        vcal_salida = tk.StringVar(value="")
        for txt, var, width in ((T("ID (opcional)", "ID (optional)"), vcal_id, 5),
                                ("umbral %", vcal_umbral, 5)):
            label(vcal2, txt, fg=C["dim"], bg=C["card"]).pack(side="left", padx=(0, 4))
            ttk.Entry(vcal2, textvariable=var, width=width).pack(side="left", padx=(0, 8))
        label(vcal2, T("Carpeta de salida (aplicar)", "Output folder (apply)"), fg=C["dim"], bg=C["card"]).pack(
            side="left", padx=(0, 4))
        PathEntry(vcal2, vcal_salida, "dir", width=30, bg=C["card"]).pack(side="left", fill="x", expand=True)

        def run_calibrar():
            try:
                kw = {"accion": vcal_acc.get() or "medir", "modelo": vcal_modelo.get().strip() or None,
                      "bancos": [vcal_banco.get().strip()] if vcal_banco.get().strip() else None,
                      "umbral": vcal_umbral.get().strip() or None, "us": self.env.us or None}
                if vcal_id.get().strip():
                    kw["id"] = int(vcal_id.get().strip())
                if kw["accion"] == "aplicar":
                    kw["salida"] = vcal_salida.get().strip() or None
                cmd = validar.cmd_validador("calibrar_postura", python=self.env.python, **kw)
            except (ValueError, TypeError) as ex:
                self._val_pintar(res, [("aviso", str(ex), "")])
                return
            self._val_lanzar("calibrar_postura", cmd, T("Calibrar altura en guardia", "Calibrate guard height"), res)
        b = self._val_boton(head, T("Ejecutar", "Run"), run_calibrar,
                            T("Mide la altura en guardia o aplica la corrección a una copia nueva de los bancos.",
                              "Measures the guard height or applies the fix to a new copy of the banks."))
        b.pack(side="right")
        if not comp.get("calibrar_postura"):
            b.state(["disabled"])

        # 6. xv2_verificar
        row, head, res = self._val_fila(c.body, 6, T("Bin de Xenoverse 2", "Xenoverse 2 bin"),
                                        T("xv2_verificar.py: draw_oracle + skin_slots + bind de un bin #AMB convertido.",
                                          "xv2_verificar.py: draw_oracle + skin_slots + bind of a converted #AMB bin."),
                                        "Verificar", "")
        vx_bin = tk.StringVar()
        in_row = tk.Frame(row, bg=C["card"])
        in_row.pack(fill="x", pady=(2, 0))
        label(in_row, "Bin .bin", fg=C["dim"], bg=C["card"]).pack(side="left", padx=(0, 6))
        PathEntry(in_row, vx_bin, "file", [("Bin #AMB", "*.bin *.amb"), (T("Todos", "All"), "*.*")], width=44,
                  bg=C["card"]).pack(side="left", fill="x", expand=True)

        def run_xv2ver():
            try:
                cmd = validar.cmd_validador("xv2_verificar", python=self.env.python, bin=vx_bin.get().strip() or None)
            except ValueError as ex:
                self._val_pintar(res, [("aviso", str(ex), "")])
                return
            self._val_lanzar("xv2_verificar", cmd, T("Verificar bin XV2", "Check XV2 bin"), res)
        b = self._val_boton(head, T("Verificar", "Check"), run_xv2ver,
                            T("Comprueba que el bin convertido tiene ventana, paleta y bind correctos.",
                              "Checks the converted bin has correct window, palette and bind."))
        b.pack(side="right")
        if not comp.get("xv2_verificar"):
            b.state(["disabled"])

    def on_show(self):
        roster = os.path.join(self.env.mods, "_roster", "us")
        if not os.path.isdir(roster):
            self.mods_lbl.configure(text=T("Aún no hay personajes nuevos montados (se montan al pulsar JUGAR).",
                                           "No new characters built yet (they are built when you press PLAY)."),
                                    fg=C["dim"])
            return
        need = ["data_usi.afs"] + ["data_%s.afs" % k for k in ("eng", "spn", "fra", "ger", "ita")]
        miss = [n for n in need if not os.path.exists(os.path.join(roster, n))]
        if miss:
            self.mods_lbl.configure(text=T("Faltan idiomas: %s. Con el juego en esos idiomas las casillas nuevas "
                                           "salen vacías. Pulsa «Reconstruir» en «Personajes nuevos».",
                                           "Missing languages: %s. With the game in those languages the new "
                                           "cells are blank. Press 'Rebuild' in 'New characters'.")
                                    % ", ".join(miss), fg=C["err"])
        else:
            self.mods_lbl.configure(text=T("Correcto: montado para inglés, español, francés, alemán e italiano.",
                                           "OK: built for English, Spanish, French, German and Italian."),
                                    fg=C["ok"])

    def latest(self):
        logs = os.path.join(self.env.game, "logs") if self.env.game else ""
        cands = []
        if logs and os.path.isdir(logs):
            cands = [os.path.join(logs, n) for n in os.listdir(logs) if n.startswith("dbz3_") and n.endswith(".log")]
        if not cands:
            messagebox.showinfo(T("Diagnóstico", "Diagnostics"),
                                T("No encuentro registros del juego. Juega una partida o elige uno con «Abrir otro "
                                  "registro…».", "No game logs found. Play once or pick one with 'Open another "
                                  "log…'."))
            return
        self.analyse(max(cands, key=os.path.getmtime))

    def pick(self):
        p = filedialog.askopenfilename(filetypes=[(T("Registros", "Logs"), "*.log *.txt"), (T("Todos", "All"), "*.*")])
        if p:
            self.analyse(p)

    def analyse(self, path):
        import diagnostico
        try:
            with open(path, encoding="utf-8", errors="replace") as f:
                text = f.read()
        except OSError as e:
            messagebox.showerror(T("Diagnóstico", "Diagnostics"), T(
                "No se pudo leer ese registro (puede que el juego aún lo esté usando: ciérralo y vuelve a "
                "intentarlo).\n\n%s", "That log could not be read (the game may still be using it: close it and "
                "try again).\n\n%s") % e)
            return
        findings = diagnostico.analizar(text, en=nucleo.LANG == "en")
        self.report = diagnostico.informe(text, en=nucleo.LANG == "en")
        self.src.configure(text=path)
        for w in self.out.winfo_children():
            w.destroy()
        color = {"ok": C["ok"], "info": C["blue"], "warn": C["warn"], "err": C["err"]}
        mark = {"ok": "✔", "info": "ℹ", "warn": "!", "err": "✖"}
        for level, title, detail in findings:
            card = tk.Frame(self.out, bg=C["card"], highlightthickness=1, highlightbackground=C["line"])
            card.pack(fill="x", pady=4)
            tk.Label(card, text=mark[level], bg=C["card"], fg=color[level], font=F["h3"], width=2).pack(
                side="left", anchor="n", padx=(10, 4), pady=8)
            tf = tk.Frame(card, bg=C["card"])
            tf.pack(side="left", fill="x", expand=True, pady=8, padx=(0, 12))
            label(tf, title, font=F["bold"], bg=C["card"], fg=color[level]).pack(fill="x")
            if detail:
                label(tf, detail, bg=C["card"], wrap=820).pack(fill="x", pady=(2, 0))
        self.app.log_text(self.report + "\n")

    def copy(self):
        texto = self.report + (("\n\n" + self.val_report) if getattr(self, "val_report", "") else "")
        if not texto.strip():
            return
        self.app.root.clipboard_clear()
        self.app.root.clipboard_append(texto)
        self.src.configure(text=T("Informe copiado: pégalo en Discord al pedir ayuda.",
                                  "Report copied: paste it on Discord when asking for help."))
