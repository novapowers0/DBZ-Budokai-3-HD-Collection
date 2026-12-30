// SPDX-License-Identifier: MIT
// Fase (1..9), lado (0 izq), filas de destino [inicio, fin), origen X,Y en el YDW util.
// Recortes de 320 px: 256 visibles + 64 de solape. Tambien lo lee tools/tableros_hd.py.
// I y V comparten el bosque, la llanura y el camino hasta la costa.
{1, 0, 0, 592, 185, 0},
{1, 1, 0, 592, 878, 0},
// II: abetos, nieve, cornisa y valle. No repetir la torre ni el avion.
// Pasar por nieve limpia entre la arboleda y las huellas. El corte en
// (628,190) atravesaba el edificio naranja y dejaba medio tejado.
{2, 0, 0, 228, 0, 0},
{2, 0, 190, 291, 224, 299},
{2, 0, 260, 380, 634, 290},
{2, 0, 335, 702, 571, 349},
{2, 0, 635, 801, 295, 635},
{2, 0, 774, 1040, 640, 597},
{2, 1, 0, 190, 6, 0},
{2, 1, 150, 317, 54, 246},
{2, 1, 279, 412, 230, 283},
{2, 1, 357, 563, 26, 359},
{2, 1, 482, 698, 575, 495},
{2, 1, 624, 1040, 55, 624},
{3, 0, 0, 592, 44, 0},
{3, 1, 0, 592, 885, 0},
{4, 0, 0, 592, 0, 0},
{4, 1, 0, 592, 957, 0},
{5, 0, 0, 627, 185, 0},
{5, 0, 564, 1040, 63, 564},
{5, 1, 0, 1040, 878, 0},
// VI tiene fondo transparente y dos salientes de roca: ver Santuario.
{7, 0, 0, 816, 631, 0},
{7, 1, 0, 816, 214, 0},
{8, 0, 0, 1040, 103, 0},
{8, 1, 0, 1040, 878, 0},
{9, 0, 0, 1040, 107, 0},
{9, 1, 0, 1040, 853, 0},
