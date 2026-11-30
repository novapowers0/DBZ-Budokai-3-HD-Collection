"""Autocomprobacion SIN juego del progreso de capitulos B1 (TRG1-F2, paso 7 de ABRIR_B1.md).

Compila con clang un programa de prueba que incluye src/historia_b1_progreso.h (la misma logica que usa
src/pasarela_misiones.cpp) y lo ejecuta sobre un progreso.toml simulado; ademas revisa en el fuente que:
  - las constantes de pasarela_misiones.cpp coinciden con las del header (hay static_assert, se comprueba que existe),
  - las claves nuevas (b1_hecho*, b1_ultimo) solo se escriben por GuardarProgreso de la Pasarela (nada del save nativo),
  - todo el menu B1 sigue detras de HistoriaB1Activa().
Uso: python -B tools/verificar_historia_b1_progreso.py     (sale 0 si todo cuadra)
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CLANG = shutil.which('clang++') or 'clang++'

PRUEBA = r'''
#include "historia_b1_progreso.h"
#include <cstdio>
#include <map>
using namespace dbz3::pasarela::b1prog;
static int fallos = 0;
#define CK(c) do { if (!(c)) { std::printf("FALLO linea %d: %s\n", __LINE__, #c); ++fallos; } } while (0)
int main() {
  static_assert(kCapsSaga[0] + kCapsSaga[1] + kCapsSaga[2] == kCaps, "29 capitulos");
  static_assert(kBase[1] == kCapsSaga[0] && kBase[2] == kCapsSaga[0] + kCapsSaga[1], "bases");
  // 1. SagaDe/Local ida y vuelta en los 29 capitulos
  for (int c = 0; c < kCaps; ++c) CK(kBase[SagaDe(c)] + Local(c) == c && Local(c) >= 0 && Local(c) < kCapsSaga[SagaDe(c)]);
  CK(SagaDe(0) == 0 && SagaDe(6) == 0 && SagaDe(7) == 1 && SagaDe(16) == 1 && SagaDe(17) == 2 && SagaDe(28) == 2);
  // 2. Partida nueva: solo el 1 abierto; un save corrupto no rompe nada
  CK(Abiertos(1, 0) == 1 && Abiertos(0, 0) == 1 && Abiertos(-5, 1) == 1 && Abiertos(99, 0) == 7 && Abiertos(99, 2) == 12);
  // 3. Superar capitulos en orden: abre de uno en uno y marca hechos; el ultimo de cada saga no se pasa
  std::map<std::string, int> save;   // progreso.toml simulado
  for (int c = 0; c < kCaps; ++c) {
    const int s = SagaDe(c), li = Local(c);
    const int ab = save.count(ClaveAbiertos(s)) ? save[ClaveAbiertos(s)] : 1;
    CK(Abiertos(ab, s) >= li + 1);   // el capitulo que se juega estaba abierto
    save[ClaveAbiertos(s)] = AbiertosTras(ab, s, li);
    save[ClaveHechos(s)] = HechosTras(save.count(ClaveHechos(s)) ? save[ClaveHechos(s)] : 0, li);
    CK(save[ClaveAbiertos(s)] == std::min(kCapsSaga[s], li + 2));
  }
  for (int s = 0; s < kSagas; ++s) {
    CK(save[ClaveAbiertos(s)] == kCapsSaga[s]);
    CK(save[ClaveHechos(s)] == (1 << kCapsSaga[s]) - 1);
    for (int li = 0; li < kCapsSaga[s]; ++li) CK(Hecho(save[ClaveHechos(s)], li));
  }
  // 4. Rejugar uno antiguo no cierra capitulos ni borra hechos; saltarse uno (save a mano) no abre de mas que li+2
  CK(AbiertosTras(5, 0, 1) == 5);
  CK(AbiertosTras(1, 1, 3) == 5);
  CK(HechosTras(0b101, 1) == 0b111 && HechosTras(-1, 0) == 1);
  CK(!Hecho(0, 0) && !Hecho(-3, 2) && Hecho(0b100, 2) && !Hecho(0b100, 1));
  // 5. Cursor del Contents: ultimo capitulo (1..29), recortado a lo abierto
  CK(CursorDe(0, 1).saga == 0 && CursorDe(0, 1).fila == 0);
  CK(CursorDe(30, 1).saga == 0 && CursorDe(-1, 1).fila == 0);
  auto k = CursorDe(11, 3);   // global 10 = saga 2, local 3
  CK(k.saga == 1 && k.fila == 2);   // solo hay 3 abiertos: fila 2, no 3
  k = CursorDe(11, 9);
  CK(k.saga == 1 && k.fila == 3);
  k = CursorDe(29, 99);
  CK(k.saga == 2 && k.fila == 11);
  // 6. Claves: distintas entre si y de las del save de la saga directa
  CK(ClaveAbiertos(0) == "b1_cap0" && ClaveHechos(2) == "b1_hecho2" && std::string(ClaveUltimo()) == "b1_ultimo");
  std::printf(fallos ? "FALLOS %d\n" : "PROGRESO B1 OK\n", fallos);
  return fallos ? 1 : 0;
}
'''


def main():
    fallos = []
    src = (ROOT / 'src' / 'pasarela_misiones.cpp').read_text(encoding='utf-8', errors='replace')
    if 'static_assert(b1prog::kCaps == kCapsB1' not in src:
        fallos.append('falta el static_assert de constantes en pasarela_misiones.cpp')
    # las constantes del cpp = las del header (sin static_assert tambien se mira aqui)
    m = re.search(r'kCapsSaga\[kSagasB1\] = \{(\d+), (\d+), (\d+)\}, kCapsBase\[kSagasB1\] = \{(\d+), (\d+), (\d+)\}', src)
    h = (ROOT / 'src' / 'historia_b1_progreso.h').read_text(encoding='utf-8')
    mh = re.search(r'kCapsSaga\[kSagas\] = \{(\d+), (\d+), (\d+)\}, kBase\[kSagas\] = \{(\d+), (\d+), (\d+)\}', h)
    if not m or not mh or m.groups() != mh.groups():
        fallos.append(f'constantes distintas cpp={m and m.groups()} header={mh and mh.groups()}')
    # el progreso solo se guarda en la Pasarela
    for clave in ('b1_hecho', 'b1_ultimo'):
        if re.search(r'\bSaveDevice|\bXamUser|user_data/dbz3/save', h):
            fallos.append('el header toca el save nativo')
    if 'if (m == kSagaB1 && !HistoriaB1Activa()) return;' not in src and 'if (!HistoriaB1Activa()) return false;' not in src:
        fallos.append('el menu B1 ya no esta detras de HistoriaB1Activa()')
    if 'GuardarProgreso(b1prog::ClaveUltimo()' not in src or 'b1prog::HechosTras' not in src or 'b1prog::CursorDe' not in src:
        fallos.append('pasarela_misiones.cpp no usa las tres piezas de progreso')

    with tempfile.TemporaryDirectory() as d:
        cpp, exe = Path(d, 'prueba.cpp'), Path(d, 'prueba.exe')
        cpp.write_text(PRUEBA, encoding='utf-8')
        r = subprocess.run([CLANG, '-std=c++20', '-Wall', '-Wextra', '-I', str(ROOT / 'src'), str(cpp), '-o', str(exe)],
                           capture_output=True, text=True)
        if r.returncode:
            print(r.stdout, r.stderr)
            fallos.append('no compila la prueba')
        else:
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            print(r.stdout.strip())
            if r.returncode:
                fallos.append('la prueba de progreso falla')
    for f in fallos:
        print('FALLO:', f)
    print('RESULTADO:', 'OK' if not fallos else f'{len(fallos)} FALLOS')
    return 1 if fallos else 0


if __name__ == '__main__':
    sys.exit(main())
