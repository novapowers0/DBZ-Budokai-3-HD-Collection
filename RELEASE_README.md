# DBZ Budokai 3 HD Collection · Guía de la 1.5.8.1

[Instalar](#instalar-en-windows) · [Actualizar](#actualizar) · [What-If y mods](#what-if-y-mods) · [Partida completa](#partida-completa) · [Kit](#kit-de-modding) · [English](#english)

Necesitas tu propia copia de *Dragon Ball Z: Budokai 3 HD Collection* para Xbox 360. El port admite las versiones USA y europea.

## Instalar en Windows

1. En **Assets**, elige `DBZ-Budokai-3-HD-Collection-v1.5.8.1.zip` y extrae el ZIP entero a una carpeta donde puedas guardar archivos. [Descargas](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/releases/latest)
2. Abre `dbz3.exe` y selecciona los datos de tu copia.

   | Si tienes… | Qué hacer |
   | --- | --- |
   | La ISO completa de Xbox 360 | Selecciona la ISO. Puede conservar el menú de la colección. |
   | Los datos extraídos | Deja juntos el ejecutable de Budokai 3 y su carpeta `us/` o `eu/` de la misma región, junto a `dbz3.exe` o dentro de `assets/`. |
   | La carpeta `DBZ3/` del disco | Selecciónala con sus archivos y nombres originales. |

3. Pulsa **JUGAR**. Si un modo pide datos de PS2, elige la ISO de tu copia del disco en **Juego → Elegir ISO**. [Archivos compatibles](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/blob/master/baserom.md)

Si tienes las dos ediciones en la misma carpeta, conserva `us/` y `eu/` con sus ejecutables respectivos, por ejemplo `default.xex` de USA y `yae3_xenon_eu.xex` de Europa. Elige la región antes de pulsar **JUGAR**. En Windows, el lanzador vuelve a abrirse si necesita cambiar de ejecutable. En Linux o Mac, guarda los ajustes y vuelve a abrirlo si te lo pide.

Consulta **Assets** para Linux amd64 (**beta**, Vulkan) y Mac con Apple Silicon (**experimental**). La descarga integrada de **Nova’s Mods** requiere Windows. Los archivos **Source code** sirven para compilar. [Guía de Linux](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/blob/master/docs/LINUX.md)

Durante el juego, **F1** abre los ajustes rápidos y **F3** muestra los FPS.

## Actualizar

1. Cierra el juego y el lanzador. Copia a una carpeta de respaldo `dbz3_user.toml`, `mods/` y la carpeta de datos de usuario que indica el lanzador.
2. Extrae el ZIP entero sobre el juego instalado. Conserva los datos de tu disco y sustituye juntos el ejecutable, las DLL y los demás archivos del paquete. Si usas el Kit, extrae después el ZIP del Kit de la misma versión.
3. En el primer arranque, los ajustes incluidos en la migración solo cambian si seguían en su valor de serie antiguo. Los archivos obsoletos de la lista pasan a `_respaldo_actualizacion/`. Guarda también tu copia manual.

Si te quedaste en el combate 5 de **Misión 100**, vuelve a intentarlo con Super Buu. Al entrar Raditz, el marcador y la voz cambian con él. Derrotarlo ya no activa la reaparición de un Saibaman.

## What-If y mods

1. Abre **Nova’s Mods** en el lanzador. Para usar el catálogo privado necesitas acceso autorizado. Si ya tienes tu archivo de acceso, coloca `novas_mods.key` junto a `dbz3.exe` y pulsa **Reintentar**. El ZIP del juego no incluye ese archivo.
2. Con **Historias extra** activado, entra en **Universo Dragón → What-If**. Si aparece **Preparando**, deja el juego abierto. Puede tardar unos minutos. Si vuelves a abrir el juego antes de que termine, espera a que se complete la preparación. Cuando aparezca **Reinicia el juego**, guarda tu progreso, cierra el juego y vuelve a abrirlo.
3. Para jugar con **Gohan del Futuro**, abre el catálogo de un personaje y cambia al de Gohan del Futuro con **LB/RB**. En **La mano en la nuca**, elige **Descargar** para obtener el personaje y los trajes que te falten o **Activar** si estaban desactivados. Reinicia cuando se indique y vuelve a la historia.
4. Si se corta la conexión, comprueba el acceso y pulsa **Reintentar**. Desde **Mods** puedes revisar lo instalado. Guarda dentro de la historia antes de salir para continuarla la próxima vez.

**Gohan del Futuro en combate.** El conjunto Original incluye Super Saiyan y Super Saiyan 2. Para alcanzar Potencial liberado, equipa también su cápsula y reúne seis barras de ki. Los tres trajes adicionales se descargan con el personaje y se desbloquean al avanzar en su historia.

## Partida completa

> [!WARNING]
> **Usar la partida completa sustituye tu progreso del Budokai 3 original** en USA y Europa. Abre personajes, trajes, cápsulas y modos. El lanzador guarda una copia antes. Se conserva el progreso de Héroe y Tag Team. En Héroe solo se desbloquean los premios de la colección para jugar sin conexión.

1. Abre **Inicio → Partida al 100%**, junto a **JUGAR**. El ZIP incluye los dos archivos necesarios. Si faltan, cierra el juego y extrae de nuevo la carpeta `mods_nativos/partida_100` junto al ejecutable, conservando esa estructura.
2. Con el juego y las demás ventanas de `dbz3.exe` cerrados, lee el aviso y pulsa **Sí, usar la partida completa**.
3. Para volver atrás, abre **Partida al 100% → Restaurar mi partida** y confirma. Vuelves a la partida de Budokai 3 anterior al último desbloqueo, incluso si entonces todavía no tenías guardado. La partida que tenías justo antes de restaurar se guarda aparte.

Si se interrumpe el cambio, pulsa **Restaurar mi partida** antes de volver a desbloquear. Ese botón recupera la copia previa al desbloqueo de Budokai 3. La colección de Héroe sigue abierta y las copias manuales se recuperan aparte. [Detalles de los respaldos](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/blob/master/docs/09_mods_nativos.md)

## Kit de Modding

- Extrae `DBZ3HD-1.5.8-Kit-Modding.zip` sobre el juego instalado. Abre `DBZ3_ModKit.bat` junto a `dbz3.exe` y elige **Comprobar instalación**. Incluye Python portátil. [Guía rápida](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/blob/master/docs/02_mods/KIT_GUIA_RAPIDA.md)
- Los conversores de Budokai 1 y 2, Shin Budokai e Infinite World van aparte, en **Herramientas y datos de conversión**. Usa datos extraídos si la herramienta necesita leer directamente los archivos de tu disco. Las recetas de Budokai 1 y 2 usan movimientos y cámaras de Budokai 3 HD. Vuelve a crear los mods de Shin Budokai afectados por el fallo de Dragon Rush con el Kit actualizado.
- Para un mod que ya tienes, abre **Mods → Abrir carpeta de mods**, copia ahí su carpeta y actívalo en la lista. Para los mods compatibles con ISO, el lanzador prepara datos locales y conserva la imagen original. [Guía de mods](MODDING_README.md)

**¿No arranca?** Comprueba la región de tu copia y el aviso del lanzador. Si faltan archivos o aparecen versiones mezcladas, vuelve a extraer el ZIP entero. Al informar de un fallo, indica versión, sistema, región y pasos, y adjunta el último registro de `logs/` tras revisarlo. [Incidencias](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/issues)

## English

[Install and update](#install-and-update) · [Complete save](#complete-save) · [Modding Kit](#modding-kit)

### Install and update

1. Download `DBZ-Budokai-3-HD-Collection-v1.5.8.1.zip` under **Assets** and extract the whole ZIP to a writable folder. [Downloads](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/releases/latest)
2. Open `dbz3.exe`. Select the full Xbox 360 ISO from your own copy, its intact `DBZ3/` folder, or the extracted Budokai 3 executable with matching `us/` or `eu/` data. Keep the executable and its region folder together next to `dbz3.exe` or inside `assets/`. Press **PLAY**. For PS2 modes that require disc data, use **Game → Choose ISO**. [Required files](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/blob/master/baserom.md)
3. When updating, close the game and launcher. Back up `dbz3_user.toml`, the user data folder shown in the launcher and `mods/`. Extract the whole new ZIP over your installation to update the executable and DLLs together. Keep your own disc data. Listed settings move to new defaults only if they still match the old defaults. Listed obsolete files move to `_respaldo_actualizacion/`.

If both editions share a folder, keep `us/` and `eu/` alongside their respective executables, for example the US `default.xex` and the European `yae3_xenon_eu.xex`. Select the region before pressing **PLAY**. On Windows the launcher restarts when switching executables. On Linux or Mac, save your settings and reopen it if prompted.

Check **Assets** for Linux amd64 (**beta**, Vulkan) and Apple Silicon (**experimental**) builds. In-game **Nova’s Mods** downloads require Windows. [Linux guide](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/blob/master/docs/LINUX.md)

In game, **F1** opens quick settings and **F3** shows FPS.

If you got stuck on fight 5 of **Mission 100**, try the fight with Super Buu again. When Raditz tags in, the life counter and voice now switch with him. Defeating him no longer triggers a Saibaman respawn.

### What-If stories and mods

1. Open **Nova’s Mods** in the launcher. The private catalog requires authorized access. If you already have your access file, place `novas_mods.key` next to `dbz3.exe` and choose **Retry**. The game ZIP does not include that file.
2. With **Extra stories** enabled, go to **Dragon Universe → What-If**. If you see **Preparing**, leave the game open for a few minutes. If you reopen the game early, allow the previous session to finish preparing the stories. When it shows **Restart needed**, save your progress, close the game and reopen it.
3. Open a character’s catalog and use **LB/RB** to switch to **Future Gohan**. Select **The Hand on the Nape**. Choose **Download** to get the missing fighter and outfits or **Turn on** if they were disabled. Restart when prompted and return to the story.
4. If the connection drops, check your access and choose **Try again**. You can review your installations under **Mods**. Save in the story before leaving to continue it next time.

**Future Gohan in battle.** The Original skill set includes Super Saiyan and Super Saiyan 2. To reach Potential Unleashed, also equip its capsule and build up six Ki bars. The three extra outfits download with the fighter and unlock as you progress through his story.

### Complete save

> [!WARNING]
> **Using the complete save replaces your original Budokai 3 progress** for US and EU. It unlocks fighters, costumes, capsules and modes. The launcher backs up your save first. Hero and Tag Team progress is preserved. In Hero Mode this only unlocks Collection rewards for offline play.

1. From **Home**, open **100% save** beside **PLAY**. Both files are included in the game ZIP. If either is missing, close the game and extract the `mods_nativos/partida_100` folder again next to the executable, preserving that folder structure.
2. Close the game and any other `dbz3.exe` windows. Read the warning and confirm **Yes, use the complete save**.
3. To go back, select **100% save → Restore my save** and confirm. It restores the Budokai 3 save from before the last unlock, including the case where you had no save. The save you had just before restoring is backed up separately.

If the operation was interrupted, choose **Restore my save** before trying again. This button restores the backup made before unlocking Budokai 3. The Hero Collection stays unlocked and manual backups are recovered separately. [Backup and recovery details](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/blob/master/docs/09_mods_nativos.md)

### Modding Kit

Extract `DBZ3HD-1.5.8-Kit-Modding.zip` over the installed game. Open `DBZ3_ModKit.bat` beside `dbz3.exe` and start with the installation check. The Kit includes portable Python. Converters for other games are in **Conversion tools and data**. Use extracted data with tools that need direct access to your disc files. [Modding Kit quick guide](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/blob/master/docs/02_mods/KIT_GUIA_RAPIDA_EN.md)

## Créditos y apoyo / Credits and support

- **🇮🇹⚠ 𝐒𝐏𝐈𝐃𝐄𝐑 ⚠🇮🇹**, por la decompilación de *Infinite World* utilizada para portar la campaña.
- **@ArielPVB**, la comunidad de modding de Budokai, ReXGlue SDK y DBZ Burst Limit Recompiled. [Créditos completos / Full credits](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection)
- [Ko-fi](https://ko-fi.com/novapowers) (opcional / optional).

Copyright (c) 2026 **NovaPowers** · [Licencia MIT / MIT License](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/blob/master/LICENSE). Proyecto no oficial, sin ánimo de lucro, de investigación y preservación.
