// B2 PAL, Templo (indice ELF 6, objeto 0). 1ACDF0 acumula la velocidad
// de 3728B0. 1ACD10 y 1A9390 la publican para el programa VU de la fuente.
// HD 82081418 + 82080DA8 ya copiaron el VB a la GPU: AWG+40 ahora apunta
// al objeto de dibujo. 82094788 toma el canal (flags >> 22) & 15, escribe
// +136/+140 en el descriptor y 82097290 lo manda como VS c13.xy.
struct B2AguaHD {
  std::array<uint32_t,7> partes{};
  size_t cuenta = 0;
  float fase = 0;

  void Paso(float dt) {
    if (!(dt > 0) || !std::isfinite(dt)) return;
    fase -= 0.012f * dt;
    if (fase < 0) fase = 1; // PAL reinicia en 1, no conserva el resto.
  }

  // La fuente de CMN 23 tiene 24 huesos, 16 materiales y 6593 ventanas.
  // Validar el layout de amo2awo y el nombre; no buscar bytes fuera del AWG.
  bool EsAgua(uint8_t* base, uint32_t g, uint32_t parte) {
    if (g < 0x40000000u || g > 0x50000000u - 333392 || parte < g + 64 || parte > g + 17680 - 96 ||
        REX_LOAD_U32(g + 16) != 24 || REX_LOAD_U32(g + 36) != 16 || REX_LOAD_U32(g + 44) != 6593 * 44 ||
        REX_LOAD_U32(parte + 28) != 44 || std::memcmp(base + parte + 57, "BBGRDA_", 7) ||
        REX_LOAD_U32(g + 48) != g + 307772) return false;
    const uint32_t mat = REX_LOAD_U16(parte + 20);
    if (mat >= 16 || REX_LOAD_U32(g + 32) != g + 832) return false;
    const uint32_t m = g + 832 + 80 * mat, tex = REX_LOAD_U32(m + 48);
    if (REX_LOAD_U32(m + 56) != 0x804008B6u || REX_LOAD_U32(m + 60) != 0x804008B6u ||
        REX_LOAD_U32(m + 68) != 0x44 || (tex != 18 && tex != 19)) return false;
    const uint32_t primero = REX_LOAD_U32(parte + 40), n = REX_LOAD_U32(parte + 44);
    if (!n || n > 103 || primero > 6593 - n) return false;
    if (std::find(partes.begin(), partes.end(), parte) == partes.end()) {
      if (cuenta == partes.size()) return false;
      partes[cuenta++] = parte;
      REXLOG_INFO("dbz3 B2 Kami agua PAL: parte {} ventanas {} V={:.6f} canal=1", cuenta, n, fase);
    }
    return true;
  }
};
