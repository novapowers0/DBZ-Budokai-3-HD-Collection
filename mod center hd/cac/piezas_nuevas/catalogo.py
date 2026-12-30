"""Patrones propios. El índice de raza y el desplazamiento forman un ID estable de receta.

Cada pareja ocupa UNA casilla orig. Los IDs no son FID, ni índices del atlas.
Sólo hay geometría aditiva sobre el esqueleto de enlace del anfitrión.
"""
from dataclasses import dataclass

RAZAS = ('humano', 'saiyan', 'namek', 'freezer', 'majin', 'androide')
CUERPOS = ((10, 12, 13, 15), (0, 7, 8, 39), (11,), (27, 38), (34, 35, 36), (28, 29, 30, 33))
ZONAS = ('cabeza', 'hombros', 'brazos', 'cintura')
BASE = 2800
TEX = 16100


@dataclass(frozen=True)
class Patron:
    id: int
    nombre: str
    corte: str
    acabado: str
    color: str
    ribete: str

    @property
    def raza(self):
        return (self.id - BASE) // 10

    @property
    def slot(self):
        return self.id % 10 // 2

    @property
    def zona(self):
        if self.corte.startswith('cola'):
            return 'cola'
        if self.corte.startswith('bota'):
            return 'botas'
        if self.corte.startswith('cuello'):
            return 'cuello'
        return ZONAS[self.slot]

    @property
    def clave(self):
        return 'orig%d' % (self.slot + 1)


# Corte de las superficies, motivo textil/esmalte, color base y segundo color.
PATRONES = [
    Patron(2800, 'Turbante de la brisa', 'turbante', 'pliegue', '407EA8', 'F9BD51'),
    Patron(2801, 'Cinta del festival', 'lazo', 'cruce', 'CF3F36', 'FFE389'),
    Patron(2802, 'Pañuelo del correo', 'cuello_pico', 'pliegue', 'CF3D32', 'F7A931'),
    Patron(2803, 'Chaqueta de pista', 'manga', 'franja', '326C94', 'FAF0D8'),
    Patron(2804, 'Guantes de torneo', 'brazal_copa', 'franja', '2877B0', 'F4EED8'),
    Patron(2805, 'Vendaje cruzado', 'venda', 'cruce', 'F7E5CB', 'BE5750'),
    Patron(2806, 'Cinto de dojo', 'cinto_nudo', 'pliegue', '2A5082', 'F3943E'),
    Patron(2807, 'Polainas de montaña', 'bota_puno', 'cruce', 'A7442C', 'FFC357'),
    Patron(2810, 'Respirador del yermo', 'barbijo', 'rejilla', '324269', 'F28E3B'),
    Patron(2811, 'Auriculares de vuelo', 'auricular', 'esmalte', 'EDE2CD', '139F96'),
    Patron(2812, 'Coraza del alba', 'espalda_ala', 'lamina', 'E99D3D', 'FFF6DD'),
    Patron(2813, 'Guardia de asalto', 'espalda_punta', 'franja', 'EDE7D5', '275988'),
    Patron(2814, 'Guardabrazos de oficial', 'brazal_punta', 'lamina', 'E8E9E1', 'DC8739'),
    Patron(2815, 'Puños de órbita', 'brazal_nucleo', 'esmalte', '314D86', '6FE2E0'),
    Patron(2816, 'Cincha de caravana', 'cinto_doble', 'lamina', '87402D', 'F6C16B'),
    Patron(2817, 'Grebas de avanzada', 'bota_aleta', 'lamina', 'EDE8DD', 'D1863B'),
    Patron(2820, 'Pendientes de junco', 'junco', 'franja', 'F3B749', '5ED1B7'),
    Patron(2821, 'Fundas de antena lunar', 'antena', 'esmalte', '23A183', 'F8D24E'),
    Patron(2822, 'Manto de las dunas', 'cuello_manto', 'cruce', 'EEE2BA', 'B94C3A'),
    Patron(2823, 'Hojas de vigía', 'espalda_hoja', 'esmalte', '126455', 'FBCF71'),
    Patron(2824, 'Mangas del oasis', 'manga_larga', 'pliegue', '14655B', 'EFA53D'),
    Patron(2825, 'Brazales de loto', 'brazal_flor', 'cruce', 'D07131', 'FFF1BC'),
    Patron(2826, 'Fajín de peregrino', 'cinto_cola', 'cruce', 'F2B847', 'BD5C32'),
    Patron(2827, 'Botas del valle', 'bota_hoja', 'pliegue', '82562C', 'F9C657'),
    Patron(2830, 'Máscara de la fosa', 'mandibula', 'rejilla', 'EBEDFA', '7251B4'),
    Patron(2831, 'Quilla de escarcha', 'quilla', 'esmalte', 'E3EBF5', '8350C9'),
    Patron(2832, 'Aletas de arrecife', 'espalda_quilla', 'esmalte', 'EFE9F9', '8150C3'),
    Patron(2833, 'Gola de eclipse', 'cuello_alto', 'lamina', '3C3266', 'F5E1CB'),
    Patron(2834, 'Manoplas de nácar', 'brazal_aleta', 'esmalte', 'EAE2F0', '8C489D'),
    Patron(2835, 'Esclavas de corindón', 'brazal_escalon', 'franja', '39295F', 'E02B55'),
    Patron(2836, 'Cola de mantarraya', 'cola_alas', 'esmalte', 'E9E7F5', '984EBE'),
    Patron(2837, 'Cola de cascabel', 'cola_cascabel', 'franja', '453165', 'F8C358'),
    Patron(2840, 'Tocado de caracola', 'caracola', 'pliegue', 'EF9841', '822F55'),
    Patron(2841, 'Corona de gotas', 'gotas', 'esmalte', '8F2B55', 'FFD25A'),
    Patron(2842, 'Bufanda de nube', 'cuello_nube', 'pliegue', 'A62D59', 'FFCB65'),
    Patron(2843, 'Cuello de campana', 'cuello_campana', 'franja', '684794', 'FEDA5D'),
    Patron(2844, 'Mangas de globo', 'globo', 'cruce', 'B54169', 'FCE5B3'),
    Patron(2845, 'Puños de caramelo', 'brazal_rizo', 'pliegue', 'F78B36', '882B4E'),
    Patron(2846, 'Cinturón de luna', 'cinto_luna', 'esmalte', '43325C', 'F5B845'),
    Patron(2847, 'Botines de cometa', 'bota_cometa', 'franja', 'DE6533', 'FFE493'),
    Patron(2850, 'Óptica de prisma', 'visor', 'franja', '194959', '65EBDA'),
    Patron(2851, 'Receptores gemelos', 'receptor', 'rejilla', '485777', 'FCE152'),
    Patron(2852, 'Coraza de relé', 'espalda_caja', 'rejilla', '276D66', 'E7E1C4'),
    Patron(2853, 'Reflectores de fase', 'espalda_disco', 'esmalte', '435379', 'FD6945'),
    Patron(2854, 'Bobinas de pulso', 'brazal_bobina', 'lamina', '3C5272', '75FADF'),
    Patron(2855, 'Deflectores de carga', 'brazal_cuna', 'rejilla', '397B69', 'FFD248'),
    Patron(2856, 'Cinto de celdas', 'cinto_celdas', 'rejilla', '465270', '6ADCD9'),
    Patron(2857, 'Botas de muelle', 'bota_resorte', 'lamina', '196B5A', 'F4CE50'),
]
POR_ID = {p.id: p for p in PATRONES}


def seleccion(ficha):
    if ficha.get('_piezas_nuevas') != 1:
        return []
    cuerpo = int(ficha.get('cuerpo', -1))
    return [p for p in PATRONES if cuerpo in CUERPOS[p.raza] and int(ficha.get(p.clave, -1)) == p.id]
