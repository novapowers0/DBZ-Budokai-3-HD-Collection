# Revisión rápida de personajes

Guarda la ficha y los archivos del personaje. En el Kit abre **Personajes nuevos**, elige el personaje y pulsa **Revisión rápida**, junto a **Regenerar vista previa**. Tras corregir los archivos, pulsa **Volver a revisar**. La ventana lee el disco. No guarda cambios, activa mods, regenera imágenes ni abre el juego.

La tabla muestra el primer traje de la fuente. La forma 0 es la base. Si varias filas tienen el mismo modelo o banco de animaciones, comprueba si lo comparten a propósito. Debajo se detallan los demás archivos, los errores y los avisos. Un aviso pide revisión y puede ser intencional.

## Si se cortan las manos en una definitiva

En las dos versiones comprobadas de BLM y CLI, **Guardar copia con cámara ajustada** aparece si coinciden el banco y los focos de la escena. El ajuste desplaza la cámara y su objetivo durante los cuadros 455 a 539. El daño y la duración se conservaron en las pruebas de combate.

Guarda la copia con un nombre nuevo. Para probarla, usa ese archivo como `moveset/heroes.sdb` en una copia de trabajo del personaje y vuelve a pasar la revisión. El Kit conserva el archivo original y no activa la copia. Si el banco es de otra versión, la ausencia del botón deja el encuadre pendiente de revisión visual.

## Qué corregir primero

| Si ves… | Qué hacer |
| --- | --- |
| Falta un archivo o está vacío | Repón el original dentro del mod. Comprueba nombre y extensión en `personaje.toml`. |
| Modelo fuera del traje | Cuenta desde 0. Para dos modelos y tres formas que comparten el último, usa `modelos_por_traje = 2`, `formas = 3` y `modelo_forma = [0, 1, 1]`. El donante debe admitirlas. |
| Padre de hueso inválido o posición no finita | Revisa la jerarquía en el editor. Exporta el padre antes del hijo. Contrasta los nombres con el primer banco del actor. Las pistas de la víctima son independientes. |
| Retrato terminado incompleto | Repón `ui/retrato_p1.png` y `ui/retrato_p2.png` a 512 × 512. Si quieres que los genere el Kit desde el modelo, elige esa fuente. Las copias en `ui/_vista` sirven para la vista previa. |
| Dos clips comparten tabla | Vuelve a exportar las animaciones con tablas separadas. Comprueba que cada forma tenga su banco o que todas compartan uno. |
| Faltan planos o piezas de escena | Revisa la cámara en Studio y las parejas de bancos y cámara de la misma versión. Para GHF comprueba también los focos, los paquetes de cada forma y las cápsulas. |
| FID 8192 o superior con rueda normal | El FID es el número de entrada del archivo. La rueda normal admite de 0 a 8191. Desde la 1.5.8 el juego la amplía solo al cargar; antes hacía falta `dbz3_rueda_sin_topes` en `dbz3_user.toml`. En los retratos se leen los 16 bits bajos. |
| Cambia el ID o el contenido | El ID solicitado puede estar ocupado. Contrasta la carpeta, el ID montado y el reservado en `roster_ids.toml`. Un ID desde 10000 identifica un personaje de página. Conserva los archivos de reservas y el perfil. |
| Un paquete tiene prioridad | Busca el FID indicado en los dos paquetes. Prueba la corrección en una copia que conserve el montaje y sus ajustes. |

## Desde la raíz del proyecto

Con Python 3.11 o posterior, sustituye las rutas por las de tu copia. El primer argumento es la carpeta que contiene `personaje.toml`. Sin `--mods` se busca el montaje en la carpeta superior.

```powershell
python -B -X utf8 "mod center hd/kit/personaje.py" "E:/Taller/mods/MiPersonaje"
python -B -X utf8 "mod center hd/kit/personaje.py" "E:/Taller/MiPersonaje" --mods "E:/Copia/mods" --json
```

La salida es 1 si hay errores y 0 si solo hay avisos o datos. El JSON contiene `nombre`, `errores`, `avisos`, `formas` y `datos`. Cada fila de formas contiene índice, archivo de modelo, resumen del esqueleto, archivo de animación y resumen del banco.

## Alcance

- La comparación usa el comentario de carpeta que escribe el montador en `_roster/roster.toml`. Si falta o hay dos coincidencias, se evita adivinar por nombre o plaza.
- Se revisan las entradas de `us/data_cmn.afs` y la prioridad de las carpetas activas para `geom.bin`. Por debajo de 3990, una entrada ausente puede ser del juego. El ajuste de rueda se lee junto a la carpeta de mods. No se consultan opciones de línea de comandos ni el registro del juego.
- Las huellas se calculan sobre el AMB descomprimido hasta el final de la última entrada, sin el relleno posterior. Se muestran 12 cifras hexadecimales. El montaje puede ajustar movimientos, convertir modelos o escoger otras escenas. Una diferencia por sí sola no demuestra un fallo.
- Se leen cabeceras PNG, jerarquía del cuerpo HD, etiquetas, tablas de clips y planos. Los modelos PS2, archivos mayores de 32 MiB y LZX sin lector disponible quedan sin medir en detalle. La tabla estima el reparto del primer traje según la ficha y el catálogo del Kit.
- La revisión no reproduce poses ni certifica que el motor cargue la entrada. En una prueba autorizada, mira a ambos luchadores en reposo y guardia, comprueba cabeza, manos, pies y retratos por forma, y revisa el encuadre de victoria.

## Pruebas sintéticas

```powershell
$env:KIT_PRUEBA_TK = "1"
python -B -X utf8 "mod center hd/kit/prueba_personaje.py"
```

Sin `KIT_PRUEBA_TK` se omite la prueba de ventana oculta. Para conservar las muestras, define `KIT_PRUEBA_GUARDAR` con una carpeta de trabajo existente antes de ejecutar la prueba.
