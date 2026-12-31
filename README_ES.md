<p align="center"><img src="docs/logo.png" alt="Dragon Ball Z Budokai 3 HD Recomp" width="480"></p>

# DBZ Budokai 3 HD Collection

<p align="center"><strong>Windows x64 · Historias What-If · Kit de Modding</strong></p>

[English](README.md) · Español

Un port nativo de *Dragon Ball Z: Budokai 3 HD Collection* (Xbox 360), hecho con el [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk). Recompila de forma estática el código PowerPC original y añade un launcher, un sistema de mods y nuevas formas de jugar. Necesitas tu propia copia legal del juego original; sus archivos no se incluyen.

**[Descargar](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/releases/latest)** · [Instalar](#instalar-y-actualizar) · [Partida completa](#partida-completa) · [Novedades de la 1.5.8](RELEASE_NOTES_v1.5.8.md#español)

## Lo más destacado de la 1.5.8

| Juega | Descubre | Crea |
| --- | --- | --- |
| Recorre la rueda clásica de luchadores en local y lleva hasta dos compañeros en Modo Héroe. | Prueba Another Road en Dragon HUB y descarga a Gohan del Futuro desde la historia What-If **La mano en la nuca**. | Usa **Colores de imagen** y **Voces** en el Kit de Modding opcional. |

## Instalar y actualizar

| | Qué hacer |
| --- | --- |
| **Primera vez en Windows** | Extrae el ZIP de Windows entero desde **Assets**. Abre `dbz3.exe`, elige tu ISO de Xbox 360 o tus archivos extraídos de Budokai 3 y pulsa **JUGAR**. |
| **Si ya lo tienes** | Cierra el juego y el lanzador. Respalda partidas, ajustes y mods. Extrae el ZIP entero sobre el juego para actualizar juntos el ejecutable y las DLL. |
| **Linux y Mac** | Consulta **Assets** para las compilaciones de Linux amd64 (**beta**, Vulkan) y Apple Silicon (**experimental**). |

[Disposición de carpetas](RELEASE_README.md#instalar-en-windows) · [Copia antes de actualizar](RELEASE_README.md#actualizar) · [Guía de Linux](docs/LINUX.md)

## Partida completa

En **Inicio**, pulsa **Partida al 100%**, junto a **JUGAR**. Usar la partida completa **sustituye tu progreso del Budokai 3 original**. El lanzador guarda una copia antes. Para recuperarla, abre la misma opción y pulsa **Restaurar mi partida**. Si faltan los datos para desbloquear, instala **Herramientas y datos de conversión** desde **Nova's Mods** cuando estén disponibles. [Guía para desbloquear y restaurar](RELEASE_README.md#partida-completa)

## A qué puedes jugar

Pasa de la última fila del menú principal para abrir **Dragon HUB**. Ahí están **Survivors**, **Dragon Rogue**, **Modo Héroe** y **Tag Team** (todos **beta**), además de **Dragon Tactics**, **Dragon World** e **Infinite World** (**experimentales**). **Another Road** (**beta**) requiere su propia descarga cuando esté disponible en el lanzador. Para jugar **Online** (**beta**), ambos PC necesitan la misma versión. [Guía de modos](docs/jugador/MODOS_Y_RETOS.md) · [Novedades y límites](RELEASE_NOTES_v1.5.8.md#español)

## Mods y Kit de Modding

Abre **Nova’s Mods** en el lanzador para ver las descargas. Si te lo pide, coloca tu archivo de acceso de solo lectura junto a `dbz3.exe`. Desde **Mods** puedes gestionar lo que instales. Para crear los tuyos, extrae el Kit opcional de la 1.5.8 sobre el juego ya instalado y abre `DBZ3_ModKit.bat`. Incluye Python portátil. [Guía rápida del Kit](docs/02_mods/KIT_GUIA_RAPIDA.md)

## Ayuda y documentación

- Si el juego no arranca, comprueba los datos de Budokai 3 y la región. Si faltan archivos o son de distintas versiones, vuelve a extraer el ZIP entero. [Guía de instalación](RELEASE_README.md#instalar-en-windows) · [Archivos compatibles](baserom.md)
- Si comunicas un fallo, indica versión, sistema, región, pasos y adjunta el último registro de `logs/` después de revisarlo. [Incidencias](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/issues)
- Genera el código recompilado en tu equipo desde tu propio `.xex`. [Índice de documentación](docs/README.md) · [Guía de compilación](docs/05_build/COMO_COMPILAR.md) · [Parches de ReXGlue SDK](patches/README.md) · [Historial de cambios](CHANGELOG.md)

## Créditos y apoyo

- **🇮🇹⚠ 𝐒𝐏𝐈𝐃𝐄𝐑 ⚠🇮🇹** — decompilación de *Infinite World*, base del port del mapa, misiones, minijuegos y animaciones.
- **@ArielPVB** — modelos de Guldo, Jeice, Burter, Zarbon (ambas formas), Dodoria y Androide 19 en el pack opcional de personajes.
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) — herramientas de recompilación estática y runtime, derivado de [Xenia](https://xenia.jp).
- [DBZ Burst Limit Recompiled](https://github.com/iExplosiveRage/DBZ-Burst-Limit-Recompiled) de **iExplosiveRage** — inspiración y mejoras del SDK para el menú rápido, el panel de FPS, los ajustes de vídeo en vivo y FSR, adaptadas de la rama `burstlimit` de [iExplosiveRage/rexglue-sdk](https://github.com/iExplosiveRage/rexglue-sdk).
- Comunidad de modding de Budokai — herramientas, listas de referencia, modelos y ports de Infinite World del pack de personajes. **[SSGPrinceVegeta](https://x.com/SSGPrinceVegeta)** — pack de texturas HD.
- [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB) — asignaciones de mandos.
- **NovaPowers** — launcher, sistema de mods y herramientas.

[Apoya el proyecto en Ko-fi](https://ko-fi.com/novapowers). Apoyar es opcional; el port es gratuito.

Copyright (c) 2026 **NovaPowers** · [Licencia MIT](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/blob/master/LICENSE). Proyecto no oficial, sin ánimo de lucro, de investigación y preservación. No está afiliado ni avalado por los titulares de Dragon Ball.
