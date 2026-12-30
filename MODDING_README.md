# DBZ Budokai 3 HD Collection: mods y Kit de Modding

## Qué trae cada descarga

- **El juego** (`DBZ-Budokai-3-HD-Collection-v1.5.8.zip`): el lanzador, con las pestañas **Mods**, **Modelos**
  y **Texturas**, y Python portátil.
- **El Kit de Modding** (`DBZ3HD-1.5.8-Kit-Modding.zip`, aparte): asistentes para crear personajes, trajes, golpes,
  cápsulas, voces y escenarios. Extráelo sobre la carpeta del juego ya instalado y abre `DBZ3_ModKit.bat` (o el botón
  **Kit de Modding** de la pestaña Mods). También trae su Python. Empieza por **Comprobar instalación**.
- **Herramientas y datos de conversión** (paquete opcional, desde el lanzador): los conversores para importar de
  Budokai 1 y 2, Infinite World, Shin Budokai y Xenoverse 2 desde tus propias copias. Este paquete también
  incluye los datos para usar la partida completa. [Partida completa y restauración](RELEASE_README.md#partida-completa)

Solo necesitas Python propio (3.11 o posterior, con Tkinter) si no quieres usar el que viene incluido; en ese caso
ejecuta una vez `instalar_requisitos.bat`.

## Modelos y Texturas desde el lanzador

1. Ejecuta `dbz3.exe` y ve a la pestaña **Modelos** o **Texturas**.
2. Elige el personaje de origen y la casilla de destino.
3. Pulsa el botón. El mod se crea en `mods/` y se activa solo.

## Instalar un mod descargado

Cada mod es una carpeta dentro de `mods/`, junto a `dbz3.exe`, con su `manifest.txt`:

```
mods/
└── mi_mod/
    ├── manifest.txt          # nombre, descripción, autor...
    ├── .disabled             # si existe, el mod está desactivado
    └── us/
        └── data_cmn.afs/
            └── 327/
                └── geom.bin  # sustituye una entrada del AFS
```

1. En la pestaña **Mods**, pulsa **Abrir carpeta de mods**.
2. Copia ahí la carpeta del mod, o descomprime su ZIP.
3. El lanzador lo muestra en la lista; actívalo con su casilla.

Los mods de música sustituyen archivos completos: `mods/<mod>/us/adx_usa.afs`, `us/opening.sfd`, etc.

## Personajes nuevos

El lanzador pone los personajes nuevos en casillas propias. Puedes crearlos o importarlos con el Kit.
Para desactivar uno, desmárcalo en la lista de instalados.

## Guías

- [Guía rápida del Kit](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/blob/master/docs/02_mods/KIT_GUIA_RAPIDA.md)
- [Alcance y límites del Kit](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/blob/master/docs/jugador/KIT_DE_MODDING.md)
