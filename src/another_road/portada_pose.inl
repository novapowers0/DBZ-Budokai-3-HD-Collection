// SPDX-License-Identifier: MIT
// Esqueleto TRX del traje 0. Solo se sustituyen los canales de este actor durante su dibujo.
static std::array<uint32_t, 128> locales{};
static int numLocales = 0;
void RestaurarPortada(uint8_t* base, const Actor& a) {
  for (int i = 0; i < numLocales; i++) REX_STORE_U32(a.modelo + 8 + 4 * i, locales[i]);
  numLocales = 0;
}
void PosePortada(uint8_t* base, Actor& a, float t) {
  auto tabla = REX_LOAD_U32(a.modelo + 1032);
  uint32_t awg = REX_LOAD_U32(a.modelo + 4), ejes = REX_LOAD_U32(awg + 20);
  if (ejes < awg) ejes += awg;
  int n = int(std::min(128u, uint32_t(REX_LOAD_U32(awg + 16))));
  if (n != 48 || !tabla || !ejes || std::memcmp(base + awg + 64 + 32, "TRX_WAIST", 9) != 0) return;
  int padre[128]{};
  for (int i = 0; i < n; ++i) {
    uint32_t p = REX_LOAD_U32(ejes + i * 80 + 64);
    if (p && p < awg) p += awg;
    padre[i] = p && p >= ejes && (p - ejes) / 80 < unsigned(i) ? int((p - ejes) / 80) : -1;
  }
  bool cambia[128]{};
  auto rotar = [&](int h, int eje, float grados) {
    if (h < 0 || h >= n || eje < 0 || eje > 2) return;
    cambia[h] = true;
    const int x = (eje + 1) % 3, y = (eje + 2) % 3;
    float c = std::cos(grados * .01745329f), s = std::sin(grados * .01745329f);
    float px = nativo::Real(base, tabla + 64 * h + 48 + 4 * x), py = nativo::Real(base, tabla + 64 * h + 48 + 4 * y);
    for (int i = h; i < n; ++i) {
      int j = i;
      while (j > h) j = padre[j];
      if (j != h) continue;
      for (int l = 0; l < 4; l++) {
        uint32_t o = tabla + 64 * i + l * 16;
        float a0 = l == 3 ? px : 0, b0 = l == 3 ? py : 0;
        float u = nativo::Real(base, o + 4 * x) - a0, v = nativo::Real(base, o + 4 * y) - b0;
        PonReal(base, o + 4 * x, a0 + u * c - v * s);
        PonReal(base, o + 4 * y, b0 + u * s + v * c);
      }
    }
  };
  // Desde el cuadro 0 del reposo común. Cintura, pecho y mirada, apoyos y brazos.
  // Los ángulos están en grados, en los ejes del modelo antes del giro de la cámara.
  struct Giro {
    int hueso, eje;
    float grados;
  };
  static constexpr Giro pose[] = {
      {1, 0, -6.0732f},   {1, 1, 46.1724f},   {1, 2, 3.1807f},    {3, 0, -26.5052f},  {3, 1, -7.167f},
      {3, 2, 2.8912f},    {24, 0, 14.0892f},  {24, 1, -10.7259f}, {24, 2, 11.7781f},  {25, 0, 44.2178f},
      {25, 1, -33.846f},  {25, 2, -23.8036f}, {35, 0, 56.962f},   {35, 1, -7.2568f},  {35, 2, -32.7222f},
      {37, 0, -58.4762f}, {37, 1, -7.6474f},  {37, 2, 3.4857f},   {38, 0, 6.4027f},   {38, 1, 5.1397f},
      {38, 2, 5.2035f},   {42, 0, 32.721f},   {42, 1, 11.5621f},  {42, 2, 17.0984f},  {44, 0, -59.0752f},
      {44, 1, 7.5264f},   {44, 2, -3.6881f},  {45, 0, 27.032f},   {45, 1, -12.1896f}, {45, 2, -17.7062f},
      {5, 0, 91.8115f},   {5, 1, -13.5984f},  {5, 2, -57.886f},   {7, 0, 28.5512f},   {7, 1, -3.2452f},
      {7, 2, 20.9937f},   {8, 0, 29.4472f},   {8, 1, -8.5608f},   {8, 2, 12.7869f},   {12, 0, 21.2628f},
      {12, 1, 39.3829f},  {12, 2, 46.4846f},  {14, 0, 34.0213f},  {14, 1, 5.1021f},   {14, 2, -24.8601f},
      {15, 0, 29.7979f},  {15, 1, 8.7101f},   {15, 2, -12.9726f}, {25, 0, -23.0f},    {25, 1, -6.0f},
      {5, 0, 15.0f},      {12, 0, 13.0f},     {7, 2, -12.0f},     {14, 2, 12.0f},     {8, 0, 26.0f},
      {15, 0, 26.0f},     {26, 0, -8.0f},     {42, 0, 6.0f},      {44, 0, -3.0f},     {45, 0, -3.0f},
      {18, 2, -2.0f},     {3, 2, 3.0f},       {24, 2, -2.0f},     {26, 0, 3.0f}};
  for (const auto& g : pose) rotar(g.hueso, g.eje, g.grados);
  float aire = std::sin(1.74f * t), brisa = .65f * std::sin(2.4f * t) + .35f * std::sin(4.3f * t);
  rotar(25, 0, -13.f);
  rotar(25, 1, 3.f);
  rotar(3, 0, .52f * aire);
  rotar(24, 0, -.31f * aire);
  rotar(25, 1, .65f * std::sin(t * .72f));
  rotar(20, 0, 2.4f * brisa);
  rotar(22, 0, -2.8f * brisa);
  // No escribir en el banco común. Una entrada ocupa 128 bytes e incluye escala y traslación.
  static const uint32_t copia = dbz3::roster::GuestAlloc(128 * 128);
  if (!copia) return;
  numLocales = n;
  for (int i = 0; i < n; ++i) {
    locales[i] = REX_LOAD_U32(a.modelo + 8 + 4 * i);
    if (padre[i] < 0 || !cambia[i]) continue;
    auto hijo = nativo::LeerMatriz(base, tabla + 64 * i);
    auto sup = nativo::LeerMatriz(base, tabla + 64 * padre[i]);
    uint32_t d = copia + 128 * i;
    if (!locales[i]) continue;
    std::memcpy(base + d, base + locales[i], 128);
    for (int k = 0; k < 3; ++k)
      for (int j = 0; j < 3; ++j) {
        float v = 0;
        for (int l = 0; l < 3; l++) v += hijo[k * 4 + l] * sup[j * 4 + l];
        PonReal(base, d + 16 * k + 4 * j, v);
      }
    // Las piezas rígidas leen también el cuaternión (+64), no solo la matriz.
    auto m = nativo::LeerMatriz(base, d);
    int h = 0;
    if (m[5] > m[0]) h = 1;
    if (m[10] > m[5 * h]) h = 2;
    float q[4]{};
    const float tr = m[0] + m[5] + m[10];
    if (tr > 0) {
      q[3] = .5f * std::sqrt(1 + tr);
      q[0] = (m[6] - m[9]) / (4 * q[3]);
      q[1] = (m[8] - m[2]) / (4 * q[3]);
      q[2] = (m[1] - m[4]) / (4 * q[3]);
    } else {
      int j = (h + 1) % 3, k = (h + 2) % 3;
      q[h] = .5f * std::sqrt(1 + 2 * m[h * 5] - tr);
      q[j] = (m[h * 4 + j] + m[j * 4 + h]) / (4 * q[h]);
      q[k] = (m[h * 4 + k] + m[k * 4 + h]) / (4 * q[h]);
      q[3] = (m[j * 4 + k] - m[k * 4 + j]) / (4 * q[h]);
    }
    for (int k = 0; k < 4; ++k) PonReal(base, d + 64 + 4 * k, q[k]);
    REX_STORE_U32(a.modelo + 8 + 4 * i, d);
  }
}
