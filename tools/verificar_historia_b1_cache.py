"""TRG1-ABRIR12: verificador SIN juego del generador de cache B1 del port (src/historia_b1_cache.inl).
Compila un exe con el lector REAL de ISO/AFS del port (Iso, AfsPs2, HijoAmb de src/pasarela_b1.cpp) + el generador,
rehace las 38 escenas desde la ISO PAL con las recetas de `mod center hd/historia_b1` en una carpeta temporal y las
compara byte a byte con las caches hechas a mano (TRG2/cache_38). Sale 0 si todo es identico.
Uso: python -B tools/verificar_historia_b1_cache.py [--tmp D:/tmp/b1cache_verif] [--caches ...] [--iso ...]"""
import argparse
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from historia_b1_juez import _clang_cmd  # noqa: E402  (mismo clang y banderas que el build dual)
from historia_b1_receta import ISO  # noqa: E402


def tramo(texto, desde, hasta):
    i = texto.index(desde)
    return texto[i:texto.index(hasta, i)]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--tmp', type=Path, default=Path('D:/tmp/b1cache_verif'))
    ap.add_argument('--caches', type=Path, default=Path('E:/DBZ3HD_trabajo/fabrica/TRG2/cache_38'))
    ap.add_argument('--iso', type=Path, default=ISO)
    a = ap.parse_args()
    a.tmp.mkdir(parents=True, exist_ok=True)
    b1 = (ROOT / 'src/pasarela_b1.cpp').read_text(encoding='utf-8')
    h = (ROOT / 'src/pasarela.h').read_text(encoding='utf-8')
    abrir = tramo(b1, 'bool AfsPs2::AbrirUna(', 'int CuantasAmt(')
    cpp = ('#include <algorithm>\n#include <cctype>\n#include <chrono>\n#include <cstdint>\n#include <cstdio>\n#include <cstring>\n'
           '#include <filesystem>\n#include <fstream>\n#include <iostream>\n#include <map>\n#include <memory>\n#include <sstream>\n'
           '#include <string>\n#include <vector>\nnamespace dbz3::pasarela {\nnamespace {\nconstexpr uint32_t kSector = 2048;\n'
           + tramo(b1, 'std::string Lower(std::string s)', '// ISO 9660 de solo lectura')
           + tramo(b1, 'class Iso {', 'std::string BootElf(') + '}\n'
           + tramo(h, 'class AfsPs2 {', 'std::vector<uint8_t> HijoAmb(').replace('struct Impl;\n', 'struct Impl;\n public:\n')
           + tramo(b1, 'struct AfsPs2::Impl', 'bool AfsPs2::Abrir(')
           + 'bool AfsPs2::Abrir(const std::filesystem::path& j, const std::string& a) { return AbrirUna(j, a); }\n'
           + abrir
           + '#include "historia_b1_cache.inl"\n}\n'
           'int main(int argc, char** argv) {\n  int fallos = 0;\n'
           '  for (int i = 4; i < argc; ++i) {\n    const int spx = std::atoi(argv[i]);\n    std::string e;\n'
           '    const auto d = std::filesystem::path(argv[3]) / ("escena_" + std::to_string(spx));\n'
           '    if (!dbz3::pasarela::GenerarCacheB1(argv[1], argv[2], spx, d, e)) { std::cout << spx << " FALLO " << e << "\\n"; ++fallos; }\n'
           '  }\n  return fallos;\n}\n')
    fuente = a.tmp / 'gen_cache_b1.cpp'
    fuente.write_text(cpp, encoding='utf-8')
    exe = a.tmp / 'gen_cache_b1.exe'
    subprocess.run(f'{_clang_cmd("pasarela_b1.cpp")} -I"{ROOT / "src"}" -O2 -fuse-ld=lld "{fuente}" -o "{exe}"',
                   shell=True, check=True, cwd=ROOT)
    escenas = sorted(int(p.name.split('_')[1]) for p in a.caches.glob('escena_*'))
    salida = a.tmp / 'caches'
    if salida.exists():   # corrida anterior: se aparta, no se borra
        salida.rename(a.tmp / f'caches_previa_{len(list(a.tmp.glob("caches_previa_*")))}')
    salida.mkdir()
    r = subprocess.run([str(exe), str(a.iso), str(ROOT / 'mod center hd/historia_b1'), str(salida)] + [str(n) for n in escenas])
    malos = 0
    for n in escenas:
        ref, gen = a.caches / f'escena_{n}', salida / f'escena_{n}'
        nombres = {p.name for p in ref.iterdir()}
        hechos = {p.name for p in gen.iterdir()} if gen.is_dir() else set()
        dif = [x for x in sorted(nombres) if x not in hechos or (ref / x).read_bytes() != (gen / x).read_bytes()]
        dif += sorted(hechos - nombres)
        if dif:
            malos += 1
            print(n, 'DISTINTO', dif[:5])
    print(f'{len(escenas) - malos}/{len(escenas)} escenas identicas byte a byte (exe codigo {r.returncode})')
    return 1 if malos or r.returncode else 0


if __name__ == '__main__':
    sys.exit(main())
