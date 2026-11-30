# Trajes sin arte: recolor, pintura 3D y volumen (TRAJES_ALT, 28/11)

Un traje extra que **no lleva arte**: el `traje.toml` solo trae datos y el lanzador retoca, en el PC de quien lo
instala, los modelos de SU juego (`data_cmn.afs`). Así se pueden subir a Nova's Mods sin distribuir arte de B3 ni de
otros juegos. Se añade detrás de los trajes nativos; ninguno cambia.

## Piezas
| Qué | Dónde | Para qué |
|---|---|---|
| `modelos = ["juego:<fid>", ...]` | traje.toml | un modelo nativo por forma (`tools\trajes_taller.py nuevo` los pone solos) |
| `[[traje.colores]]` | `mod center hd/colores.py` | recolor por textura: `rango` (tono original), `tono` o `tono_fijo`, `sat`, `val`, `caja`, `modelo` |
| `[[traje.capa]]` | `mod center hd/trajes_pintados.py` `TIPOS` | pintura desde posiciones 3D: tenir, banda, v, solapa, linea, botones, caja, texto |
| `[[traje.forma]]` | `trajes_pintados.py` `FORMAS` | volumen moviendo vértices (misma topología/huesos/pesos): holgura, manga, faldon, cuello |
| `pintura_modelos` | traje.toml | formas que llevan capa/forma (las de otro personaje, como Babidi, pueden dejarse nativas) |
| `[[traje.prenda]]` | `mod center hd/xv2/traje_xv2.py` | sustituye malla y textura, desde XV2 instalado; solo para uso local |

Coordenadas de capa: `zona` = torso | pantalon | botas | guantes | mangas (detectadas por posición, valen para cualquier
forma); `v` = fracción de la altura de la zona (0 abajo); `x` = unidades del cuerpo (Vegeta mide 18), + = izquierda del
personaje; `lado` = frente | espalda | ambos.

## Camino (siempre el mismo)
Para montar un traje desde una referencia y revisar ambos lado a lado: [Traje desde una foto](TRAJE_FOTO.md).

```
python tools\trajes_taller.py nuevo  E:\...\nova\traje_x --personaje 7 --nombre "Vegeta - X"
python tools\trajes_taller.py zonas  416            # qué textura es cada zona
python tools\trajes_taller.py vista  <carpeta>      # frente/perfil/espalda + formas (D:\tmp\trajes_taller)
python tools\trajes_taller.py comparar <carpeta>    # nativo vs traje, para el juez
python tools\trajes_taller.py instalar <carpeta> --copia smoke_a
python tools\trajes_taller.py probar  <carpeta> --copia smoke_a      # combate + todas las formas (FORMAS_FORCE)
python tools\trajes_taller.py empaquetar <carpeta>  # zip + entrada de catalogo.toml (subir solo con visto bueno)
```

## Prendas de Xenoverse 2 (solo para uso local)

Requiere el `data.cpk` de tu instalación Steam de XV2 y el `data_cmn.afs` de tu B3 HD. Si Steam está en una ruta que
no detecta, en PowerShell fija `$env:DBZ3_XENO2_CPK = 'D:\ruta\a\cpk\data.cpk'`. El catálogo también lee los MSG de
`data1.cpk`, junto a `data.cpk`. Las miniaturas y receta quedan en tu PC: no se permite empaquetar ni subir trajes XV2,
ni siquiera como receta. El conversor no necesita arrancar XV2.

```powershell
python tools\trajes_xv2.py catalogo --salida "D:\Mi catálogo XV2"
python tools\trajes_xv2.py catalogo --salida "D:\Mi catálogo XV2" --raza HUM --tipo Bust --filtro 'HUM_652|Vegeta'
python tools\trajes_xv2.py montar "D:\Mi traje" --salida "D:\Vista local.png"
```

`catalogo.json` agrupa por `tipo` (`Bust`, `Pants`, `Rist`, `Boots`, `Acc`) y cada fila indica `xv2`, `nombres_msg` y
`miniatura` (ruta relativa); si se filtra se genera `seleccion.json`. Usa `--solo-indice` para una consulta rápida.
El nombre visible puede ser ambiguo: coteja la miniatura. `HUM_652_Bust` muestra BADMAN en la espalda aunque su
fila IDB/MSG diga «Ropa de trabajo de Son Goku». Si una entrada carece de nombre de traje conocido, usa su ID o el
nombre del personaje. Las piezas puramente de piel no tienen miniatura de ropa; el motivo figura en `aviso`.

Ejemplo mínimo de **una** prenda sobre Vegeta; para un traje completo añade las otras prendas en tablas propias:

```toml
[traje]
personaje = 7
nombre = "Vegeta BADMAN (XV2)"
modelos = ["juego:416", "juego:417", "juego:417", "juego:418", "juego:419", "juego:96"]
prendas_modelos = [0, 1, 2, 4] # base, SSJ, SSJ2, Majin; 3 (SSJ4) y 5 (Babidi) quedan nativos en este piloto

[[traje.prenda]]
xv2 = "HUM_652_Bust"
lod = "03"
simplificar = 0.44
ajuste_torso = true
detalle = ["shirt_B", "shirt_C", "Inner"]
colores = { shirt_A = "#ed76b2", shirt_B = "#f1e9e4", shirt_C = "#17131b", Inner = "#eadfdc" }
tinta = { shirt_A = 0.42, shirt_B = 0.10, shirt_C = 0.0, SKIN_bust = 0.25 }
separar_z = { shirt_C = -0.055 }
oculta = { "416" = { tela = [6], piel = [4,5,8], manos_piel = 15 }, "417" = { tela = [6], piel = [4,5,8], manos_piel = 15 }, "419" = { tela = [6], piel = [4,5,8], manos_piel = 15 } }
```

- `oculta` es una tabla por FID (`"*"` como valor común). `tela` y `piel` son índices de los draws nativos a sustituir,
  no índices de textura (`trajes_taller.py zonas 416 --draws` los muestra); el primero de cada lista aporta el material.
  `piel` es opcional: si se omite no se injerta
  la piel de XV2. `rampa_tela`/`rampa_piel` permiten señalar otra rampa B3 del mismo modelo. `manos_piel` es el índice de
  textura de las manos nativas, para aplicarles la misma rampa de piel también en las variantes animadas.
- `colores` es opcional y se aplica por submalla (`#RRGGBB`, `"*"` como color común); si no se especifica se toma el
  color de XV2. `tinta` regula la fuerza de las líneas por submalla (0 a 1); `separar_z` evita que se solapen dos
  submallas casi coplanares (±0.15 unidades B3). `mallas` permite seleccionarlas por nombre. `lod` y `simplificar` ajustan el presupuesto de
  vértices de B3; `simplificar = 1` conserva la resolución de la malla salvo duplicados. `detalle` reserva submallas
  que no se deben simplificar (letras y botones en el piloto), y `ajuste_torso` da a la prenda y sus insertos una
  regla de huesos común en el tronco, calibrada para Vegeta. Un hueco o cruce en combate
  puede deberse al ajuste de huesos y no al color; la vista previa no sustituye una captura en juego.
- Coloca la carpeta con `traje.toml` bajo `mods/` para montarla al construir el roster. Si falta XV2, o no se puede
  construir una forma solicitada, se omite el traje entero con aviso. Las formas que no estén en `prendas_modelos`
  siguen nativas. El montaje de accesorios `Acc` no está calibrado; aparecen en el catálogo para consulta.
- En una copia de prueba, `trajes_taller.py probar CARPETA --copia smoke_b` pasa por la cadena normal. Para Majin
  prueba también `trajes_taller.py probar CARPETA --copia smoke_b --forma-inicial 4` y revisa la captura: no se obtiene
  desde SSJ4 con el comando de transformación normal.

## Lecciones (añadir aquí lo que se aprenda con cada traje)
- Las texturas guardan el color casi como sale en pantalla (la rampa toon va en el alfa, que no se toca).
- Cada forma numera sus texturas distinto: `modelo = N` en colores, o capas por `zona` (se detecta sola).
- Recolor con `textura = "todas"` pilla los reflejos violetas del pelo negro: limitar a las texturas de la ropa.
- Los modelos SSJ traen la ropa más clara: más `sat` y menos `val` en esas formas, o `tono_fijo`.
- El rojo del Kaioken va en la textura del modelo 265: para un traje recoloreado se usa el modelo base (el aura lo cubre).
- Solo pintar no basta para ropa suelta (aviso del usuario con capturas de XV2/Kakarot/Sparking Zero): la camisa
  necesita volumen. `forma` da manga ancha, holgura, faldón y cuello; la costura cintura-cadera se iguala con
  `faldon.cuanto = holgura.cuanto + holgura.abajo`.
- La geometría que no existe (gorro, chaqueta larga, falda de tigre) requiere una malla separada. El montaje local XV2
  reemplaza la ropa nativa y conserva el sombreado toon de B3; el ajuste de la malla sigue siendo por personaje.
- **La piel NO está en la textura** (es blanca con líneas): el tono lo pone la rampa del material (textura − rampa;
  la de piel es azul = complemento del tono). Para convertir piel en tela (mangas largas, medias, guantes) se usa la
  capa `tipo = "rampa"` (`zona`, `de = "torso"`): esa zona pasa a la rampa de tela del propio modelo, en todos los AWG
  (las 15 manos alternativas comparten textura). Después las manos se pintan `color = "piel"`.
- Goku: la textura 13 son solo las manos; antebrazo y brazo van en la de mangas (2). Muñeca ≈ |x| 5.15.
- Pruebas: `cac_traje` con `--env DBZ3_TEST_FORMAS_FORCE=1`, o solo sube a las formas de las cápsulas por defecto.
