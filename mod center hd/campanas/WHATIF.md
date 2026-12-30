# Hacer una historia What-If

Una historia es un archivo de texto. No hace falta recompilar el juego.

1. Copia `plantilla_whatif.toml` y `plantilla_whatif.escenas3d.toml` como `whatif_NOMBRE.toml` y
   `whatif_NOMBRE.escenas3d.toml`. Pon `whatif_NOMBRE` en `mod`, y `whatif_NOMBRE_mini` en `escena` y en la escena.
2. Escribe los capítulos. Uno con `rival` es un combate; el último, sin rival, es el final.
3. Comprueba: `python campana.py comprobar campanas/whatif_NOMBRE.toml`. Dice qué falta o qué texto no cabe.
4. Monta: `python campana.py --us CARPETA_us --mods CARPETA_mods whatifs`. Solo rehace lo que falte o haya cambiado.
5. Abre el juego: Universo Dragón → What-If → el personaje.

Si se olvida el paso 4, el juego la monta solo al abrirse y el catálogo avisa de que hay que reiniciar una vez.

## Compartir e instalar
En el Mod Kit, página Historias: **Nueva desde plantilla**, **Comprobar** y **Exportar para compartir**. Sin interfaz:
`python whatif_paquete.py nueva whatif_NOMBRE` (y `comprobar` / `exportar`).

El paquete es un `.zip` con `whatif_NOMBRE.toml`, `whatif_NOMBRE.escenas3d.toml` y, en la carpeta `whatif_NOMBRE/`,
la `portada.png` (opcional, se ve antes de instalar) y los dibujos propios. Nada más: ni programas ni material del juego.
Se instala arrastrándolo al lanzador o con **Añadir historia** (pestaña Mods); ahí también se desactiva o se quita,
sin tocar las partidas.

## Lo que se puede poner
| Dato | Para qué |
|---|---|
| `personajes` | En qué personajes de la rueda sale la historia |
| `jugador` | Con quién se juega: número del juego o nombre exacto de un personaje añadido (ver «Protagonista añadido») |
| `requiere` | Lista `{personaje = "nombre", nombre = "Como se lee"}` o `{traje = 43, nombre = "..."}` (ese luchador con el traje premio de esta historia). Si falta alguno sale bloqueada y dice cuál |
| `escena` | Miniatura 3D del catálogo (obligatoria) |
| `saga = true` | Empieza otra saga (máximo 3); puede llevar `planeta` (0 Tierra, 1 Namek) |
| `imagen_escena` | Escena 3D del narrador, obligatoria al empezar cada saga |
| `imagenes` | En su lugar, varias escenas en el mismo capítulo: `[{ imagen = "clave", paginas = 2 }, { imagen = "otra" }]`. `paginas` = frases que dura |
| `cierre_es`… y `cierre_imagenes` | En el último capítulo: el epílogo, con sus escenas 3D |
| `modelo_mapa`, `traje_mapa`, `animacion_mapa` | Con qué cuerpo vuela por el mapa en ese capítulo |
| `[bustos]` (tabla aparte) | Dibujos propios: `goku_serio = { png = "bustos/goku_serio.png", nativo = 1416 }`, en `campanas/bustos`, con fondo transparente y los dos hombros enteros. El nombre vale, entre comillas, donde vaya el número de un retrato. Si el archivo falta, la historia no se monta y dice cuál (`--bustos-nativos` pone `nativo` mientras se dibuja) |
| `retrato`, `busto_catalogo`, `busto_premio` | En `[whatif]`: la cara del jugador en toda la historia, la de la información del catálogo y la que la sustituye al completarla |
| `companero`, `retratos_victoria` | Quién habla con el jugador tras ganar |
| `traje_rival`, `forma_rival` | Traje y forma del rival |
| `recompensa_xx` | Lo que dice el catálogo que se gana |
| `traje_puesto = true` | El jugador lleva el traje de premio durante la historia |
| `[[maestro_marca]]` | Combate opcional; con `saga` se dice en cuál (**la primera es la 0**) |
| `[[punto]]` | Punto de interés opcional del mapa: charla corta o hallazgo de cápsula. Ver abajo |
| `capsulas = [140, 141]` | En `[whatif]`: las técnicas que lleva puestas al empezar (máximo 7 casillas) |
| `premio = 142` | En un `[[capitulo]]` con combate: la cápsula que se gana al vencer |
| `obligadas = [140, 143]` | En un `[[capitulo]]` con combate: técnicas activas en esa pelea aunque no las lleve |
| `forma_jugador = 1` | Transformación con la que empieza esa pelea, con `obligadas` o sin ellas. Que coincida con el retrato y la escena. También en `[[maestro_marca]]` |

Los textos llevan el idioma al final: `_es _en _fr _de _it _pt _ja`. Sin uno de ellos se usa el inglés.
En cada charla habla primero la cara de la izquierda y luego se turnan.

## Cápsulas
`python campana.py capsulas 40` lista las que puede llevar un luchador (40 = Broly), cuántas casillas ocupa cada una y una
lámina con sus nombres. `comprobar` avisa si una no existe, no es suya, choca con otra de su clase, pide otra antes o no cabe.
- **Al empezar** lleva `capsulas`. Se cambian en el menú de pausa del mapa, como en Universo Dragón, y su elección se conserva
  al pasar de capítulo y al salir y continuar.
- **Al ganar** un `premio`, se pone sola si cabe con lo que lleve en ese momento. Si no cabe, queda guardada para ponerla
  cuando quiera y sale un aviso. Nunca se le quita nada.
- **Obligadas**: es el mismo mecanismo con el que el juego activa el Super Saiyan contra Freezer. Esa pelea usa las obligadas,
  y las del jugador que quepan con ellas. Al acabar, su equipo sigue como estaba.
- La partida normal de Universo Dragón no recibe ninguna: al salir de la historia queda idéntica.
- Solo valen para luchadores del juego. Un protagonista añadido usa sus técnicas de serie.

## Puntos de interés
Dan vida al mapa entre combates. Son siempre opcionales, se ven una vez y se recuerdan al salir y volver.
Como mucho **3 por saga**, contando los combates opcionales (`[[maestro_marca]]`). Con 2 suele bastar.

```toml
[[punto]]                      # hallazgo: una frase y una cápsula
saga = 0                       # la primera es la 0
premio = 246                   # número de cápsula (python campana.py capsulas ID_DEL_LUCHADOR)
dialogo_es = ["Comida recién hecha. Huele igual que en casa del abuelo."]
dialogo_en = ["Hot food. It smells just like Grandpa's house."]

[[punto]]                      # charla: dos frases, primero el otro y luego el jugador
saga = 0
retratos = [1450, "kakarot_serio"]
dialogo_es = ["Entrenas solo, sin descanso. ¿A quién quieres superar?", "A mi abuelo. Y ya no puedo."]
dialogo_en = ["You train alone, without rest. Who do you want to surpass?", "My grandpa. And now I can't."]
```
Con eso basta: sin `premio` es una charla y con `premio`, un hallazgo. Un combate opcional sigue siendo `[[maestro_marca]]`.

| Línea opcional | Si no se pone |
|---|---|
| `marca = [icono, zona, x, y, z, escala]` | Un sitio libre del planeta de esa saga y el icono de su tipo |
| `retrato` (hallazgo) | La cara del protagonista |
| `fondo_dialogo` | El fondo del planeta de esa saga |

- **La cápsula** va al inventario con la ventana y el color del juego. No quita nada de lo que lleve puesto.
- **Que ayude**: algunas cápsulas son desventajas (412, 421, 444). Lee lo que hace antes de regalarla.
- **Se quitan al cambiar de saga**, como los combates opcionales: lo que no se visitó se pierde, nunca lo que ya se encontró.
- `comprobar` avisa si la saga no existe, faltan o sobran frases, la cápsula no la puede usar, pide otra antes o ya se gana en
  otro sitio, y si el punto cae fuera del mapa o a menos de 1000 de otra marca o del sitio donde aparece el jugador.
- **Qué tipo usar**: defensa, prueba o caza = `[[maestro_marca]]` (combate); recuerdo, aviso o susurro = charla; regalo = hallazgo.
  Un recuerdo a solas lleva la misma cara dos veces en `retratos`. El sitio del guion manda sobre el automático: pon `marca`.
- Que digan algo de la historia: preparan lo que viene o cierran lo que pasó. Si el punto sobra al quitarlo, no lo pongas.

## Premio
Un traje normal de mod (`traje.toml`) con una línea más, `premio_de = "whatif_NOMBRE"`. No se puede elegir hasta completar
la historia; después queda para siempre. Tras copiarlo a `mods` hay que rehacer el roster, como con cualquier traje.

## Escenas 3D
Van en `whatif_NOMBRE.escenas3d.toml`, con claves que empiezan por el nombre del mod. Cada una dice escenario, cámara
(`ojo`, `mira`, `fov`) y figuras (`fid`, `pos`, `giro`). Copia una de las que hay y cambia los números.

Las dibuja el motor del juego, igual que en combate. Para eso cada figura necesita `nat`, que `montar` calcula a partir de
`fid` y `clip`; si alguna no puede llevarlo, no monta y dice cuál. Condiciones:
- De 1 a 4 figuras, cada una en su línea, con `escenario` y sin `bolas`.
- `habla = [desde, hasta]` en cada figura: segundos en que mueve la boca; `[0, 0]` si calla.
- `planos`: un encuadre por frase, cada uno en su línea (`ojo0`, `mira0`, `ojo1`, `mira1`, `fov`, `habla`). Al pasar de frase la
  cámara corta al siguiente; `habla` es la figura que mueve la boca en él (la primera es la 0; −1 = lo que diga cada una).
- `clip` de 0 a 3, 5 o 6. Alguno falta en ciertos luchadores: prueba otro o escribe `nat = [luchador, traje, forma, banco, animación]`.
- `tinte` y `tinte_fig` no se notan: el texto no debe hablar de una luz que no se ve.
- `traje = "carpeta"`: la figura lleva un traje de mod. Si falta, sale con el suyo de siempre.
- `mod = "carpeta"`: un personaje añadido; pon también el `fid` del luchador cuyos gestos usa. Si falta, no hay escena.

## Protagonista añadido
```
personajes = [0]                 # luchador del juego con cuya casilla se comparte la entrada
jugador = "Jiren"                # nombre exacto del personaje
retrato = "jiren"                # obligatorio: un busto de [bustos]
```
- Su historia no sale en la lista del luchador del juego. En el catálogo, L1/R1 pasa a los personajes añadidos que tengan
  historia: cambian nombre, retrato y lista. Sin ninguna instalada, esos botones no aparecen.
- Si ese personaje falta o está apagado, la historia sale bloqueada, dice cuál falta y no se puede empezar.
- Usa sus técnicas de serie: no admite `capsulas`, `premio` ni `obligadas`.

## Límites
- Hasta 3 renglones por frase (unos 60 caracteres cada uno); 2 en el narrador con escena.
- El narrador dice de una a tres frases por escena.
- El rival tiene que ser un personaje del juego. Uno añadido puede ser el jugador, no el rival.
- No hay voces nuevas.
