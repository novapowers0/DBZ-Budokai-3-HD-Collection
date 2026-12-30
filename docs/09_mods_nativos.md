# Mods nativos

Los mods nativos cambian el progreso o el comportamiento del juego. Son una
categoria distinta de los mods AFS de modelos, texturas, audio y movesets.

## Catalogo actual

- **Partida al 100%** instala una partida completa de Xbox 360 y permite recuperar el guardado de Budokai 3 previo al último desbloqueo.
- `Vida infinita` y `Ki infinito`: **sin codigo encontrado**. No aparecen en el
  launcher actual porque no hay un parche validado para este port.

No se aplican offsets de GameShark de PS2 directamente: esos codigos parchean la
memoria MIPS de PS2 y no son offsets del save ni del guest PowerPC.

## Desbloquear todo y restaurar tu partida (jugador)

1. Cierra el juego y las demás ventanas de `dbz3.exe`. En **Inicio**, al lado de **JUGAR**, pulsa **Partida al 100%**. Si faltan los datos, descarga **Herramientas y datos de conversión** desde **Nova's Mods** cuando estén disponibles.
2. Lee el aviso y pulsa **Sí, usar la partida completa**. Se sustituye tu progreso de **Budokai 3 original** (USA o Europa) por un guardado con personajes, trajes, cápsulas y modos desbloqueados. El lanzador guarda una copia antes. Se conserva tu progreso de Héroe y Tag Team. En Héroe solo se desbloquean los premios de la colección para jugar sin conexión.
3. Para volver atrás, abre **Partida al 100% → Restaurar mi partida**. Recuperas el guardado de Budokai 3 anterior al último desbloqueo. Si entonces no había partida, vuelves a ese estado. Antes de restaurar, el lanzador guarda aparte la partida que tenías en ese momento.

Las copias de este proceso están en `respaldos_partida/` dentro de la carpeta de datos de usuario que indica el lanzador. La partida sustituida al restaurar queda en `antes_restaurar/`. El botón recupera la copia del desbloqueo, incluso si el cambio quedó interrumpido. Las copias manuales, las automáticas y la copia de `antes_restaurar/` se recuperan aparte. La colección de Héroe sigue desbloqueada al restaurar.

Si falta espacio o un programa bloquea los archivos, el lanzador avisa. Si el cambio se interrumpió, usa **Restaurar mi partida** antes de volver a desbloquear. Conserva los respaldos antiguos o dañados para su revisión. El lanzador solo restaura respaldos que puede verificar.

## Unlock everything and restore your save (player guide)

1. Close the game and any other `dbz3.exe` windows. From **Home**, open **100% save** beside **PLAY**. If the unlock data is missing, select **Open Nova's Mods** and download **Conversion tools and data** when available.
2. Read the warning and click **Yes, use the complete save**. Your **original Budokai 3 progress** (US or EU) is replaced with a save with fighters, costumes, capsules and modes unlocked. The launcher backs up your save first. Hero and Tag Team progress is preserved. In Hero Mode this only unlocks Collection rewards for offline play.
3. To go back, select **100% save → Restore my save**. It restores the Budokai 3 save from before the last unlock. If you did not have a save, it returns to that state. Before restoring, the launcher backs up your current save separately.

These backups are in `respaldos_partida/` within the user data folder shown by the launcher. The save replaced during restoration is in `antes_restaurar/`. The button restores the backup from before unlocking, even if the operation was interrupted. Manual backups, automatic backups and the backup in `antes_restaurar/` are recovered separately. The Hero Collection stays unlocked after restoring.

The launcher warns when disk space is low or files are locked. If the change was interrupted, choose **Restore my save** before trying again. Keep older or damaged backups for review. The launcher only restores backups it can verify.

## Investigacion Xenia

Xenia Canary mantiene un repositorio separado de parches:

- `xenia-canary/game-patches`
- Formato: `patches/<TITLE_ID> - <nombre>.patch.toml`
- Las entradas contienen escrituras `be8`, `be16`, `be32`, `be64`, `array`,
  `f32`, `f64` o strings en direcciones del guest.

El juego de este proyecto tiene el Title ID `4E4D0856`. La busqueda del
repositorio oficial no contiene ninguna entrada `4E4D0856` ni un parche de
Budokai 3. Las entradas de Dragon Ball encontradas son de *Burst Limit*
(`424107DC`) y no son reutilizables.

El ReXGlue usado por este proyecto tampoco incluye el lector de
`patch.toml` de Xenia Canary. El Xenia original tiene ademas un mecanismo
distinto de parche XEX (`default.xexp`), pero eso no equivale a un cheat y no se
puede copiar directamente al codegen dual de este proyecto.

Por eso `Vida infinita` y `Ki infinito` siguen **sin codigo encontrado** y no se
ofrecen en el launcher. No existe actualmente una instruccion del tipo "activa
este cheat y tendras todo" que podamos recomendar honestamente para este port.

La via Xenia sigue siendo viable como referencia de formato: si se descubre un
parche para `4E4D0856`, habria que convertir sus escrituras a hooks/cambios del
guest recompilado, comprobar US y EU y encapsularlo en un mod nativo propio.

## Guardados

El runtime almacena el contenido del juego bajo `user_data/dbz3/`, con una
carpeta de perfil, title id, tipo de contenido y nombre de paquete. El archivo
de progreso observado es `DBZ3/data.bin` y comienza por `#SPF 1.0`.

El desbloqueo actual sustituye solo `data.bin` y `DBZ3.header` del titulo
`4E4D0856`; no toca el Heroe/HUB ni el historial de Tag Team. Antes de escribir
crea una carpeta `respaldos_partida/v2_*` con inventario, tamano y checksum
XXH3-128 de cada archivo, y recuerda con `.absent` si la partida no existia.
El marcador `pending` permite recuperar un corte antes de la primera
sustitucion. Restaurar valida todos los archivos, guarda la partida sustituida
en `antes_restaurar` y rechaza un respaldo danado. Los respaldos antiguos sin
checksum se conservan, pero no se restauran automaticamente.

## Regla de seguridad

Un mod nativo no se considerara listo hasta que:

1. Cree una copia de seguridad automatica.
2. Valide el formato y la region del save.
3. Escriba de forma atomica.
4. Permita restaurar la copia anterior.
5. Se compruebe que el juego carga, guarda y vuelve a leer el progreso.

Para cheats de memoria, ademas:

6. El parche debe corresponder al Title ID `4E4D0856`, al hash/versión exacta
   del XEX y a la región correcta.
7. Debe probarse en memoria del guest; una dirección PS2 o una dirección de
   otro juego de Xenia no sirve.
