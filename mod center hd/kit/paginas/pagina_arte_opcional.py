# -*- coding: utf-8 -*-
"""Arte opcional (la pantalla la construye kit/pagina_arte.py). Sacado tal cual de modkit_gui.py (KIT-05).

Añade al final de la pantalla el panel de retratos y campañas: selector de retratos_pack.py, generador
multi-expresión retratos_expresiones_b3hd.py (1082×1060, encuadre 541×530) y validación
tools/another_road_lint.py (con detección dinámica: si falta un script se muestra deshabilitado)."""
from __future__ import annotations

from kit import nucleo, pagina_arte
from kit.nucleo import Page


class ArtePage(Page):
    key = "arte"

    def build(self):
        self.arte = pagina_arte.PaginaArte(self, nucleo.G)
        # Retratos del pack, generador de expresiones B3 HD y validación de Another Road en la misma pantalla
        try:
            from kit.paginas import pagina_historias  # noqa: PLC0415
            sf = next((w for w in self.winfo_children() if isinstance(w, nucleo.ScrollFrame)), None)
            target = sf.inner if sf is not None else self
            self.retr_panel = pagina_historias._panel_retratos(target, self, compact=True, con_card=True)
        except Exception:  # noqa: BLE001  (sin piezas nuevas, la pantalla de arte sigue funcionando)
            self.retr_panel = None

    def on_show(self):
        self.arte.refrescar()
