# Un traje a partir de una foto (B3 HD)

El comando monta una receta de texto sobre el juego local y prepara una comparación con la foto. Para las seis referencias del taller ya hay fichas visuales y correcciones; se reconocen por nombre y SHA-256. Para una foto nueva hace falta una ficha visual o un adaptador de visión configurado. Una ficha puede dejar el traje como borrador hasta que alguien revise la hoja.

```powershell
python -X utf8 tools\traje_foto.py "E:\DBZ3HD_trabajo\fabrica\TRAJES_ALT\refs\4.webp"
python -X utf8 tools\traje_foto.py "D:\Fotos\mi foto.png" --analisis "D:\Fotos\ficha.json" --juego "D:\DBZ3HD\mi_juego" --salida "D:\Fotos\comparacion_1"
```

Python ≥3.11, Pillow, NumPy y las dependencias normales del taller. `--juego` señala la carpeta con los archivos de B3; `DBZ3_TMP` permite mover el área temporal. La salida, fuera del proyecto, es una carpeta nueva. Cada `vuelta_N` deja `traje.toml`, `vista.png`, `comparacion.png` y `revision.json`. **Solo** la carpeta indicada como `MOD` se instala: contiene un único `traje.toml`. Las comparaciones y los renders son privados. Cualquier receta con `[[traje.prenda]]` es una conversión XV2 para uso local; el taller rechaza empaquetarla.

## Ficha visual v1

Si no se indica `--analisis`, se busca `<foto>.<ext>.json` al lado de la foto. Ejemplo mínimo:

```json
{
  "version": 1,
  "personaje": 0,
  "nombre": "Goku con chaqueta azul",
  "forma": {"nombre": "SSJ", "indice": 2},
  "prendas": [
    {
      "tipo": "chaqueta",
      "forma": "abierta y de manga corta",
      "colores": {"torso": "#3160a0", "ribete": "#f0d551"},
      "logos": [{"texto": "59", "lado": "manga izquierda"}]
    }
  ]
}
```

- `personaje` e `indice` son el ID y el índice de forma de la tabla de B3. El índice elige la vista principal; se listan todos los modelos nativos en orden. `--personaje` con otro ID descarta los ajustes y juicios del donante y vuelve a la base del personaje nuevo.
- `sha256` es opcional en una ficha explícita. `colores` genera un teñido básico para `torso`, `pantalon`, `botas`, `mangas`, `guantes`. Las otras claves y `logos` describen lo observado: se plasman mediante un ajuste explícito, no convierten la foto en textura. `aplicar: false` describe una prenda sin autoaplicar su color.
- `seleccion` admite `traje_nativo` (índice), `pieza_b3` (`zona`, `fid` inventariado del modelo base), `modelos_alternos` (índice de forma → FID propio, p. ej. base para Kaioken), `perfil`, `receta_base` (TOML relativo a la ficha; debe corresponder al personaje y a los FID) y `ajustes`. El catálogo de piezas B3 informa la elección del modelo base: este comando no injerta piezas CaC de otro cuerpo.
- `ajustes` permite `capa`, `forma`, `colores`, `prenda`, `pintura_modelos`, `prendas_modelos` y `tono`. Una `prenda` XV2 exige los parámetros de montaje, una miniatura en el catálogo y el juego local. Se lee `CATALOGO LISTO` de solXV2 o `--catalogo`. `--solo-b3` usa el bloque `b3` alternativo si está presente. El montador no se inventa anclajes, ocultaciones ni accesorios.
- Véase [Trajes pintados](TRAJES_PINTADOS.md) para las capas. `texturas: [N]` fija la textura si el modelo no detecta bien una zona; verifica el índice en cada forma. `inclinacion` inclina las bandas y líneas horizontales; un texto con `ovalo` puede usar `color_borde`. Los laterales `izquierda`/`derecha` son proyecciones: UV compartidas u otras prendas pueden ocultar o duplicar el dibujo.

## Revisión visual (hasta cuatro vueltas)

Para repetir decisiones ya miradas, añade `revisiones` en la selección o usa `--revisiones archivo.json` con una lista como esta:

```json
[
  {"veredicto": "no se parece", "detalle": "El torso se ve demasiado claro.", "correccion": {"editar": {"capa": {"0": {"color": [52, 77, 125]}}}}},
  {"veredicto": "se parece", "detalle": "El tono del torso y la silueta ya coinciden."}
]
```

Cada `correccion` modifica la receta para la vuelta siguiente. Puede sustituir listas completas, `editar` filas existentes por índice desde cero o `anexar` filas nuevas. Sin corrección se para; en la cuarta vuelta no se aplica otra. Sin una revisión se informa `sin revisar`.

`--vision ruta.py` ejecuta un adaptador local de confianza que lee un JSON por stdin y devuelve un JSON por stdout. `operacion: "analizar"` recibe `imagen`, `sha256`, los catálogos, el personaje solicitado y si se excluye XV2; debe devolver la ficha. `operacion: "revisar"` recibe además `vuelta`, `comparacion`, `analisis` y `traje`; devuelve un objeto de juicio como en el ejemplo. La herramienta no conecta con un proveedor ni genera arte con un modelo. Para reproducir una revisión humana basta la ficha con sus correcciones; no hace falta un adaptador.
