# -*- coding: utf-8 -*-
"""«Validar mod» (KIT-10): TODO de una vez, sin abrir el juego.

Reúne revisar.py (TOML roto, ficheros que faltan, voces, carpeta de más), los límites (8 formas, entradas de
escenario, plazas libres con `roster_build.py estado`), claves desconocidas con sugerencia (las válidas salen del
docstring y del código de roster_build.py y de docs/02_mods/ESCENARIOS_STAGE_TOML.md, sin editarlos), huesos de los
trajes (kit/traje.py), recetas de animación (biblioteca_anim.validar_receta) y choques con otros mods (kit/choques.py).

validar(carpeta, mods_dir=None, us=None, ingles=False, pesado=True) -> [(nivel, mensaje llano, detalle técnico)]
nivel: "error" (no cargará bien o se pierde algo) | "aviso" (carga, conviene mirarlo) | "ok" (comprobado y bien).
pesado=False se salta lo lento (huesos, recetas, plazas).

  python "mod center hd/kit/validar.py" <carpeta_mod> [--json] [--mods DIR] [--us DIR] [--en] [--rapido]
  (código de salida 1 si hay errores: sirve para lotes)
"""
from __future__ import annotations

import difflib
import functools
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MC = os.path.dirname(HERE)                       # mod center hd
RAIZ = os.path.dirname(MC)
if MC not in sys.path:
    sys.path.insert(0, MC)
from kit import choques, escenarios, revisar  # noqa: E402

MAX_FORMAS = 8
_CLAVE = re.compile(r"^\s*([A-Za-z_][A-Za-z0-9_]*)\s*=", re.M)


def _t(ingles):
    return (lambda es, en: en) if ingles else (lambda es, en: es)


@functools.lru_cache(maxsize=1)
def claves_validas():
    """{"personaje": set, "capsula": set, "traje": set, "escenario": set} de las fuentes de verdad (solo lectura)."""
    try:
        with open(os.path.join(MC, "roster_build.py"), encoding="utf-8") as fh:
            rb = fh.read()
    except OSError:
        rb = ""
    doc = rb.split('"""', 2)[1] if rb.count('"""') >= 2 else ""

    def bloque(desde, hasta):
        i = doc.find(desde)
        if i < 0:
            return set()
        j = doc.find(hasta, i + len(desde)) if hasta else -1
        return set(_CLAVE.findall(doc[i + len(desde):j if j > 0 else None]))
    try:      # importar.py escribe en personaje.toml claves suyas (preset, origen_*) que lee al reimportar
        with open(os.path.join(MC, "importar.py"), encoding="utf-8") as fh:
            imp = fh.read()
    except OSError:
        imp = ""
    usadas = set()
    for txt in (rb, imp):
        usadas |= set(re.findall(r'\.get\("([a-z_0-9]+)"', txt)) | set(re.findall(r'\["([a-z_0-9]+)"\]', txt))
    usadas |= set(re.findall(r"\b([a-z_0-9]+)=json\.dumps", imp))
    per = bloque("[personaje]", "[[capsula]]") | usadas
    cap = bloque("[[capsula]]", "Un traje EXTRA") | usadas | {"forma"}
    tra = bloque("[traje]", "Los trajes se") | usadas | {"tono", "colores"}
    esc = set()
    try:
        with open(os.path.join(RAIZ, "docs", "02_mods", "ESCENARIOS_STAGE_TOML.md"), encoding="utf-8") as fh:
            esc |= set(re.findall(r"^\|\s*`([a-z_0-9]+)`", fh.read(), re.M))
    except OSError:
        pass
    try:      # lo que de verdad lee el juego (src/escenarios.cpp CargarDeMods), si esta el codigo
        with open(os.path.join(RAIZ, "src", "escenarios.cpp"), encoding="utf-8", errors="replace") as fh:
            esc |= set(re.findall(r'k == "([a-z_0-9]+)"', fh.read()))
    except OSError:
        pass
    return {"personaje": per, "capsula": cap, "traje": tra, "escenario": esc}


def _sugerir(clave, validas):
    m = difflib.get_close_matches(clave, sorted(validas), n=1, cutoff=0.75)
    return m[0] if m else None


def _desconocidas(fichero, seccion, claves, validas, t):
    out = []
    for k in claves:
        if k in validas or k.startswith("_"):
            continue
        s = _sugerir(k, validas)
        if s:
            out.append(("error", t("%s: la clave «%s» no existe (¿«%s»?). El juego la ignora: corrígela." % (fichero, k, s),
                                   "%s: key '%s' does not exist ('%s'?). The game ignores it: fix it." % (fichero, k, s)),
                        "[%s] %s -> %s" % (seccion, k, s)))
        else:
            out.append(("aviso", t("%s: la clave «%s» no la conoce el juego: se ignora." % (fichero, k),
                                   "%s: the game does not know key '%s': it is ignored." % (fichero, k)),
                        "[%s] %s" % (seccion, k)))
    return out


def _formas(fichero, n, t, que):
    if n > MAX_FORMAS:
        return [("error", t("%s: tiene %d formas; el juego admite %d como mucho. Quita %d." % (
            fichero, n, MAX_FORMAS, n - MAX_FORMAS), "%s: it has %d forms; the game allows %d at most. Remove %d." % (
            fichero, n, MAX_FORMAS, n - MAX_FORMAS)), "%s = %d > %d" % (que, n, MAX_FORMAS))]
    return []


def _escenario(carpeta, t):
    out = []
    ruta = os.path.join(carpeta, "stage.toml")
    with open(ruta, encoding="utf-8", errors="replace") as fh:
        texto = fh.read()
    validas = claves_validas()["escenario"]
    bloques = re.split(r"(?m)^\s*\[\[?escenario\]\]?\s*$", texto)[1:]
    if not bloques and not re.search(r"(?m)^\s*\[parche\]", texto):     # [parche]: src/stage_ext.cpp, otro formato
        out.append(("error", t("stage.toml no tiene ningún [[escenario]]: el juego no añadirá nada.",
                               "stage.toml has no [[escenario]]: the game will add nothing."), "stage.toml"))
    for b in bloques:
        b = re.split(r"(?m)^\s*\[", b)[0]
        kv = {}
        for ln in b.splitlines():
            ln = ln.split("#", 1)[0] if not ln.strip().startswith("#") else ""
            if "=" in ln:
                k, v = ln.split("=", 1)
                kv.setdefault(k.strip(), v.strip().strip('"'))
        out += _desconocidas("stage.toml", "escenario", list(kv), validas, t)
        nombre = kv.get("nombre", "")
        if not nombre:
            out.append(("error", t("stage.toml: falta el nombre del escenario.", "stage.toml: the stage name is missing."),
                        "nombre"))
        elif len(nombre) > escenarios.LIMITE:
            out.append(("aviso", t("stage.toml: el nombre «%s» pasa de %d letras: el selector lo corta." % (
                nombre, escenarios.LIMITE), "stage.toml: name '%s' is over %d letters: the selector cuts it." % (
                nombre, escenarios.LIMITE)), "len(nombre) = %d" % len(nombre)))
        ent = kv.get("entrada", "")
        if not ent.isdigit():
            out.append(("error", t("stage.toml: falta la entrada del escenario.", "stage.toml: the stage entry is missing."),
                        "entrada"))
        else:
            e = int(ent)
            if not escenarios.BASE <= e <= escenarios.ULTIMA:
                out.append(("error", t("stage.toml: la entrada %d está fuera del hueco de escenarios nuevos (%d-%d)." % (
                    e, escenarios.BASE, escenarios.ULTIMA), "stage.toml: entry %d is outside the new-stage range "
                    "(%d-%d)." % (e, escenarios.BASE, escenarios.ULTIMA)), "entrada = %d" % e))
            elif not os.path.exists(os.path.join(carpeta, "us", "data_cmn.afs", str(e))):
                out.append(("aviso", t("stage.toml pide la entrada %d, pero el mod no la trae: el escenario saldría "
                                       "vacío." % e, "stage.toml asks for entry %d, but the mod does not have it: the "
                                       "stage would be empty." % e), "us/data_cmn.afs/%d" % e))
        tema = kv.get("tema", "")
        if tema and (not tema.lstrip("-").isdigit() or not 0 <= int(tema) <= 16):
            out.append(("error", t("stage.toml: el ambiente (tema) %s no existe: va de 0 a 16." % tema,
                                   "stage.toml: mood (tema) %s does not exist: it goes from 0 to 16." % tema), "tema"))
        for k, v in kv.items():
            if re.fullmatch(r"[\w./\\-]+\.[A-Za-z]\w{0,3}", v) and not os.path.exists(os.path.join(carpeta, v)):
                out.append(("error", t("stage.toml usa «%s», y ese archivo no está en el mod." % v,
                                       "stage.toml uses '%s', and that file is not in the mod." % v), "%s = %s" % (k, v)))
    return out


def _huesos(carpeta, ficha, us, t):
    """Trajes: cada modelo con el esqueleto de su forma (kit/traje.py, el mismo que el asistente)."""
    from kit import traje  # noqa: PLC0415
    cid = ficha.get("personaje")
    if not isinstance(cid, int):
        return []
    fs = traje.formas(cid)
    rv, out, bien = traje.Revisor(us), [], 0
    for f, o in enumerate(ficha.get("modelos", [])[:len(fs)]):
        if not isinstance(o, str) or o.startswith("juego:"):
            continue
        ruta = os.path.join(carpeta, o)
        if not os.path.isfile(ruta):
            continue                       # ya lo dice «ese archivo no está en el mod»
        ex = rv.revisar(ruta, cid, f)
        nombre = fs[f]["en" if t("", "x") else "es"]
        if ex is None:
            bien += 1
        else:
            out.append(("error", t("Forma %s («%s»): %s" % (nombre, o, ex.es), "Form %s ('%s'): %s" % (nombre, o, ex.en)),
                        ex.detalle))
    if bien and not out:
        out.append(("ok", t("Los %d modelos tienen el esqueleto de su forma." % bien,
                            "The %d models have their form's skeleton." % bien), "kit/traje.py preparar"))
    return out


def _modelos(carpeta, ficha, t):
    """Cada modelo del mod contra las reglas del motor (comprobar_assets.py): un fallo aqui suele cerrar el juego."""
    import comprobar_assets as ca  # noqa: PLC0415  (mod center hd/)
    from kit import banda  # noqa: PLC0415
    x = ficha.get("modelos")
    rutas = {a for q in (x if isinstance(x, list) else []) for a in (q if isinstance(q, list) else [q])
             if isinstance(a, str) and not a.startswith("juego:")}
    out, bien, blancas = [], 0, []
    for a in sorted(rutas):
        ruta = os.path.join(carpeta, a)
        if not os.path.isfile(ruta):
            continue                       # ya lo dice «ese archivo no está en el mod»
        with open(ruta, "rb") as fh:
            datos = fh.read()
        mal = [h for h in ca.comprobar_bytes(datos, a, pesos=False)[1] if h["nivel"] == "ERROR"]
        if mal:
            out.append(("error", t("El modelo «%s» está mal formado y puede cerrar el juego o verse roto. Vuelve a "
                                   "exportarlo o impórtalo de nuevo." % a,
                                   "The model '%s' is malformed and may crash the game or look broken. Export or "
                                   "import it again." % a), "%s: %s" % (mal[0]["regla"], mal[0]["mensaje"])))
        else:
            bien += 1
            try:
                franjas = banda.medir(datos)[:1]
            except Exception:  # noqa: BLE001  (solo es una estimación: que falle no puede tapar los errores de verdad)
                franjas = []
            for mancha, material, altura in franjas:
                blancas.append(("aviso", t(
                    "El modelo «%s» puede enseñar una banda blanca en la tela al girar o abrir las piernas. Míralo en "
                    "combate; cómo se arregla está en «Quiero hacer… > Banda blanca en la tela»." % a,
                    "The model '%s' may show a white band on the cloth when it turns or spreads its legs. Look at it in "
                    "a fight; the fix is in 'I want to make… > White band on the cloth'." % a),
                    "banda.py: material %d, mancha %.1f (límite %.1f), altura %.1f" % (
                        material, mancha, banda.LIMITE, altura)))
    if bien and not out:
        out.append(("ok", t("%d modelo(s) cumplen las reglas del motor." % bien,
                            "%d model(s) follow the engine rules." % bien), "comprobar_assets.py"))
    return out + blancas


def _recetas(carpeta, us, ingles, t):
    try:
        with open(os.path.join(carpeta, "animaciones.json"), encoding="utf-8") as fh:
            recetas = json.load(fh)
    except (OSError, ValueError) as ex:
        return [("error", t("animaciones.json no se puede leer.", "animaciones.json cannot be read."), str(ex))]
    try:
        from kit import generador  # noqa: PLC0415
    except Exception as ex:  # noqa: BLE001  (sin numpy: no se comprueba, se dice)
        return [("aviso", t("No he podido comprobar los movimientos (faltan librerías).",
                            "I could not check the moves (libraries missing)."), str(ex))]
    out = []
    for r in recetas if isinstance(recetas, list) else []:
        try:
            crudos = generador.ba.validar_receta(r, None, us)
        except Exception as ex:  # noqa: BLE001
            out.append(("aviso", t("No he podido comprobar un movimiento.", "I could not check a move."), str(ex)))
            continue
        for a in crudos:
            nivel, txt = generador.llano(a, ingles)
            out.append(({"err": "error"}.get(nivel, "aviso"), txt, a))
    if recetas and not out:
        out.append(("ok", t("%d movimiento(s) comprobado(s): encajan con el personaje." % len(recetas),
                            "%d move(s) checked: they fit the character." % len(recetas)), "validar_receta"))
    return out


def _plaza(carpeta, mods_dir, t):
    mod = os.path.basename(os.path.normpath(carpeta))
    try:
        p = subprocess.run([sys.executable, os.path.join(MC, "roster_build.py"), "estado", "--json", "--mods", mods_dir],
                           capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=180,
                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        datos = json.loads(p.stdout[p.stdout.index("{"):])
    except (OSError, ValueError, subprocess.SubprocessError) as ex:
        return [("aviso", t("No he podido mirar las plazas libres de la rueda.", "I could not check the free wheel slots."),
                 str(ex))]
    yo = next((x for x in datos.get("personajes", []) if x["mod"] == mod), None)
    if yo is None:
        return []
    if yo["sin_plaza"]:
        return [("error", t("No queda plaza libre en la rueda: desactiva otro personaje para jugar con este.",
                            "No free wheel slot left: disable another character to play with this one."),
                 "roster_build.py estado: sin_plaza")]
    if yo["conflicto"]:
        return [("aviso", t("Pide la plaza %s, que ya usa otro mod: saldrá en la %s." % (yo["id_pedido"], yo["id"]),
                            "It asks for slot %s, already used by another mod: it will use %s." % (
                                yo["id_pedido"], yo["id"])), "roster_build.py estado: conflicto")]
    libres = sum(1 for x in datos.get("plazas", []) if x["estado"] == "libre")
    return [("ok", t("Tiene plaza en la rueda (quedan %d libres)." % libres,
                     "It has a wheel slot (%d free left)." % libres), "roster_build.py estado")]


def validar(carpeta, mods_dir=None, us=None, ingles=False, pesado=True, *, idioma_arte=None):
    t = _t(ingles)
    carpeta = os.path.normpath(carpeta)
    mods_dir = mods_dir or os.path.dirname(carpeta)
    out = [(n, x, "revisar.py") for n, x in revisar.revisar(carpeta, ingles)]
    if out and out[0][1] in (t("No encuentro la carpeta del mod.", "I cannot find the mod folder."),
                             t("La carpeta está vacía.", "The folder is empty.")):
        return out
    validas = claves_validas()
    formas = None
    for fichero, sec in (("personaje.toml", "personaje"), ("traje.toml", "traje")):
        ruta = os.path.join(carpeta, fichero)
        if not os.path.isfile(ruta):
            continue
        datos = choques._toml(ruta)
        ficha = datos.get(sec, {})
        ficha = (ficha[0] if ficha else {}) if isinstance(ficha, list) else ficha
        out += _desconocidas(fichero, sec, list(ficha), validas[sec], t)
        for i, c in enumerate(datos.get("capsula", []) if sec == "personaje" else []):
            out += _desconocidas(fichero, "capsula %d" % (i + 1), list(c), validas["capsula"], t)
        if sec == "personaje":
            n = ficha.get("formas") if isinstance(ficha.get("formas"), int) else 0
            n = max([n] + [len(ficha[k]) for k in ("ki_base", "aura_formas", "modelo_forma")
                           if isinstance(ficha.get(k), list)] + [ficha.get("modelos_por_traje", 0)
                                                                 if isinstance(ficha.get("modelos_por_traje"), int) else 0])
        else:
            n = len(ficha.get("modelos", [])) if isinstance(ficha.get("modelos"), list) else 0
        out += _formas(fichero, n, t, "formas")
        formas = n
        if pesado:
            try:
                out += _modelos(carpeta, ficha, t)
            except Exception as ex:  # noqa: BLE001
                out.append(("aviso", t("No he podido comprobar los modelos.", "I could not check the models."), str(ex)))
        if pesado and sec == "traje" and us:
            try:
                out += _huesos(carpeta, ficha, us, t)
            except Exception as ex:  # noqa: BLE001
                out.append(("aviso", t("No he podido comprobar los huesos de los modelos.",
                                       "I could not check the models' bones."), str(ex)))
        if pesado and sec == "personaje":
            out += _plaza(carpeta, mods_dir, t)
        if sec == "personaje":
            out += paquete(carpeta, datos, mods_dir, t)
            out += _arte_personaje(carpeta, ficha, datos, idioma_arte or ("en" if ingles else "es"))
    if os.path.isfile(os.path.join(carpeta, "stage.toml")):
        out += _escenario(carpeta, t)
    if os.path.isfile(os.path.join(carpeta, "animaciones.json")) and pesado and us:
        out += _recetas(carpeta, us, ingles, t)
    if pesado:
        out += _validadores_contextuales(carpeta, mods_dir, ingles, t)
    if formas and formas <= MAX_FORMAS:
        out.append(("ok", t("%d de %d formas." % (formas, MAX_FORMAS), "%d of %d forms." % (formas, MAX_FORMAS)), ""))
    if not any(n == "error" and "archivo" in x for n, x, _d in out):
        out.append(("ok", t("Los archivos que nombra están en el mod.", "The files it names are in the mod."), ""))
    mod = os.path.basename(carpeta)
    if os.path.normcase(os.path.dirname(carpeta)) == os.path.normcase(os.path.normpath(mods_dir)):
        if mod in choques.activos(mods_dir):
            mios = choques.de_mod(choques.choques(mods_dir, ingles), mod)
            for c in mios:
                out.append((c["nivel"], c["texto"], "%s: %s" % (c["tipo"], ", ".join(c["claves"][:8]))))
            if not mios:
                out.append(("ok", t("No choca con otros mods.", "It does not clash with other mods."), "choques.py"))
        else:
            out.append(("aviso", t("Está desactivado: no se han buscado choques.", "It is disabled: clashes were not "
                                   "checked."), ""))
    orden = {"error": 0, "aviso": 1, "ok": 2}
    return sorted(out, key=lambda x: orden.get(x[0], 1))


_IDIOMAS_ARTE = ("es", "en", "fr", "de", "it", "pt", "ja")


def _arte_personaje(carpeta, ficha, datos, idioma):
    """Informa de la fuente declarada. El parecido y el resultado del montaje se revisan aparte."""
    col = _IDIOMAS_ARTE.index(idioma)
    ui = os.path.join(carpeta, "ui")

    def hay(nombre):
        return os.path.isfile(os.path.join(ui, nombre))

    filas = []

    def estado(propio, ruta, bien, falta):
        filas.append(("ok" if propio else "aviso", (bien if propio else falta)[col], ruta))

    ojos = hay("ojos.png") or (hay("busto.png") and hay("ojos.toml"))
    estado(ojos, "ui/ojos.png | ui/busto.png + ui/ojos.toml",
           ("Cápsulas: franja de ojos declarada.", "Capsules: eye strip declared.", "Capsules : bandeau des yeux déclaré.",
            "Kapseln: Augenstreifen angegeben.", "Capsule: fascia degli occhi dichiarata.",
            "Cápsulas: faixa dos olhos declarada.", "カプセル：目元画像が指定されています。"),
           ("Cápsulas: falta una franja propia. Puede aparecer el fondo provisional.",
            "Capsules: no eye strip supplied. The placeholder background may appear.",
            "Capsules : bandeau des yeux absent. Le fond provisoire peut apparaître.",
            "Kapseln: Augenstreifen fehlt. Der Platzhalterhintergrund kann erscheinen.",
            "Capsule: manca la fascia degli occhi. Può apparire lo sfondo provvisorio.",
            "Cápsulas: falta a faixa dos olhos. O fundo provisório pode aparecer.",
            "カプセル：目元画像が未指定です。仮の背景が表示される場合があります。"))
    tecnicas = any(c.get("nombre") and c.get("tipo", "especial") in ("especial", "definitiva", "transformacion")
                   for c in datos.get("capsula", []))
    estado(tecnicas, "[[capsula]]",
           ("Pausa: técnicas propias declaradas para la ficha.", "Pause: custom moves declared for the skill sheet.",
            "Pause : techniques propres déclarées pour la fiche.", "Pause: Eigene Techniken für die Trickliste angegeben.",
            "Pausa: tecniche proprie dichiarate per la scheda.", "Pausa: técnicas próprias declaradas para a ficha.",
            "ポーズ：技一覧に独自の技が指定されています。"),
           ("Pausa: sin técnicas propias declaradas, la ficha puede venir del donante.",
            "Pause: no custom moves declared; the skill sheet may use the donor's moves.",
            "Pause : aucune technique propre déclarée, la fiche peut venir du donneur.",
            "Pause: Keine eigenen Techniken angegeben. Die Trickliste kann vom Spender stammen.",
            "Pausa: nessuna tecnica propria dichiarata. La scheda può provenire dal donatore.",
            "Pausa: sem técnicas próprias declaradas. A ficha pode vir do doador.",
            "ポーズ：独自の技が未指定です。元キャラクターの技一覧が使われる場合があります。"))
    fuente = ficha.get("icono_fuente")
    if fuente not in ("modelo", "imagen", "terminado"):
        fuente = "terminado" if hay("icono.png") else "imagen" if hay("retrato_p1.png") and hay("cara.png") else "modelo"
    archivo = {"imagen": "cara.png", "terminado": "icono.png"}.get(fuente)
    icono = hay(archivo) if archivo else bool(ficha.get("modelos") or ficha.get("ficha_nativa") is not None)
    estado(icono, f"ui/{archivo}" if archivo else "modelos",
           ("Torneo: fuente de icono definida. Rótulo generado del nombre.",
            "Tournament: icon source defined; the name is used for the label.",
            "Tournoi : source de l’icône définie. Le libellé reprend le nom.",
            "Turnier: Symbolquelle vorhanden. Die Beschriftung übernimmt den Namen.",
            "Torneo: fonte dell’icona definita. L’etichetta riprende il nome.",
            "Torneio: fonte do ícone definida. O rótulo usa o nome.",
            "大会：アイコンの素材が指定されています。名前から表示名を作ります。"),
           ("Torneo: falta la fuente del icono. Comprueba si sale la cara del anfitrión.",
            "Tournament: icon source missing. Check whether the host fighter's face is shown.",
            "Tournoi : source de l’icône absente. Vérifiez si le visage de l’hôte apparaît.",
            "Turnier: Symbolquelle fehlt. Prüfe, ob das Gesicht des Platzhalters erscheint.",
            "Torneo: manca la fonte dell’icona. Controlla se appare il volto dell’ospite.",
            "Torneio: falta a fonte do ícone. Veja se aparece o rosto do anfitrião.",
            "大会：アイコンの素材がありません。元キャラクターの顔が出ていないか確認してください。"))
    return filas


def paquete(carpeta, datos, mods_dir, t):
    """Fallos callados de un personaje propio (25/12): dos bancos de golpes, gritos por forma, frases y capsulas."""
    out, ficha = [], datos.get("personaje", {})
    mov = os.path.join(carpeta, "moveset")
    bancos = [r for r in ficha.get("moveset", []) if isinstance(r, str)] if isinstance(ficha.get("moveset"), list) else []
    if bancos and os.path.isfile(os.path.join(mov, "heroes.sdb")):
        pares = [(os.path.join(carpeta, r), os.path.join(mov, "xml_forma%d.bin" % (i + 1))) for i, r in enumerate(bancos)]
        if all(os.path.isfile(x) for _a, x in pares):
            for a, x in pares:
                if os.path.isfile(a) and os.path.getmtime(a) > os.path.getmtime(x) + 60:
                    out.append(("aviso", t("Cambiaste %s, pero el juego usa %s: tus cambios no se verán." %
                                           (os.path.basename(a), os.path.basename(x)),
                                           "You changed %s, but the game uses %s: your changes will not show." %
                                           (os.path.basename(a), os.path.basename(x))), "moveset"))
    formas, voz = ficha.get("formas"), os.path.join(carpeta, "voces")
    archivos = os.listdir(voz) if os.path.isdir(voz) else []
    if isinstance(formas, int) and any(re.match(r"forma\d+\.wav$", f, re.I) for f in archivos):
        faltan = [n for n in range(1, formas + 1) if "forma%d.wav" % n not in [f.lower() for f in archivos]]
        if faltan:
            lista = ", ".join(map(str, faltan))
            out.append(("aviso", t("Formas sin grito propio: %s." % lista, "Forms without their own shout: %s." % lista),
                        "voces/formaN.wav"))
    if ficha.get("voces") == "wav:voces" and not any(re.match(r"\d+.*\.wav$", f, re.I) for f in archivos):
        out.append(("error", t("Pide voces propias y no hay ningún .wav numerado en «voces» (NN_nombre.wav).",
                               "It asks for its own voices and there is no numbered .wav in “voces” (NN_name.wav)."),
                    'voces = "wav:voces"'))
    mod = os.path.basename(carpeta)
    ids = os.path.join(mods_dir, "roster_ids.toml")
    guardadas = choques._toml(ids).get("capsulas", {}) if os.path.isfile(ids) else {}
    ahora = {str(c.get("nombre") or "").strip() for c in datos.get("capsula", [])}
    try:
        from roster_build import CAPSULAS_ALIAS as alias  # noqa: PLC0415
    except Exception:  # noqa: BLE001
        alias = {}
    perdidas, reservadas = [], set()
    for clave in guardadas:
        partes = alias.get(clave, clave).split("|")
        if len(partes) == 3 and partes[0] == mod:
            nombre = re.sub(r"#\d+$", "", partes[2])
            reservadas.add(nombre)
            if nombre not in ahora:
                perdidas.append(nombre)
    if not ahora - reservadas:     # los huerfanos viejos no avisan: solo un nombre nuevo sin numero con otro libre
        perdidas = []
    if perdidas:
        lista = ", ".join(perdidas)
        out.append(("aviso", t("Cápsulas que ya no existen (renombradas o quitadas): %s. Quien las compró las pierde." %
                               lista, "Capsules that no longer exist (renamed or removed): %s. Anyone who bought them "
                               "loses them." % lista), "roster_ids.toml [capsulas]"))
    return out


# ================================================================================ validadores y herramientas (campaña 1412)
# Consolidación de los validadores del proyecto y de las herramientas nuevas del Kit. Todo es
# opcional en tiempo de ejecución: si un script no está (Kit antiguo o agente paralelo), se
# devuelve una lista vacía o un aviso limpio, nunca ImportError/FileNotFoundError.

EXPRESIONES_RETRATO = ("seria", "enfado", "sonrisa", "grito", "herido")
MODOS_FABRICA = ("plaza_nueva", "transformacion_nativa", "personaje_custom")
PERFILES_FABRICA = ("goku_hd", "escala_propia", "vuelo_bajo", "ninguno")
VALIDACIONES = (
    ("cine_gramatica", "Gramática de definitivas", "Ultimate grammar"),
    ("calibrar_postura", "Altura en guardia", "Guard height"),
    ("validar_roster", "Roster: colisiones y límites", "Roster: collisions and limits"),
    ("validar_musica", "Packs de música", "Music packs"),
    ("another_road_lint", "Campañas Another Road", "Another Road campaigns"),
    ("xv2_verificar", "Bin de Xenoverse 2", "Xenoverse 2 bin"),
)


def _base_raiz(base=None, raiz=None):
    base = os.path.abspath(base or MC)
    raiz = os.path.abspath(raiz or os.path.dirname(base))
    return base, raiz


def rutas_componentes(base=None, raiz=None):
    """Rutas de todos los scripts nuevos (existan o no), con raíz simulable para pruebas."""
    base, raiz = _base_raiz(base, raiz)
    return {
        "fabrica_sdbh": os.path.join(base, "fabrica_sdbh.py"),
        "fabrica_sdbh_v2": os.path.join(base, "fabrica_sdbh_v2.py"),
        "importar": os.path.join(base, "importar.py"),
        "retratos_pack": os.path.join(base, "retratos_pack.py"),
        "retratos_expresiones_b3hd": os.path.join(base, "retratos_expresiones_b3hd.py"),
        "xv2_importar": os.path.join(base, "xv2", "xv2_importar.py"),
        "xv2_verificar": os.path.join(base, "xv2", "xv2_verificar.py"),
        "xv2_cac": os.path.join(base, "xv2", "xv2_cac.py"),
        "cine_gramatica": os.path.join(raiz, "awo_tools", "cine_gramatica.py"),
        "calibrar_postura": os.path.join(raiz, "awo_tools", "calibrar_postura.py"),
        "validar_roster": os.path.join(raiz, "awo_tools", "validar_roster.py"),
        "validar_musica": os.path.join(raiz, "awo_tools", "validar_musica.py"),
        "another_road_lint": os.path.join(raiz, "tools", "another_road_lint.py"),
        "another_road_dir": os.path.join(raiz, "res", "another_road"),
    }


def ruta_componente(nombre, base=None, raiz=None):
    return rutas_componentes(base, raiz).get(nombre, "")


def detectar_componentes(base=None, raiz=None):
    """{nombre: bool} de los scripts nuevos. `calibrar_altura` indica si importar.py acepta --calibrar-altura."""
    t = rutas_componentes(base, raiz)
    out = {k: os.path.exists(p) for k, p in t.items()}
    out["calibrar_altura"] = False
    if os.path.isfile(t["importar"]):
        try:
            with open(t["importar"], encoding="utf-8", errors="replace") as fh:
                out["calibrar_altura"] = "--calibrar-altura" in fh.read()
        except OSError:
            pass
    return out


def fabricas_disponibles(base=None, raiz=None):
    """[(dict)] de las fábricas SDBH presentes; v2 primero si existe (después v1)."""
    t = rutas_componentes(base, raiz)
    out = []
    for clave, vid, es, en in (("fabrica_sdbh_v2", "v2", "Fábrica SDBH v2", "SDBH Factory v2"),
                               ("fabrica_sdbh", "v1", "Fábrica SDBH", "SDBH Factory")):
        if os.path.isfile(t[clave]):
            out.append({"id": vid, "nombre": es, "nombre_en": en, "ruta": t[clave]})
    return out


def normalizar_codigo_sdbh(texto):
    """'bcGKB' o 'GKB' -> 'GKB' (tres caracteres SDBH). ValueError si no vale."""
    s = re.sub(r"\s+", "", str(texto or "")).upper()
    if s.startswith("BC") and len(s) == 5:
        s = s[2:]
    if not re.fullmatch(r"[A-Z0-9]{3}", s):
        raise ValueError("El código SDBH debe ser bcXXX o XXX (tres letras/números, p. ej. bcGKB o GKB).")
    return s


def info_retratos_expresiones(base=None, raiz=None):
    """Metadatos del generador multi-expresión, leídos sin importarlo (nunca lanza)."""
    base, raiz = _base_raiz(base, raiz)
    p = os.path.join(base, "retratos_expresiones_b3hd.py")
    info = {"ruta": p, "existe": os.path.isfile(p), "nombres": [], "destino": "",
            "expresiones": list(EXPRESIONES_RETRATO), "ancho": 1082, "alto": 1060, "marco": (541, 530)}
    if not info["existe"]:
        return info
    try:
        with open(p, encoding="utf-8", errors="replace") as fh:
            txt = fh.read()
    except OSError:
        return info
    info["nombres"] = re.findall(r"Ficha\(\s*['\"]([^'\"]+)['\"]", txt)
    m_fab = re.search(r"^FAB\s*=\s*Path\(\s*['\"]([^'\"]+)['\"]", txt, re.M)
    m_dest = re.search(r"^DEST\s*=\s*(?:FAB\s*/\s*)?['\"]([^'\"]+)['\"]", txt, re.M)
    if m_dest:
        if m_fab and re.search(r"(?m)^DEST\s*=\s*FAB\s*/", txt):
            info["destino"] = os.path.normpath(os.path.join(m_fab.group(1), m_dest.group(1)))
        else:
            info["destino"] = os.path.normpath(m_dest.group(1))
    return info


def _argv(script, args, python=None):
    """argv listo para subprocess; [] si el script no existe (el Kit avisa, nunca lanza)."""
    if not script or not os.path.isfile(script):
        return []
    return [python or sys.executable or "python", script] + [str(a) for a in args if a is not None and str(a) != ""]


def flags_calibrar_altura(activado, umbral=None):
    """['--calibrar-altura', 'UMBRAL'] si está marcado; [] si no. Valida el umbral (0-100)."""
    if not activado:
        return []
    if umbral is None or str(umbral).strip() == "":
        return ["--calibrar-altura"]
    try:
        v = float(str(umbral).strip().replace(",", "."))
    except ValueError:
        raise ValueError("El umbral de altura debe ser un número (p. ej. 1.5).") from None
    if not 0 < v <= 100:
        raise ValueError("El umbral de altura debe estar entre 0 y 100 (por defecto 1.5).")
    return ["--calibrar-altura", "%g" % v]


def cmd_fabrica(script, orden, python=None, receta=None, recetas=None, codigo=None, custom=None, modo=None,
                variantes=None, plaza=None, donante=None, nombre=None, paquete=None, perfil=None, steam=None,
                salida=None, mods=None, informe=None, biblia=None, arquetipo=None, fisica=None):
    """Comando de fabrica_sdbh.py / fabrica_sdbh_v2.py (órdenes plantilla/construir/validar/lote)."""
    if not script or not os.path.isfile(script):
        return []
    if orden not in ("plantilla", "construir", "validar", "lote"):
        raise ValueError("Orden de fábrica desconocida: %s" % orden)
    args = [orden]
    if orden == "plantilla":
        if custom:
            args += ["--custom", custom]
        elif codigo:
            args += ["--codigo", normalizar_codigo_sdbh(codigo)]
        else:
            raise ValueError("Indica un código SDBH (bcXXX) o una carpeta --custom.")
        if modo:
            if modo not in MODOS_FABRICA:
                raise ValueError("Modo de fábrica no válido: %s" % modo)
            args += ["--modo", modo]
        if perfil:
            args += ["--perfil", perfil]
        if variantes:
            args += ["--variantes"] + [str(int(v)) for v in variantes]
        if plaza is not None and str(plaza).strip() != "":
            args += ["--plaza", str(int(plaza))]
        if donante is not None and str(donante).strip() != "":
            args += ["--donante", str(int(donante))]
        if nombre:
            args += ["--nombre", nombre]
        if paquete:
            args += ["--paquete", paquete]
        if steam:
            args += ["--steam", steam]
        if not salida:
            raise ValueError("Falta el archivo TOML de salida (--salida).")
        args += ["--salida", salida]
        if fisica is not None and str(fisica).strip() != "":
            args += ["--fisica", str(int(fisica))]
        if arquetipo:
            args += ["--arquetipo", arquetipo]
        if informe:
            args += ["--informe", informe]
    else:
        recs = list(recetas or [])
        if receta:
            recs = [receta] + recs
        if not recs:
            raise ValueError("Falta la receta TOML.")
        args += recs
        if not salida:
            raise ValueError("Falta la carpeta de salida (--salida).")
        args += ["--salida", salida]
        if mods:
            args += ["--mods", mods]
        if informe:
            args += ["--informe", informe]
        if biblia:
            args += ["--biblia", biblia]
    return _argv(script, args, python)


def cmd_xv2_importar(script, python=None, personaje=None, sobre=None, forma=None, mods=None, us=None, cpk=None,
                     trabajo=None, respaldo=None, plantilla=None, textura=None, lod=None, traje=None, cola=False,
                     bin_plano=None, cac=False, juego=None, raza=None, pieza=None, salida=None, hsv=None,
                     selftest=False):
    """Comando de xv2/xv2_importar.py (personaje completo, catálogo CaC, pieza suelta o --selftest)."""
    if not script or not os.path.isfile(script):
        return []
    args = []
    if selftest:
        args.append("--selftest")
    elif cac:
        args.append("--cac")
    elif pieza:
        args += ["--pieza", pieza]
    else:
        args.append(personaje or "GOK")
    if not selftest:
        for flag, val in (("--sobre", sobre), ("--forma", forma), ("--mods", mods), ("--us", us), ("--cpk", cpk),
                          ("--trabajo", trabajo), ("--respaldo", respaldo), ("--plantilla", plantilla),
                          ("--textura", textura), ("--lod", lod), ("--traje", traje), ("--bin-plano", bin_plano),
                          ("--juego", juego), ("--raza", raza), ("--salida", salida), ("--hsv", hsv)):
            if val is not None and str(val).strip() != "":
                args += [flag, str(val)]
        if cola:
            args.append("--cola")
        if not cac and not pieza and sobre is None:
            raise ValueError("Indica --sobre con el ID de B3 (0 Goku, 7 Vegeta, 11 Piccolo).")
    return _argv(script, args, python)


def cmd_xv2_verificar(script, bin_path, informe=None, python=None):
    if not script or not os.path.isfile(script):
        return []
    if not bin_path:
        raise ValueError("Elige el bin #AMB de Budokai 3 que quieres verificar.")
    return _argv(script, [bin_path] + ([informe] if informe else []), python)


def cmd_xv2_cac(script_importar, python=None, juego=None, raza="HUM", cpk=None):
    """Prepara el catálogo local de piezas CaC (xv2_importar.py --cac usa xv2/xv2_cac.py por dentro)."""
    if not juego:
        raise ValueError("Elige la carpeta del juego B3 para --cac.")
    return cmd_xv2_importar(script_importar, python, cac=True, juego=juego, raza=raza or "HUM", cpk=cpk)


def cmd_retratos_pack(script, accion=None, nombre=None, python=None):
    if not script or not os.path.isfile(script):
        return []
    if accion == "buscar" and nombre:
        return _argv(script, ["buscar", nombre], python)
    if accion == "prueba":
        return _argv(script, ["--prueba"], python)
    return _argv(script, [], python)


def cmd_retratos_expresiones(script, personaje=None, expresion=None, hoja=False, catalogo=False, python=None):
    """Comando de retratos_expresiones_b3hd.py (catalogo | generar --hoja | generar --personaje X --expresion Y)."""
    if not script or not os.path.isfile(script):
        return []
    if catalogo:
        return _argv(script, ["catalogo"], python)
    if hoja:
        args = ["generar"]
        if personaje:
            args += ["--personaje", personaje]
        if expresion:
            if expresion not in EXPRESIONES_RETRATO + ("todas",):
                raise ValueError("Expresión no válida: usa %s o todas." % ", ".join(EXPRESIONES_RETRATO))
            args += ["--expresion", expresion]
        args.append("--hoja")
        return _argv(script, args, python)
    if not personaje:
        raise ValueError("Escribe o elige el personaje del retrato.")
    if expresion not in EXPRESIONES_RETRATO:
        raise ValueError("Expresión no válida: usa %s." % ", ".join(EXPRESIONES_RETRATO))
    return _argv(script, ["generar", "--personaje", personaje, "--expresion", expresion], python)


def cmd_validador(nombre, python=None, base=None, raiz=None, **kw):
    """Comando CLI de uno de los validadores del proyecto; [] si el script no existe."""
    t = rutas_componentes(base, raiz)
    if nombre in ("validar_roster", "roster"):
        script = t["validar_roster"]
        mods_dir = kw.get("mods")
        if not mods_dir:
            raise ValueError("Falta la carpeta de mods.")
        return _argv(script, [mods_dir], python)
    if nombre in ("validar_musica", "musica"):
        script = t["validar_musica"]
        rutas = kw.get("rutas")
        if not rutas:
            raise ValueError("Falta la carpeta o el mod con musica.afs.")
        if isinstance(rutas, str):
            rutas = [rutas]
        return _argv(script, list(rutas), python)
    if nombre in ("another_road_lint", "another_road"):
        return _argv(t["another_road_lint"], [], python)
    if nombre in ("cine_gramatica", "cine"):
        script = t["cine_gramatica"]
        accion = kw.get("accion") or "validar"
        if accion == "camara":
            if not kw.get("bin"):
                raise ValueError("Falta la cámara (camara.bin o xml_camara.bin).")
            return _argv(script, ["camara", kw["bin"]], python)
        fuentes = kw.get("mods_fuente") or kw.get("carpeta")
        if not fuentes:
            raise ValueError("Falta la carpeta del mod con moveset/heroes.sdb o xml_camara.bin.")
        if isinstance(fuentes, str):
            fuentes = [fuentes]
        args = ["validar"] + list(fuentes)
        for flag, key in (("--mods", "mods"), ("--ref-anm", "ref_anm"), ("--json", "json")):
            if kw.get(key):
                args += [flag, kw[key]]
        for acc in kw.get("accesorio") or []:
            args += ["--accesorio", acc]
        return _argv(script, args, python)
    if nombre in ("calibrar_postura", "calibrar"):
        script = t["calibrar_postura"]
        accion = kw.get("accion") or "medir"
        if accion not in ("medir", "aplicar"):
            raise ValueError("Acción de calibración no válida: %s" % accion)
        modelo, bancos = kw.get("modelo"), kw.get("bancos") or kw.get("banco")
        if not modelo or not bancos:
            raise ValueError("Falta el modelo .bin o el banco anm/xml.")
        if isinstance(bancos, str):
            bancos = [bancos]
        args = [accion, modelo] + list(bancos)
        for flag, key in (("--id", "id"), ("--us", "us"), ("--ref-modelo", "ref_modelo"),
                          ("--ref-anm", "ref_anm"), ("--umbral", "umbral"), ("--salida", "salida")):
            if kw.get(key) is not None and str(kw.get(key)).strip() != "":
                args += [flag, str(kw[key])]
        if accion == "aplicar" and not kw.get("salida"):
            raise ValueError("Para aplicar la calibración indica la carpeta de salida.")
        return _argv(script, args, python)
    if nombre in ("xv2_verificar", "xv2"):
        script = t["xv2_verificar"]
        return cmd_xv2_verificar(script, kw.get("bin"), kw.get("informe"), python)
    raise ValueError("Validador desconocido: %s" % nombre)


def _validadores_contextuales(carpeta, mods_dir, ingles, t):
    """Valida con los validadores nuevos solo si el mod trae lo que cada uno entiende."""
    out = []
    mv = os.path.join(carpeta, "moveset")
    tiene_definitiva = False
    if os.path.isdir(mv):
        try:
            tiene_definitiva = (os.path.isfile(os.path.join(mv, "xml_camara.bin")) or
                                any(f.lower().startswith("heroes") and f.lower().endswith(".sdb")
                                    for f in os.listdir(mv)))
        except OSError:
            tiene_definitiva = False
    if tiene_definitiva:
        rc, filas, _txt = ejecutar_validador("cine_gramatica", mods_fuente=[carpeta], mods=mods_dir,
                                             ingles=ingles, timeout=180)
        for nivel, msg, det in filas:
            if nivel != "ok" or rc != 0:
                out.append((nivel, msg, "cine_gramatica: %s" % (det or os.path.basename(carpeta))))
    if os.path.isfile(os.path.join(carpeta, "musica.afs")):
        rc, filas, _txt = ejecutar_validador("validar_musica", rutas=[carpeta], ingles=ingles, timeout=120)
        for nivel, msg, det in filas:
            if nivel != "ok":
                out.append((nivel, msg, "validar_musica: %s" % (det or os.path.basename(carpeta))))
    return out


def _ultimo_json(texto):
    """Último objeto/lista JSON de la salida de una herramienta (o None)."""
    for ln in reversed((texto or "").splitlines()):
        ln = ln.strip()
        if ln.startswith(("{", "[")):
            try:
                return json.loads(ln)
            except ValueError:
                continue
    try:
        return json.loads(texto)
    except (ValueError, TypeError):
        return None


def parsear_salida_fabrica(texto, rc=0, ingles=False):
    """Filas (nivel, mensaje, detalle) de la salida JSON de fabrica_sdbh (v1/v2)."""
    t = _t(ingles)
    datos = _ultimo_json(texto)
    out = []

    def una(d):
        if not isinstance(d, dict):
            return
        estado = str(d.get("estado", "")).upper()
        if estado == "PASS":
            extra = []
            if d.get("paquete"):
                extra.append("paquete=%s" % d["paquete"])
            if d.get("fisica") is not None:
                extra.append("fila física=%s" % d["fisica"])
            if d.get("disabled") is not None:
                extra.append(".disabled=%s" % d["disabled"])
            if d.get("sha1"):
                extra.append("sha1=%s" % str(d["sha1"])[:12])
            if d.get("formas") is not None and not d.get("paquete"):
                extra.append("formas=%s" % d["formas"])
            if d.get("receta"):
                extra.append("receta=%s" % os.path.basename(str(d["receta"])))
            out.append(("ok", t("Fábrica: PASS", "Factory: PASS"), " | ".join(extra)))
        elif estado:
            cod = d.get("codigo") or ""
            campo = d.get("campo") or ""
            pista = d.get("pista") or ""
            det = " ".join(x for x in (cod, campo, pista) if x)
            out.append(("error", t("Fábrica: %s%s", "Factory: %s%s") % (
                estado, (" (%s)" % cod) if cod else ""), det))

    if isinstance(datos, dict):
        if isinstance(datos.get("resultados"), list):
            for r in datos["resultados"]:
                una(r)
            if not out:
                out.append((("ok" if rc == 0 else "error"), t("Fábrica: %s", "Factory: %s") % datos.get("estado", ""),
                            ""))
        else:
            una(datos)
    if not out:
        lvl = "ok" if rc == 0 else "error"
        msg = (texto or "").strip().splitlines()
        out.append((lvl, t("Fábrica: sin salida JSON", "Factory: no JSON output"), msg[-1] if msg else ""))
    return out


def parsear_salida_validador(nombre, texto, rc=0, ingles=False):
    """Convierte la salida de un validador en filas estructuradas (nivel, mensaje, detalle)."""
    t = _t(ingles)
    texto = texto or ""
    lineas = [ln.rstrip("\r") for ln in texto.splitlines()]
    out = []

    def anota(nivel, msg, det=""):
        out.append((nivel, msg, det))

    if nombre in ("validar_roster", "roster", "validar_musica", "musica"):
        for ln in lineas:
            s = ln.strip()
            if not s:
                continue
            m = re.match(r"^(FALLO|AVISO|OK)\s+(.*)$", s)
            if m:
                nivel = {"FALLO": "error", "AVISO": "aviso", "OK": "ok"}[m.group(1)]
                anota(nivel, m.group(2), nombre)
            elif re.match(r"^\d+\s+(personajes|packs),", s):
                anota("ok" if rc == 0 else "aviso", s, nombre)
        if not out:
            anota("ok" if rc == 0 else "error", t("Sin fallos.", "No failures.") if rc == 0 else
                  (lineas[-1].strip() if lineas and lineas[-1].strip() else t("No se pudo ejecutar.", "Could not run.")),
                  nombre)
        return out
    if nombre in ("cine_gramatica", "cine"):
        pendiente = ""
        for ln in lineas:
            s = ln.strip()
            if not s:
                continue
            if s.startswith("=="):
                pendiente = s[2:].strip()
                continue
            if re.match(r"^(FALLO|AVISO)\s", s):
                nivel = "error" if s.startswith("FALLO") else "aviso"
                anota(nivel, s, pendiente)
            elif s.startswith("NO PASA"):
                anota("error", s, pendiente)
            elif s.startswith("PASA"):
                anota("ok", s, pendiente)
            elif s.startswith("ERROR:"):
                anota("error", s, pendiente)
        if not out:
            anota("ok" if rc == 0 else "error", t("Gramática correcta.", "Grammar OK.") if rc == 0 else
                  (lineas[-1].strip() if lineas and lineas[-1].strip() else t("No se pudo validar.", "Could not validate.")),
                  "")
        return out
    if nombre in ("calibrar_postura", "calibrar"):
        if rc == 0:
            resumen = [ln.strip() for ln in lineas if ln.strip()]
            anota("ok", t("Postura dentro de la tolerancia.", "Posture within tolerance."),
                  " | ".join(resumen[:4]))
        else:
            det = " | ".join(ln.strip() for ln in lineas if ln.strip())[-400:]
            anota("error", t("No se pudo calibrar la postura.", "Could not calibrate the posture."), det)
        return out
    if nombre in ("another_road_lint", "another_road"):
        for ln in lineas:
            s = ln.strip()
            if s.startswith("OK "):
                anota("ok", s, "another_road_lint")
            elif s.startswith("ERROR") or s.startswith("FALLO"):
                anota("error", s, "another_road_lint")
        if not out:
            anota("ok" if rc == 0 else "error", t("Another Road: OK", "Another Road: OK") if rc == 0 else
                  (lineas[-1].strip() if lineas and lineas[-1].strip() else "Another Road: error"), "")
        return out
    if nombre in ("xv2_verificar", "xv2"):
        datos = _ultimo_json(texto)
        if isinstance(datos, dict) and "ok" in datos:
            if datos.get("ok"):
                c = datos.get("conteos") or {}
                det = ", ".join("%s=%s" % (k, v) for k, v in sorted(c.items()))
                anota("ok", t("Bin XV2 válido (draw_oracle + skin_slots + bind).",
                              "XV2 bin valid (draw_oracle + skin_slots + bind)."), det or str(datos.get("bin", "")))
            else:
                for e in datos.get("errores") or [t("Verificación fallida.", "Verification failed.")]:
                    anota("error", str(e), str(datos.get("bin", "")))
            return out
        if not out:
            anota("ok" if rc == 0 else "error", t("Bin XV2 válido.", "XV2 bin valid.") if rc == 0 else
                  (lineas[-1].strip() if lineas and lineas[-1].strip() else t("Verificación fallida.",
                                                                              "Verification failed.")), "")
        return out
    if nombre in ("fabrica", "fabrica_sdbh", "fabrica_sdbh_v2"):
        return parsear_salida_fabrica(texto, rc, ingles)
    if rc == 0:
        anota("ok", lineas[-1].strip() if lineas and lineas[-1].strip() else t("Hecho.", "Done."), "")
    else:
        anota("error", lineas[-1].strip() if lineas and lineas[-1].strip() else t("Fallo.", "Failed."), "")
    return out


def _run_cmd(cmd, cwd=None, timeout=300):
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace", cwd=cwd,
                           timeout=timeout, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        return p.returncode, (p.stdout or "") + (p.stderr or "")
    except (OSError, subprocess.SubprocessError) as ex:
        return -1, str(ex)


def ejecutar_validador(nombre, base=None, raiz=None, timeout=300, ingles=False, python=None, **kw):
    """Ejecuta un validador por CLI y devuelve (rc, filas, texto). Nunca lanza por script ausente."""
    try:
        cmd = cmd_validador(nombre, python=python, base=base, raiz=raiz, **kw)
    except ValueError as ex:
        return -2, [("aviso", str(ex), nombre)], str(ex)
    if not cmd:
        return -1, [("aviso", "No está disponible %s en este Kit." % nombre, nombre)], ""
    rc, texto = _run_cmd(cmd, timeout=timeout)
    return rc, parsear_salida_validador(nombre, texto, rc, ingles), texto


def validar_proyecto(mods_dir=None, us=None, carpetas=None, bin_xv2=None, base=None, raiz=None, ingles=False,
                     timeout=300):
    """Validación consolidada: roster, música, Another Road y escenas de definitiva de los mods."""
    t = rutas_componentes(base, raiz)
    out = []

    def añade(fuente, filas):
        for nivel, msg, det in filas:
            out.append((fuente, nivel, msg, det))

    if mods_dir and os.path.isdir(mods_dir):
        if os.path.isfile(t["validar_roster"]):
            añade("validar_roster.py", ejecutar_validador("validar_roster", base=base, raiz=raiz, mods=mods_dir,
                                                          ingles=ingles, timeout=timeout)[1])
        if os.path.isfile(t["validar_musica"]):
            tiene_musica = os.path.isfile(os.path.join(mods_dir, "musica.afs"))
            if not tiene_musica:
                try:
                    for n in os.listdir(mods_dir):
                        if os.path.isfile(os.path.join(mods_dir, n, "musica.afs")):
                            tiene_musica = True
                            break
                except OSError:
                    pass
            if tiene_musica:
                añade("validar_musica.py", ejecutar_validador("validar_musica", base=base, raiz=raiz, rutas=[mods_dir],
                                                              ingles=ingles, timeout=timeout)[1])
            else:
                out.append(("validar_musica.py", "ok", "Sin packs de música (nada que revisar).",
                            "musica.afs"))
    if os.path.isfile(t["another_road_lint"]) and os.path.isdir(t["another_road_dir"]):
        añade("another_road_lint.py", ejecutar_validador("another_road_lint", base=base, raiz=raiz, ingles=ingles,
                                                         timeout=timeout)[1])
    # Escenas de definitiva: solo si se indican carpetas o si hay mods con heroes.sdb/xml_camara.bin
    if os.path.isfile(t["cine_gramatica"]):
        lista = list(carpetas or [])
        if not lista and mods_dir and os.path.isdir(mods_dir):
            try:
                for n in sorted(os.listdir(mods_dir), key=str.lower):
                    d = os.path.join(mods_dir, n)
                    if not os.path.isdir(d):
                        continue
                    mv = os.path.join(d, "moveset")
                    if (os.path.isfile(os.path.join(mv, "heroes.sdb")) or
                            os.path.isfile(os.path.join(mv, "xml_camara.bin"))):
                        lista.append(d)
            except OSError:
                pass
        if lista:
            for d in lista:
                añade("cine_gramatica.py", ejecutar_validador(
                    "cine_gramatica", base=base, raiz=raiz, mods_fuente=[d], mods=mods_dir, ingles=ingles,
                    timeout=timeout)[1])
    if bin_xv2 and os.path.isfile(t["xv2_verificar"]):
        añade("xv2_verificar.py", ejecutar_validador("xv2_verificar", base=base, raiz=raiz, bin=bin_xv2,
                                                     ingles=ingles, timeout=timeout)[1])
    return out


def herramientas_extra(raiz=None):
    """Herramientas nuevas fuera de las carpetas que escanea el Modo experto (xv2/, tools/)."""
    raiz = os.path.abspath(raiz or RAIZ)
    return [
        {"nombre": "another_road_lint.py", "ruta": os.path.join(raiz, "tools", "another_road_lint.py"),
         "es": "Valida las campañas de Another Road (TOML, referencias y atlas) sin abrir el juego.",
         "en": "Validates the Another Road campaigns (TOML, references and atlas) without opening the game."},
        {"nombre": "xv2_importar.py", "ruta": os.path.join(raiz, "mod center hd", "xv2", "xv2_importar.py"),
         "es": "Importador Xenoverse 2 → B3 HD (uso local con tu copia de XV2; no distribuir).",
         "en": "Xenoverse 2 → B3 HD importer (local use with your own XV2 copy; do not distribute)."},
        {"nombre": "xv2_verificar.py", "ruta": os.path.join(raiz, "mod center hd", "xv2", "xv2_verificar.py"),
         "es": "Verifica un bin #AMB convertido de Xenoverse 2 (draw_oracle, skin_slots y bind).",
         "en": "Checks a converted Xenoverse 2 #AMB bin (draw_oracle, skin_slots and bind)."},
        {"nombre": "xv2_cac.py", "ruta": os.path.join(raiz, "mod center hd", "xv2", "xv2_cac.py"),
         "es": "Módulo del catálogo local de piezas CaC (xv2_importar.py --cac lo usa por dentro).",
         "en": "Local CaC piece catalogue module (used by xv2_importar.py --cac)."},
    ]


def metas_validadores():
    """{nombre_script: (categoria, descripción es, descripción en)} para el Modo experto."""
    return {
        "cine_gramatica.py": ("validacion", "Valida la gramática de las definitivas (planos, A7, daños y giros).",
                              "Validates ultimate grammar (shots, A7, damage and turns)."),
        "calibrar_postura.py": ("validacion", "Mide o aplica la altura de la guardia contra Goku HD.",
                                "Measures or applies guard height against HD Goku."),
        "validar_roster.py": ("validacion", "Valida el roster extendido: plazas, colisiones, límites y _roster.",
                              "Validates the extended roster: slots, collisions, limits and _roster."),
        "validar_musica.py": ("validacion", "Valida packs de música propia (musica.afs ADX + pistas.txt).",
                              "Validates custom music packs (ADX musica.afs + pistas.txt)."),
        "another_road_lint.py": ("validacion", "Revisa las campañas de Another Road (TOML, referencias y atlas).",
                                 "Checks the Another Road campaigns (TOML, references and atlas)."),
        "xv2_importar.py": ("validacion", "Importa modelos de Xenoverse 2 (uso local, solo lectura, no distribuir).",
                            "Imports Xenoverse 2 models (local use, read-only, do not distribute)."),
        "xv2_verificar.py": ("validacion", "Verifica un bin convertido de Xenoverse 2 (draw_oracle + skin + bind).",
                             "Checks a converted Xenoverse 2 bin (draw_oracle + skin + bind)."),
        "xv2_cac.py": ("biblioteca", "Catálogo local de piezas CaC de Xenoverse 2 (lo usa xv2_importar.py --cac).",
                       "Local Xenoverse 2 CaC piece catalogue (used by xv2_importar.py --cac)."),
        "fabrica_sdbh.py": ("validacion", "Fábrica SDBH v1: borradores, construir, validar y lote offline.",
                            "SDBH Factory v1: drafts, build, validate and offline batches."),
        "fabrica_sdbh_v2.py": ("validacion", "Fábrica SDBH v2: altura canónica, director, moveset y biblia.",
                               "SDBH Factory v2: canonical height, director, moveset and bible."),
        "retratos_expresiones_b3hd.py": ("campanas", "Retratos de diálogo 1082×1060 con 5 expresiones (encuadre 541×530).",
                                         "1082×1060 dialogue portraits with 5 expressions (541×530 framing)."),
    }


def main(argv=None):
    import argparse  # noqa: PLC0415
    ap = argparse.ArgumentParser(description="Validar un mod (todo de una vez)")
    ap.add_argument("carpeta", nargs="?", default=None)
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--mods", default=None, help="carpeta mods (por defecto, la que contiene el mod)")
    ap.add_argument("--us", default=None)
    ap.add_argument("--en", action="store_true")
    ap.add_argument("--idioma-arte", choices=_IDIOMAS_ARTE, help="idioma del informe sobre el arte del personaje")
    ap.add_argument("--rapido", action="store_true", help="sin huesos, recetas ni plazas")
    ap.add_argument("--listar-validadores", action="store_true", help="muestra los validadores disponibles")
    ap.add_argument("--proyecto", action="store_true", help="validación consolidada del entorno")
    ap.add_argument("--xv2-bin", default=None, help="bin XV2 a verificar en --proyecto")
    a = ap.parse_args(argv)
    try:
        sys.stdout.reconfigure(encoding="utf-8")
    except (AttributeError, ValueError):
        pass
    if a.listar_validadores:
        datos = detectar_componentes()
        filas = [{"id": k, "disponible": bool(datos.get(k)), "ruta": ruta_componente(k)}
                 for k, _es, _en in VALIDACIONES]
        print(json.dumps(filas, ensure_ascii=False, indent=1))
        return 0
    if a.proyecto:
        us = a.us
        if not us:
            try:
                from kit import base  # noqa: PLC0415
                us = base.find_us()
            except Exception:  # noqa: BLE001
                us = None
        r = validar_proyecto(a.mods, us, bin_xv2=a.xv2_bin, ingles=a.en)
        if a.json:
            print(json.dumps([{"fuente": f, "nivel": n, "mensaje": m, "detalle": d} for f, n, m, d in r],
                             ensure_ascii=False, indent=1))
        else:
            marca = {"error": "✕", "aviso": "⚠", "ok": "✓"}
            for f, n, m, d in r:
                print("%s [%s] %s%s" % (marca.get(n, "·"), f, m, ("   [%s]" % d) if d else ""))
        return 1 if any(n == "error" for _f, n, _m, _d in r) else 0
    if not a.carpeta:
        ap.error("falta la carpeta del mod (o usa --proyecto / --listar-validadores)")
    us = a.us
    if not us and not a.rapido:
        try:
            from kit import base  # noqa: PLC0415
            us = base.find_us()
        except Exception:  # noqa: BLE001
            us = None
    r = validar(a.carpeta, a.mods, us, a.en, not a.rapido, idioma_arte=a.idioma_arte)
    if a.json:
        print(json.dumps([{"nivel": n, "mensaje": m, "detalle": d} for n, m, d in r], ensure_ascii=False, indent=1))
    else:
        marca = {"error": "✕", "aviso": "⚠", "ok": "✓"}
        for n, m, d in r:
            print("%s %s%s" % (marca.get(n, "·"), m, ("   [%s]" % d) if d else ""))
    return 1 if any(n == "error" for n, _m, _d in r) else 0


if __name__ == "__main__":
    sys.exit(main())
