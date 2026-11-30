#pragma once
// CACPIEZAS (28/11): piezas PROPIAS de raza (mod center hd/cac/piezas_raza.py). Se guardan en h.orig[0..3]:
// valor = Base(familia) + a + 16*b (Namek 3300, Freezer 3600, Majin 3700), dos zonas por entero (orden de ZONAS en piezas_raza.py; 0 = Base). Filas tras el
// conjunto nativo, solo con dbz3_cac_piezas_raza (OFF hasta que el usuario apruebe las hojas).
// Mantener las listas de nombres en el mismo orden de indice que los .json de mod center hd/cac/piezas_raza.
#include <string>

namespace dbz3::piezas_raza {
inline int Base(int familia) { return familia == 1 ? 3600 : familia >= 3 ? 3700 : 3300; }
struct Zona { int slot; const char* es; const char* en; int n; const char* const* nes; const char* const* nen; };

// 29/11: Namek y Freezer son RECETAS sobre partes nativas de B3 HD (la malla sale del juego del jugador).
inline constexpr const char* kNmCabEs[] = {"Antenas largas", "Antenas cortas"};
inline constexpr const char* kNmCabEn[] = {"Long antennae", "Short antennae"};
inline constexpr const char* kNmTocEs[] = {"Turbante de Piccolo", "Casco del Gran Saiyaman", "Turbante alto"};
inline constexpr const char* kNmTocEn[] = {"Piccolo turban", "Great Saiyaman helmet", "Tall turban"};
inline constexpr const char* kNmCueEs[] = {"Bufanda de Piccolo", "Collar de oro de Broly"};
inline constexpr const char* kNmCueEn[] = {"Piccolo scarf", "Broly gold collar"};
inline constexpr const char* kNmEspEs[] = {"Capa con hombreras"};
inline constexpr const char* kNmEspEn[] = {"Shoulder cape"};
inline constexpr const char* kNmTorEs[] = {"Hombreras de Namek", "Hombreras de la Fuerza Ginyu", "Hombreras de capas"};
inline constexpr const char* kNmTorEn[] = {"Namek pauldrons", "Ginyu Force pauldrons", "Layered pauldrons"};
inline constexpr const char* kNmBraEs[] = {"Brazaletes de Broly", "Pendientes Potara", "Vendas de guerrero"};
inline constexpr const char* kNmBraEn[] = {"Broly bracelets", "Potara earrings", "Warrior wraps"};
inline constexpr const char* kNmCinEs[] = {"Fajín de Kaioshin", "Faldón de Broly"};
inline constexpr const char* kNmCinEn[] = {"Supreme Kai sash", "Broly loincloth"};
inline constexpr Zona kNamek[] = {
    {0, "Antenas", "Antennae", 2, kNmCabEs, kNmCabEn}, {1, "Tocado", "Headwear", 3, kNmTocEs, kNmTocEn},
    {2, "Cuello", "Neck", 2, kNmCueEs, kNmCueEn},      {3, "Espalda", "Back", 1, kNmEspEs, kNmEspEn},
    {4, "Torso", "Torso", 3, kNmTorEs, kNmTorEn},      {5, "Complementos", "Accessories", 3, kNmBraEs, kNmBraEn},
    {6, "Cintura", "Waist", 2, kNmCinEs, kNmCinEn}};

inline constexpr const char* kFrCreEs[] = {"Cresta de Cooler", "Cresta de Cell", "Corona de cuernos"};
inline constexpr const char* kFrCreEn[] = {"Cooler crest", "Cell crest", "Horn crown"};
inline constexpr const char* kFrCuEs[] = {"Cuernos de primera forma", "Cuernos de segunda forma"};
inline constexpr const char* kFrCuEn[] = {"First-form horns", "Second-form horns"};
inline constexpr const char* kFrHoEs[] = {"Hombreras de primera forma", "Hombreras de la Fuerza Ginyu", "Púas de hombro", "Hombreras dobles"};
inline constexpr const char* kFrHoEn[] = {"First-form pauldrons", "Ginyu Force pauldrons", "Shoulder spikes", "Double pauldrons"};
inline constexpr const char* kFrBrEs[] = {"Brazaletes de Broly"};
inline constexpr const char* kFrBrEn[] = {"Broly bracelets"};
inline constexpr const char* kFrCoEs[] = {"Cola con púas"};
inline constexpr const char* kFrCoEn[] = {"Spiked tail"};
inline constexpr Zona kFreezer[] = {
    {0, "Cresta", "Crest", 3, kFrCreEs, kFrCreEn}, {1, "Cuernos", "Horns", 2, kFrCuEs, kFrCuEn},
    {3, "Hombros", "Shoulders", 4, kFrHoEs, kFrHoEn},
    {4, "Brazos", "Arms", 1, kFrBrEs, kFrBrEn},    {5, "Cola", "Tail", 1, kFrCoEs, kFrCoEn}};

// Majin (familia 3): cada pieza tiene dos mallas (cuerpo grande 34 / delgados 35-36); el indice es el mismo.
inline constexpr const char* kMjCabEs[] = {"Gorro de bufón", "Coleta majin", "Gorro de cocinero"};
inline constexpr const char* kMjCabEn[] = {"Jester hat", "Majin ponytail", "Chef hat"};
inline constexpr const char* kMjCarEs[] = {"Máscara de función"};
inline constexpr const char* kMjCarEn[] = {"Showtime mask"};
inline constexpr const char* kMjCueEs[] = {"Cuello de bufón", "Bufanda de viaje"};
inline constexpr const char* kMjCueEn[] = {"Jester collar", "Travel scarf"};
inline constexpr const char* kMjEspEs[] = {"Chaleco de Majin Buu"};
inline constexpr const char* kMjEspEn[] = {"Majin Buu vest"};
inline constexpr const char* kMjCinEs[] = {"Fajín con hebilla", "Cinturón Majin"};
inline constexpr const char* kMjCinEn[] = {"Buckled sash", "Majin belt"};
inline constexpr const char* kMjPieEs[] = {"Bombacho majin"};
inline constexpr const char* kMjPieEn[] = {"Majin baggy pants"};
inline constexpr const char* kMjPiesEs[] = {"Botas de bufón"};
inline constexpr const char* kMjPiesEn[] = {"Jester boots"};
inline constexpr Zona kMajin[] = {
    {0, "Tocado", "Headwear", 3, kMjCabEs, kMjCabEn}, {1, "Cara", "Face", 1, kMjCarEs, kMjCarEn},
    {2, "Cuello", "Neck", 2, kMjCueEs, kMjCueEn},     {3, "Espalda", "Back", 1, kMjEspEs, kMjEspEn},
    {4, "Cintura", "Waist", 2, kMjCinEs, kMjCinEn},   {5, "Piernas", "Legs", 1, kMjPieEs, kMjPieEn},
    {6, "Pies", "Feet", 1, kMjPiesEs, kMjPiesEn}};
// Buu gordo (cuerpo 34, "familia" 4 solo para estas filas): sin Espalda, su capa de combate va aparte del modelo y no se apila.
// El chaleco y el cinturon Majin son del propio Buu gordo: en el 34 la cintura solo ofrece el fajin.
inline constexpr Zona kMajinGordo[] = {kMajin[0], kMajin[1], kMajin[2], {4, "Cintura", "Waist", 1, kMjCinEs, kMjCinEn}, kMajin[5], kMajin[6]};
inline int FamiliaPropia(int familia, int cuerpo) { return familia == 3 && cuerpo == 34 ? 4 : familia; }

// familia de razas_b3: 1 Freezer, 2 Namek, 3 Majin (4 = Majin del cuerpo 34, ver FamiliaPropia)
inline int Numero(int familia) { return familia == 1 ? 5 : familia == 2 ? 7 : familia == 3 ? 7 : familia == 4 ? 6 : 0; }
inline const Zona& ZonaDe(int familia, int k) {
  return familia == 1 ? kFreezer[k] : familia == 3 ? kMajin[k] : familia == 4 ? kMajinGordo[k] : kNamek[k];
}

inline int Leer(int familia, const int (&orig)[4], int slot) {
  const int v = orig[slot / 2] - Base(familia);
  if (v < 0 || v >= 256) return 0;
  return slot % 2 ? v / 16 : v % 16;
}
inline void Poner(int familia, int (&orig)[4], int slot, int idx) {
  int a = Leer(familia, orig, slot / 2 * 2), b = Leer(familia, orig, slot / 2 * 2 + 1);
  (slot % 2 ? b : a) = idx;
  orig[slot / 2] = a || b ? Base(familia) + a + 16 * b : -1;
}
inline void Cambiar(int familia, int (&orig)[4], int k, int paso) {
  const Zona& z = ZonaDe(familia, k);
  const int n = z.n + 1;
  Poner(familia, orig, z.slot, ((Leer(familia, orig, z.slot) + paso) % n + n) % n);
}
inline std::string Nombre(int familia, const int (&orig)[4], int k, bool ingles) {
  const Zona& z = ZonaDe(familia, k);
  const int i = Leer(familia, orig, z.slot);
  if (i <= 0 || i > z.n) return ingles ? "Base" : "Base";
  return ingles ? z.nen[i - 1] : z.nes[i - 1];
}
}  // namespace dbz3::piezas_raza
