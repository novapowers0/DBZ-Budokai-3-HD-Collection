"""PM-23: cotejo offline de la carga de las nueve fases, con el ELF PAL y C++ del port."""
import argparse
import json
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

import b2_juez
from b2_oraculo import original as orig

TOOLS = Path(__file__).resolve().parent
ESTADOS = Path('E:/DBZ3HD_trabajo/A2/sstates')


def tramo(src, inicio, fin):
    if src.count(inicio) != 1:
        raise ValueError(f'ancla no única: {inicio}')
    a = src.index(inicio)
    return src[a:src.index(fin, a + len(inicio))]


def arnes(src):
    """Extrae código real; si cambia la estructura preferimos error antes que emularla."""
    constantes = tramo(src, 'constexpr int kGoku = ', ';') + ';'
    ficha = tramo(src, 'struct Ficha {', '\n};') + '\n};'
    objeto = tramo(src, 'struct Objeto {', '\n};') + '\n};'
    recalc = tramo(src, 'void RecalcularSlots() {', '\n}') + '\n}'
    activa = tramo(src, 'bool Activa(const Ficha& f) {', '\n')
    bandera = tramo(src, 'bool Bandera(int n) {', '\n')
    condiciones = tramo(src, 'bool Condiciones(const std::vector<int>& r, size_t desde) {', '\n}') + '\n}'
    ensuelo = tramo(src, 'bool EnSuelo(const Objeto& o) {', '\n')
    rng = tramo(src, 'uint32_t B2Rng(uint32_t bits) {', '\n}') + '\n}'
    rng_auto = tramo(src, 'bool B2RngAutocomprobacion() {', '\n}\n') + '\n}'
    t2 = tramo(src, '  for (uint32_t p = 1; p < n2; ++p) {', '\n  }\n') + '\n  }'
    t8 = tramo(src, '  for (uint32_t i = 0; i < n8; ++i) {\n    const size_t p = u32(o8', '\n  }\n') + '\n  }'
    empezar = tramo(src, 'void Empezar() {', '\n}')
    inicio = tramo(empezar, '  g_f = g_d.piezas;', '  g_sel = 0;')
    (inicio, n) = re.subn(r'^  g_buscada\.assign\(.+?\);\n', '', inicio, flags=re.M)
    if n != 1:
        raise ValueError('cambió el contrato del arnés: g_buscada')
    # Bolas de la fase: cuerpo literal de la rama `else` (no reanudada) de Empezar.
    bolas = tramo(empezar, '    B2RngAutocomprobacion();', '\n  }\n  g_turno')
    serial = tramo(src, '  j += ",\\"piezas\\":[";', '  j += ",\\"script\\":{\\"id\\":";')
    return '''#define _CRT_SECURE_NO_WARNINGS
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>
#define REXLOG_WARN(...)
#define REXLOG_INFO(...)
#define REXCVAR_GET(name) name
''' + '\n'.join((constantes, ficha, objeto, 'std::vector<Ficha> g_f;', recalc, activa,
                   'std::vector<uint32_t> g_banderas(64, 0);', bandera, condiciones, ensuelo,
                   'uint32_t g_b2_rng = 0x87654321u;', rng, rng_auto)) + '''
std::vector<std::array<int, 2>> g_bolas_fase;
int g_bolas = 0, g_bolas_ini = 0;
bool g_radar = false;
int main(int argc, char** argv) {
  if (argc != 4 || (std::string(argv[2]) != "0" && std::string(argv[2]) != "1")) return 2;
  const bool dbz3_b2_pm23_slot_inicial_pal = argv[2][0] == '1';
  const auto leer = [](const char* ruta) {
    std::ifstream in(ruta, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), {});
  };
  const std::vector<uint8_t> y = leer(argv[1]), x = leer(argv[3]);
  const auto u16 = [&](size_t o) -> int {return y.at(o) | (int(y.at(o+1)) << 8);};
  const uint32_t n1 = u16(0), n2 = u16(2), o2 = 4;
  if (y.size() != o2 + 40*n2) return 2;
  // fichero extra: u32 ncasos, (semilla, mascara)*ncasos, fase, banderas[64], n8, u32 largo, bytes T8 (tabla de punteros desde 0)
  size_t xo = 0;
  const auto xu32 = [&]() { uint32_t v = x.at(xo) | (uint32_t(x.at(xo+1)) << 8) | (uint32_t(x.at(xo+2)) << 16) | (uint32_t(x.at(xo+3)) << 24); xo += 4; return v; };
  const uint32_t ncasos = xu32();
  std::vector<std::array<uint32_t, 2>> casos;
  for (uint32_t k = 0; k < ncasos; ++k) { const uint32_t s = xu32(), m = xu32(); casos.push_back({s, m}); }
  const int fase_x = int(xu32());
  for (auto& w : g_banderas) w = xu32();
  const uint32_t n8 = xu32(), largo8 = xu32(), o8 = 0;
  struct { std::vector<Ficha> piezas; std::vector<Objeto> objetos; int fase = 0; } d;
  auto& g_d = d;
  g_d.fase = fase_x;
  {
    const std::vector<uint8_t> y(x.begin() + std::ptrdiff_t(xo), x.begin() + std::ptrdiff_t(xo + largo8));
    const auto u16 = [&](size_t o) -> int {return y.at(o) | (int(y.at(o+1)) << 8);};
    const auto u32 = [&](size_t o) -> uint32_t {return y.at(o) | (uint32_t(y.at(o+1)) << 8) | (uint32_t(y.at(o+2)) << 16) | (uint32_t(y.at(o+3)) << 24);};
''' + t8 + '''
  }
  int g_jefe = -1;
  std::vector<Objeto> g_obj;
''' + t2 + '\n' + inicio + '''
  const auto N = [](int v) { return std::to_string(v); };
  const auto B = [](bool v) { return v ? "true" : "false"; };
  for (const auto& caso : casos) {
    g_b2_rng = caso[0];
    g_bolas = int(caso[1]);
    g_bolas_fase.clear();
    const bool reanudada = false;
    (void)reanudada;
    {
''' + bolas + '''
    }
    std::string j;
''' + serial + '''
    j += ",\\"semilla_caso\\":" + std::to_string(caso[0]) + ",\\"mascara_caso\\":" + N(int(caso[1]));
    j += ",\\"suelo\\":[";
    for (size_t i = 0; i < g_obj.size(); ++i) j += std::string(i ? "," : "") + B(EnSuelo(g_obj[i]));
    j += "],\\"colocadas\\":[";
    for (size_t i = 0; i < g_bolas_fase.size(); ++i)
      j += std::string(i ? "," : "") + "[" + N(g_bolas_fase[i][0]) + "," + N(g_bolas_fase[i][1]) + "]";
    j += "]";
    std::cout << '{' << j.substr(1) << "}\\n";
  }
}
'''


def pal(base):
    cpu = base.cpu({0x2791A0})
    cpu.hooks[0x123C18] = orig.memset
    board = cpu.r32(0x3A45A8)
    n1, n2, o2 = (cpu.r32(board + x) for x in (0x20, 0x28, 0x2C))
    if not (1 < n1 <= 512 and 1 < n2 <= 32 and 0 < o2 <= len(cpu.m) - n2 * 40):
        raise ValueError('tabla T2 fuera del contrato PAL conocido')
    t2 = struct.pack('<HH', n1, n2) + bytes(cpu.m[o2:o2 + n2 * 40])
    orig.invoke(cpu, 0x2791A0)
    piezas = []
    for i in range(1, n2):
        row, rec = o2 + 40*i, 0x69B7A0 + 0x24*i
        cas = cpu.r16(rec + 8)
        if not 0 < cas < n1:
            continue
        flags = cpu.r16(rec + 6) & 15
        piezas.append(dict(n=i, c=cpu.r16(rec+4), bando=cpu.r8(row+2), barras=cpu.r8(rec+1),
                           barras_max=cpu.r8(row+0xB), casilla=cas, slot=cpu.r8(rec+0xC),
                           fuera=flags == 0, en_juego=flags == 2, estado0=0))
    return t2, piezas, orig.trace(cpu)


M32 = 0xFFFFFFFF


def lfsr_atras(s, pasos=32):
    """Inverso exacto de un paso del azar de tablero 0x12E4E0 (s' = s<<1 | (s31 ^ s4))."""
    for _ in range(pasos):
        b = s & 1
        s = (s >> 1) | ((b ^ ((s >> 5) & 1)) << 31)
    return s & M32


def lfsr_adelante(s, pasos=32):
    for _ in range(pasos):
        s = ((s << 1) | (((s >> 31) ^ (s >> 4)) & 1)) & M32
    return s


def colocar(base, semilla, mascara):
    """ELF 0x27CF00 (FUN_0027cf00 = limpia 0x69BC20/0x69BC60 + 0x27CD40 objetos + 0x27BD80 Bolas) sobre una copia."""
    c = base.cpu({0x27CF00, 0x27CD40, 0x27BD80, 0x12E4E0})
    c.hooks[0x123C18] = orig.memset
    c.w32(base.gp - 0x7FE8, semilla)
    if mascara is not None:
        c.w8(0x6992DD, mascara)
    orig.invoke(c, 0x27CF00)
    return c


def estado_colocacion(c, base):
    gp = base.gp
    flags, tabla = bytes(c.m[0x69BC20:0x69BC60]), bytes(c.m[0x69BC60:0x69BCE0])
    salida = bytes(c.m[gp - 0x72C8:gp - 0x72C8 + 6])   # (indice objeto T8, numero de Bola 1..7) x3; 0xFF = nada
    return flags, tabla, salida


def objetos_bolas(c, base, flags, salida, n1):
    """Objetos y Bolas del original, en el formato del volcado del port (casilla, tipo, visible, enterrado, hecho + suelo)."""
    board = c.r32(0x3A45A8)
    n8, p8 = c.r32(board + 0x58), c.r32(board + 0x5C)
    objetos, suelo, crudos = [], [], []
    for i in range(n8):
        p = c.r32(p8 + 4 * i)
        cas = c.r16(p)
        nb = c.r32(p + 8)
        crudos.append((cas, p, nb))
        if not 0 < cas < n1:   # mismo filtro que Cargar del port
            continue
        objetos.append(dict(casilla=cas, tipo=c.r8(p + 4), valor=c.r8(p + 5), visible=c.r8(p + 3) != 0,
                            enterrado=c.r8(p + 2) != 0, hecho=flags[i] == 0xFF))
        suelo.append(flags[i] == 1)
    colocadas = []
    for k in range(3):
        idx, num = salida[2 * k], salida[2 * k + 1]
        if idx != 0xFF and idx < n8:
            colocadas.append([crudos[idx][0], num - 1])
    return objetos, suelo, colocadas, n8


def t8_crudo(c):
    """T8 del original como buffer {tabla de punteros desde 0, registros}: lo come el cargador real del port."""
    board = c.r32(0x3A45A8)
    n8, p8 = c.r32(board + 0x58), c.r32(board + 0x5C)
    tabla, cuerpo = bytearray(), bytearray()
    base_regs = 4 * n8
    for i in range(n8):
        p = c.r32(p8 + 4 * i)
        nb = min(c.r32(p + 8), 16)
        tabla += struct.pack('<I', base_regs + len(cuerpo))
        cuerpo += bytes(c.m[p:p + 12 + 4 * nb]) + bytes(16)   # holgura: el cargador exige p+16+4b <= tamano
    return n8, bytes(tabla + cuerpo)


def doc(fase, piezas, fuente, objetos=None, bolas=None):
    d = dict(formato='b2-state-v1', carril='original' if fuente == 'elf_pal' else 'nativo',
             fuente=fuente, entrada_id=f'S{fase}', evento=1, fase=fase, hito='carga', piezas=piezas,
             turno=None, fase_actual=fase-1, fase_rival=None, script={'codigo': None, 'guion_siguiente': None})
    if objetos is not None:
        d['objetos'] = objetos
    if bolas is not None:
        d['bolas'] = bolas
    return d


def guardar(path, data):
    with path.open('x', encoding='utf-8', newline='\n') as f:
        f.write(json.dumps(data, ensure_ascii=True) + '\n')


def colocacion(base, out, fase):
    """Casos (semilla, mascara) del ELF para objetos 0x27CD40 y Bolas 0x27BD80, y el fichero extra del arnes."""
    gp = base.gp
    c0 = base.cpu()
    board = c0.r32(0x3A45A8)
    n1 = c0.r32(board + 0x20)
    guardado = estado_colocacion(c0, base)
    semilla_ahora, mascara0 = c0.r32(gp - 0x7FE8), c0.r8(0x6992DD)
    fase_ram = c0.r8(0x6992DA)
    radar = bool(c0.r8(0x6992DC) & 2)
    if fase_ram != fase - 1:
        raise ValueError(f'fase {fase}: 0x6992DA={fase_ram}')
    # El savestate es POSTERIOR a 0x27CF00 (RAM ya colocada) y su azar ya gasto las tiradas de las Bolas y de los guiones
    # del turno 1; la semilla exacta de la colocacion no se recupera (varias semillas dan el mismo resultado: UNPROVEN).
    # Por eso: parte determinista (objetos 0x27CD40) contra la RAM guardada, y las Bolas contra el ELF con las MISMAS
    # semillas en los dos lados (la guardada y 7 tiradas de 32 pasos mas, sacadas del LFSR de la partida) x 4 mascaras.
    c = colocar(base, semilla_ahora, None)
    f, t, _ = estado_colocacion(c, base)
    if t != guardado[1] or not all(g == 0xFF or g == x for g, x in zip(guardado[0], f)):
        raise ValueError(f'fase {fase}: la tabla de objetos del ELF no reproduce la RAM guardada (0x69BC20/0x69BC60)')
    semillas = [semilla_ahora]
    for _ in range(7):
        semillas.append(lfsr_adelante(semillas[-1]))
    pares = [(semillas[0], mascara0)] + [(s, m) for s in semillas for m in (mascara0, 0x01, 0x55, 0x3F)]
    casos = []
    for k, (sem, m) in enumerate(pares):
        c = colocar(base, sem, m)
        flags, _, salida = estado_colocacion(c, base)
        objetos, suelo, colocadas, n8 = objetos_bolas(c, base, flags, salida, n1)
        casos.append(dict(semilla=sem, mascara=m, objetos=objetos, suelo=suelo, colocadas=colocadas,
                          j=None, coincide=True if k == 0 else None))
    n8, t8 = t8_crudo(base.cpu())
    extra = struct.pack('<I', len(casos)) + b''.join(struct.pack('<II', c['semilla'], c['mascara']) for c in casos)
    extra += struct.pack('<I', fase_ram) + bytes(c0.m[0x699260:0x699260 + 256])
    extra += struct.pack('<II', n8, len(t8)) + t8
    p = casos[0]
    return casos, p['objetos'], dict(mascara=p['mascara'] & 0x7F, fase=fase_ram, radar=radar), extra


def medir(a):
    out = a.salida.resolve()
    out.mkdir(parents=True)
    for p in ('A_pal', 'B_arnes', 'juez'):
        (out / p).mkdir()
    fuente = a.src.resolve()
    src = fuente.read_text(encoding='utf-8')
    if a.slot_pal and 'REXCVAR_GET(dbz3_b2_pm23_slot_inicial_pal)' not in src:
        raise ValueError('--slot-pal requiere una fuente que use dbz3_b2_pm23_slot_inicial_pal')
    cpp = out / 'sonda_carga.cpp'
    cpp.write_text(arnes(src), encoding='utf-8')
    exe = out / ('sonda_carga.exe' if sys.platform == 'win32' else 'sonda_carga')
    subprocess.run([a.cxx, '-std=c++17', str(cpp), '-o', str(exe)], cwd=out, check=True, timeout=90)
    meta = []
    for fase in range(1, 10):
        base = orig.Original(a.sstates / f'fase{fase}.p2s')
        raw, piezas, traza = pal(base)
        path = out / f't2_fase{fase}.bin'
        path.write_bytes(raw)
        casos, objs, bolas, extra = colocacion(base, out, fase)
        da = doc(fase, piezas, 'elf_pal', objs, bolas)
        raw_x = out / f'extra_fase{fase}.bin'
        raw_x.write_bytes(extra)
        res = subprocess.check_output([str(exe), str(path), '1' if a.slot_pal else '0', str(raw_x)], cwd=out, timeout=30)
        sal = [json.loads(l) for l in res.decode('utf-8').splitlines() if l.strip()]
        b = sal[0]
        db = doc(fase, b['piezas'], 'arnes_cpp', b['objetos'], b['bolas'])
        guardar(out / 'A_pal' / f'baseline_estado_fase{fase}.jsonl', da)
        guardar(out / 'B_arnes' / f'actual_fase{fase}.jsonl', db)
        # Inventario de TODOS los campos distintos; el juez solo muestra el primero por hito.
        pa, pb = (b2_juez._piezas(d) for d in (da, db))
        difs = [dict(n=n, campo=k, a=pa[n].get(k), b=pb[n].get(k))
                for n in sorted(pa.keys() & pb.keys()) for k in b2_juez.CAMPOS_PIEZA if pa[n].get(k) != pb[n].get(k)]
        if len(sal) != len(casos):
            raise RuntimeError(f'fase {fase}: el arnes devolvio {len(sal)} casos de {len(casos)}')
        extras = []   # suelo (0x27CD40) y Bolas colocadas (0x27BD80), todos los casos (semilla x mascara)
        for caso, r in zip(casos, sal):
            for campo, va, vb in (('suelo', caso['suelo'], r['suelo']), ('colocadas', caso['colocadas'], r['colocadas'])):
                if va != vb:
                    extras.append(dict(caso=dict(semilla=caso['semilla'], mascara=caso['mascara']), campo=campo, a=va, b=vb))
        meta.append(dict(fase=fase, **base.identity, traza=traza, diferencias=difs, extras_distintos=extras,
                         casos=[dict(semilla=c['semilla'], mascara=c['mascara'], colocadas=c['colocadas'],
                                     suelo_n=sum(c['suelo']), j=c.get('j'), coincide_guardado=c.get('coincide')) for c in casos],
                         piezas_solo_a=sorted(pa.keys()-pb.keys()), piezas_solo_b=sorted(pb.keys()-pa.keys())))
    bat = subprocess.run([sys.executable, '-B', str(TOOLS / 'b2_juez_bateria.py'),
                          '--a', str(out/'A_pal'), '--b', str(out/'B_arnes'), '--salida', str(out/'juez')],
                         capture_output=True, encoding='utf-8', errors='replace', timeout=60)
    (out/'bateria.log').write_text(bat.stdout + bat.stderr, encoding='utf-8')
    if len(list((out/'juez').glob('juez_fase*.json'))) != 9 or bat.returncode not in (0, 1, 2):
        raise RuntimeError('batería incompleta: ver bateria.log')
    guardar(out/'medicion.json', dict(fuente=str(fuente), fuente_sha256=orig.sha(fuente), arnes_sha256=orig.sha(cpp),
                                      slot_pal=a.slot_pal, codigo_juez=bat.returncode, fases=meta))
    print(bat.stdout, end='')
    return bat.returncode


def selfcheck():
    """Controles offline de extraccion C++ y contrato b2-state-v1 sin ISO, ELF ni compilador."""
    if tramo('a[UNO]b', '[', ']') != '[UNO':
        raise ValueError('tramo() fallo en extraccion basica')
    for bad in ('sin ancla', '[A][B]'):
        try:
            tramo(bad, '[', ']')
        except ValueError:
            pass
        else:
            raise ValueError(f'tramo() debia rechazar: {bad}')
    fake_src = (
        'constexpr int kGoku = 0;\n'
        'struct Ficha {\n  int n;\n};\n'
        'struct Objeto {\n  int casilla = 0;\n};\n'
        'void RecalcularSlots() {\n}\n'
        'bool Activa(const Ficha& f) { return true; }\n'
        'bool Bandera(int n) { return false; }\n'
        'bool Condiciones(const std::vector<int>& r, size_t desde) {\n  return true;\n}\n'
        'bool EnSuelo(const Objeto& o) { return true; }\n'
        'uint32_t B2Rng(uint32_t bits) {\n  return 0;\n}\n'
        'bool B2RngAutocomprobacion() {\n  return true;\n}\n'
        'void Cargar() {\n'
        '  for (uint32_t p = 1; p < n2; ++p) {\n'
        '    g_d.piezas.push_back(Ficha{});\n'
        '  }\n'
        '  for (uint32_t i = 0; i < n8; ++i) {\n'
        '    const size_t p = u32(o8 + 4 * size_t(i));\n'
        '    d.objetos.push_back(ob);\n'
        '  }\n'
        '}\n'
        'void Empezar() {\n'
        '  g_f = g_d.piezas;\n'
        '  g_buscada.assign(1, false);\n'
        '  if (!REXCVAR_GET(dbz3_b2_pm23_slot_inicial_pal)) RecalcularSlots();\n'
        '  g_sel = 0;\n'
        '  } else {\n'
        '    B2RngAutocomprobacion();\n'
        '  }\n'
        '  g_turno = 1;\n'
        '}\n'
        'void Volcar() {\n'
        '  j += ",\\"piezas\\":[";\n'
        '  j += "],\\"objetos\\":[";\n'
        '  j += ",\\"script\\":{\\"id\\":";\n'
        '}\n'
    )
    cpp = arnes(fake_src)
    for token in ('dbz3_b2_pm23_slot_inicial_pal', 'struct Ficha', 'RecalcularSlots', 'struct Objeto', 'EnSuelo', 'B2Rng'):
        if token not in cpp:
            raise ValueError(f'arnes() omitio {token}')
    d = doc(7, [dict(n=1, c=0, bando=0, barras=5, barras_max=5, casilla=1, slot=0, fuera=False, en_juego=True, estado0=0)], 'elf_pal')
    if b2_juez.validar_volcado(d) or b2_juez.autoprueba() != 0:
        raise ValueError('contrato b2_juez invalido en selfcheck')
    print('b2_pm23_carga autoprueba: OK (tramo, arnes sintetico, doc y b2_juez)')


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, epilog='0 OK, 1 FAIL, 2 PENDIENTE_DATO (carga parcial) o error de uso, 3 error de ejecución.')
    p.add_argument('--self-check', '--autoprueba', dest='self_check', action='store_true',
                   help='controles offline sin savestates, ELF ni compilador')
    p.add_argument('--salida', type=Path, help='directorio nuevo; guarda los pares y el resultado')
    p.add_argument('--sstates', type=Path, default=ESTADOS, help='directorio de fase1.p2s ... fase9.p2s')
    p.add_argument('--src', type=Path, default=TOOLS.parent/'src/pasarela_b2.cpp', help='fuente del port, admite copia parcheada')
    p.add_argument('--slot-pal', action='store_true', help='activa dbz3_b2_pm23_slot_inicial_pal solo en el arnés (apagada de serie)')
    llvm = Path('C:/Program Files/LLVM/bin/clang++.exe')
    p.add_argument('--cxx', default=str(llvm) if llvm.is_file() else shutil.which('clang++') or 'c++', help='compilador C++17')
    a = p.parse_args(argv)
    try:
        if a.self_check:
            selfcheck()
            return 0
        if a.salida is None:
            p.error('the following arguments are required: --salida')
        return medir(a)
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as e:
        print(f'ERROR: {e}', file=sys.stderr)
        return 3


if __name__ == '__main__':
    raise SystemExit(main())
