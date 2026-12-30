#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "iw_amc.h"

namespace dbz3::iw {

// #DMD 1093 +1C y +2C, tabla de 29 actores de ambos ELF. El mapa decide
// los desbloqueos. Aqui solo se filtran combinaciones sin guion compatible.
constexpr int IndiceMini(int clave) {
  return clave >= 0x7D0 && clave <= 0x7E1 ? clave - 0x7D0 + (clave >= 0x7D4) : -1;
}
struct ActorMini {
  int id = -1;        // sin equivalente B3
  int forma = 0;
  int traje = -1;     // conservar el del anfitrion
};
constexpr ActorMini ElegirActor(int clave, int seleccionado, bool hd) {
  constexpr int base[] = {0, 0, 0, 0, 2, 0, 10, 10, 27, 0, 7, 7, 0, 33, 12, 0, 4, 15};
  if (IndiceMini(clave) < 0 || seleccionado < -1) return {};
  const int fijo = base[clave - 0x7D0];
  const int id = seleccionado == -1 ? fijo : seleccionado;
  if (id != fijo) {
    const bool trio = id >= 11 && id <= 13;
    switch (clave) {
      case 0x7D1: case 0x7D2: case 0x7D3: if (!trio) return {}; break;
      case 0x7D6: if (id != 2) return {}; break;
      case 0x7DA: if (id != 10 && id != 12 && id != 13) return {}; break;
      case 0x7DF:
        // 925/929/932 tambien tienen 6F4..6F6. La ficha admite al trio
        // independientemente del traje que use el anfitrion.
        if (id != 3 && id != 7 && id != 8 && id != 10 && !trio) return {};
        break;
      case 0x7E0: if (id != 9) return {}; break;
      case 0x7E1: if (id != 14) return {}; break;
      default: return {};
    }
  }
  ActorMini a{id};
  if ((clave == 0x7D9 || clave == 0x7DF) && id == 0) a.forma = 2;
  if ((clave == 0x7D1 || clave == 0x7D2) && id == 0) a.traje = 4;
  // La ficha tambien pasa explicitamente al protagonista de serie.
  // Nunca heredar el traje de Videl al seleccionar a Satan.
  if (seleccionado < 0 || hd) {
    if (clave == 0x7D8) a.forma = 2;
    if (clave == 0x7D7) a.traje = 2;
    if (clave == 0x7DE || (clave == 0x7E1 && id == 15)) a.traje = 1;
  }
  if (clave == 0x7DB) a.forma = 1, a.traje = 1;
  if (clave == 0x7DC) a.forma = 2;
  return a;
}
// Bubbles es el actor de 912. El segundo slot de combate es solo un pivote.
constexpr int kBancoBubbles = 912;

// 915/2. s_SPACE (EU 29BFF0) selecciona la terna por +B8C.
// Los estados 2E y 30 usan las dos entradas siguientes a la de apertura.
constexpr int CamaraCampo(int indice, int id) {
  switch (indice) {
    case 0: return 0x258;
    case 1: return id==11 ? 0x293 : id==12 ? 0x28D : id==13 ? 0x290 : 0x28A;
    case 2: return id==11 ? 0x2C5 : id==12 ? 0x2BF : id==13 ? 0x2C2 : 0x2BC;
    case 10: return 0x41A;
    case 14: return 0x4E2;
    case 16: return id==3 ? 0x54F : id==10 ? 0x558 : id==8 ? 0x552 : id==7 ? 0x55B :
                    id==11 ? 0x549 : id==12 ? 0x54C : id==13 ? 0x555 : 0x546;
    default: return -1;
  }
}

// En ambos 915/2 hay dos pistas de giro con tres claves desordenadas.
// Conservar las dos claves que interpola el ELF y el destino del ultimo
// cuadro. El lector compartido sigue validando todo el resto del clip.
inline bool LeerCamaraMini(const std::vector<uint8_t>& amc, int id, iwamc::Clip& c) {
  namespace cam = dbz3::iwamc;
  if (cam::Leer(amc, id, c)) return true;
  const bool radar = id == 0x549;
  if ((!radar && id != 751) || cam::NumClips(amc) <= unsigned(id)) return false;
  const size_t entrada = size_t(cam::U32(amc, 0x14)) + 16 * size_t(id);
  const unsigned nf = radar ? 180 : 200;
  if (cam::U32(amc, entrada + 8) != nf) return false;
  const size_t pistas = cam::U32(amc, entrada + 12);
  if (pistas < 32 || pistas + 16 > amc.size()) return false;
  const size_t giro = cam::U32(amc, pistas + 8);
  if (giro < 32 || giro + 36 > amc.size() ||
      cam::U32(amc, giro + 8) != 3 || cam::U32(amc, giro + 12) != 0 ||
      cam::U32(amc, giro + 20) != (radar ? 0xffffffffu : nf) || cam::U32(amc, giro + 28) != nf-1 ||
      (radar && cam::U32(amc, giro + 16)) || cam::U32(amc, giro + 24) || cam::U32(amc, giro + 32)) return false;
  // Radar 0,-1,179 constante. Ladrillos 0,200,199 interpola hasta 200
  // y fija el ultimo valor (0) directamente en el cuadro 199.
  auto copia = amc;
  const uint32_t dos = 2;
  std::memcpy(copia.data() + giro + 8, &dos, sizeof dos);
  if (radar) std::memcpy(copia.data() + giro + 20, amc.data() + giro + 28, 8);
  return cam::Leer(copia, id, c);
}

// Cine bit 2: los bits 0/1 del guion sustituyen la mascara de juego.
// En la galeria no hay cuerpos. En primera persona solo se ve el blanco.
constexpr unsigned ActoresDisparo(int indice, unsigned cine) {
  if (cine & 4) return cine & (indice == 3 ? 1u : 3u);
  if (indice == 3) return 0;
  return indice == 8 ? 3 : 2;
}

// 3481E0 / 324490 / 309AE0. Los umbrales interiores pertenecen a la
// banda superior. El limite de tiempo y el cero exacto quedan sin letra.
constexpr int RangoVisor(int juego, float valor) {
  if (!(valor > 0)) return -1;
  if (juego == 15) {
    if (valor >= 1) return -1;
    return valor <= .0001f ? 4 : valor <= .1f ? 3 : valor <= .4f ? 2 : valor <= .7f ? 1 : 0;
  }
  if ((juego != 8 && juego != 9) || valor >= 999) return -1;
  return valor <= 30 ? 4 : valor <= 45 ? 3 : valor <= 60 ? 2 : valor <= 75 ? 1 : 0;
}
// Validar tambien el rango recibido del EE antes de indexar las tablas.
constexpr int RangoFinalVisor(int juego, int rango, int aciertos, bool vivo, bool continuo, bool siete) {
  if (unsigned(rango) >= 5 || (juego == 8 && aciertos < 7 && (continuo || siete)) ||
      (juego == 9 && vivo && continuo)) return -1;
  return rango;
}

// s_SPACE (EU 31F280): compara distancias al cuadrado con limite estricto.
constexpr bool ContactoCampo(int grupo, float x, float y, float z) {
  const float limite = grupo == 0 || grupo == 3 ? 600.f : grupo == 4 ? 140.f : 180.f;
  return x*x + y*y + z*z < limite;
}

// +4/+8/+C/+10 son los recuentos de cuatro tablas de tamano fijo.
inline bool CursoValido(const uint8_t* p, size_t n) {
  if (!p || n < 0x650 || std::memcmp(p, "#ITM", 4)) return false;
  constexpr unsigned maximos[] = {16,32,16,16};
  for (size_t i = 0; i < 4; ++i) {
    uint32_t v;
    std::memcpy(&v,p+4+4*i,4);
    if (v > maximos[i]) return false;
  }
  return true;
}

// EU 2EEE80: gana el bit de mayor peso. START/SELECT se filtran antes
// del juicio, sin perderlos para las escenas y el menu de pausa.
constexpr int BotonPulsado(uint16_t mascara) {
  for (int i = 15; i >= 0; --i) if (mascara & (1u << i)) return i;
  return -1;
}
constexpr uint16_t Direcciones(uint16_t pad, uint16_t ejes) {
  return uint16_t(pad | ((ejes | (ejes >> 8)) & 0xF0));
}
// Un productor (mando HD), un consumidor (interfaz). Un pulso entre dos
// presentaciones sobrevive una sola vez. Un boton sostenido no se repite.
struct Pulsos {
  std::atomic<uint32_t> datos{0};
  void Publicar(uint16_t nivel) {
    uint32_t v = datos.load();
    while (!datos.compare_exchange_weak(v, (v & 0xffff0000u) |
        ((uint32_t(nivel) & ~v) << 16) | nivel)) {}
  }
  uint32_t Leer() { return datos.fetch_and(0xffffu); }
  void Limpiar() { datos.store(0); }
};

inline bool VistaValida(const float* ojo, const float* obj, float roll) {
  if (!ojo || !obj || !std::isfinite(roll)) return false;
  float d2 = 0;
  for (int i=0; i<3; ++i) {
    const float d = ojo[i] - obj[i];
    d2 += d*d;
  }
  return std::isfinite(d2) && d2 > 1e-6f;
}

// 7D3: la primera llamada instala el bloque, sin adelantar el reloj PAL.
// Conserva el flanco de circulo si la pulsacion completa cae entre campos.
struct MandoLadrillos {
  int acumulado = 0;
  uint16_t anterior = 0, pendiente = 0;
  constexpr bool Muestrear(uint16_t nivel, bool ntsc, uint16_t& nuevo) {
    pendiente |= uint16_t(nivel & ~anterior & 0x2000);
    const uint16_t flanco = uint16_t(nivel & ~anterior);
    anterior = nivel;
    acumulado += ntsc ? 6 : 5;
    if (acumulado < 6) return false;
    acumulado -= 6;
    nuevo = uint16_t(flanco | pendiente);
    pendiente = 0;
    return true;
  }
};

// 890/4. Tanto el EE como la ruta C++ usan la misma tabla de 6 bloques.
inline size_t BloqueLadrillos(const uint8_t* p, size_t n, int nivel) {
  if (!p || n < 0x44 || std::memcmp(p, "#MSS", 4) || unsigned(nivel) >= 6) return 0;
  uint32_t b, tramos, cuenta;
  std::memcpy(&b,p+0x2C+4*nivel,4);
  if (b < 0x44 || size_t(b)+0x64 > n) return 0;
  std::memcpy(&tramos,p+b,4);
  std::memcpy(&cuenta,p+b+0x60,4);
  if (!tramos || tramos > 64 || !cuenta || cuenta > 200 || cuenta > (n-b-0x64)/0x1C) return 0;
  return b;
}

// 891/23 y /24. No reubicar como punteros los escalares a partir de +14.
// Verificar las dos listas completas antes de copiar o ejecutar el #MSF.
inline bool VueloValido(const uint8_t* p, size_t n) {
  if (!p || n < 0x200 || n > 0x4000 || std::memcmp(p, "#MSF", 4) || p[16] > 1) return false;
  auto u = [&](size_t q) { uint32_t v; std::memcpy(&v,p+q,4); return v; };
  auto f = [&](size_t q) { float v; std::memcpy(&v,p+q,4); return v; };
  auto cabe = [&](size_t q,size_t tam) { return q >= 0xC0 && q <= n && tam <= n-q; };
  auto objeto = [&](size_t q) {
    const unsigned tipo = u(q) >> 16;
    const auto r = 0x60 + 4*(tipo & 255);
    return (tipo & 255) < 16 && std::isfinite(f(r)) && f(r) > 0 &&
           std::isfinite(f(q+4)) && std::isfinite(f(q+8));
  };
  for (size_t i=0; i<6; ++i) {
    const size_t b = u(0xA8+4*i);
    if (!cabe(b,0x64)) return false;
    const size_t salida = u(b), meta = u(b+4);
    if (!cabe(salida,16) || !std::isfinite(f(salida+8)) || !std::isfinite(f(salida+12)) ||
        !cabe(meta,12) || u(meta) >> 16 || !objeto(meta) || !cabe(u(b+16),4)) return false;
    for (size_t k=0x14; k<=0x28; k+=4) if (!std::isfinite(f(b+k))) return false;
    unsigned total = 1;
    for (size_t k : {8u,12u}) {
      const size_t l = u(b+k);
      if (!cabe(l,4)) return false;
      const auto cuenta = u(l);
      if (cuenta > 256-total || !cabe(l+4,12*cuenta)) return false;
      total += cuenta;
      for (size_t j=0; j<cuenta; ++j) {
        const auto q = l+4+12*j;
        if (!objeto(q) || ((u(q) >> 16) == 0x100) != (k == 8)) return false;
      }
    }
  }
  return true;
}

// Distancia a un segmento en la misma copia del mundo. Envolver cada
// extremo por separado produce un barrido de un mapa entero en la costura.
inline bool ContactoVuelo(float ax, float az, float dx, float dz, float radio) {
  const float l2 = dx*dx + dz*dz;
  const float u = l2 > 0 ? std::clamp(-(ax*dx+az*dz)/l2,0.f,1.f) : 0.f;
  const float x = ax+dx*u, z = az+dz*u;
  return x*x + z*z < radio*radio;
}

// 2FE270 / 2FE060. El argumento de la orden 2 es una animacion (0, 1 o 2).
// El destino llega en la orden 5 y el boton en +2 del mando.
constexpr int BotonSaga(int origen, int destino, uint16_t pulsa) {
  const int lados = pulsa & 0xC00;
  if (lados == 0x400 && destino == origen - 1 && destino >= 0) return 1;
  if (lados == 0x800 && destino == origen + 1 && destino < 6) return 2;
  return 0;
}

constexpr int Pagina(int actual, int ultima, bool izq, bool der) {
  return std::clamp(actual + int(der) - int(izq), 0, std::max(ultima, 0));
}

constexpr int Abono(int saldo, int ganado) {
  return std::clamp(ganado, 0, 999900 - std::clamp(saldo, 0, 999900));
}

// El mando HD produce 60 muestras/s y PAL consume 50. Una pulsacion breve
// debe sobrevivir al siguiente sondeo y consumirse una sola vez en el EE.
struct MandoCampo {
  std::atomic<uint32_t> valor{0};
  void Publicar(uint16_t mantenido, uint16_t flanco) {
    uint32_t v = valor.load();
    while (!valor.compare_exchange_weak(v, (v & 0xffff0000u) | (uint32_t(flanco) << 16) | mantenido)) {}
  }
  uint32_t Consumir() {
    // 299520 prueba el triangulo mantenido, no su flanco. Si se solto
    // entre dos campos, reproducir solo esa muestra de agarre.
    const uint32_t v = valor.fetch_and(0xffffu);
    return v | ((v >> 16) & 0x1000u);
  }
  void Limpiar() { valor.store(0); }
};

// Adaptacion de Training No.5. B3 entra en caida (22), aterriza (33)
// y se levanta (34). La cadena automatica por si sola no acredita un gesto.
// La ventana de 150 ms es del adaptador, no una constante de IW.
struct Recuperacion {
  int simples = 0, dirigidas = 0;
  int anterior = -1;
  int64_t pulsacion = -1;
  bool guardia = false, direccion = false, suelo = false;
  constexpr bool Completa() const { return simples == 3 && dirigidas == 3; }
  constexpr bool Paso(int accion, int clip, bool g, bool dir, int64_t ms) {
    const bool flanco = g && !guardia;
    guardia = g;
    const int previo = anterior;
    anterior = accion;
    if (accion == 22) {
      if (previo != 22) pulsacion = -1;
      suelo = false;
      if (flanco) {
        pulsacion = ms;
        direccion = dir;
      }
    } else if (accion == 33) {
      if (previo == 22)
        suelo = pulsacion >= 0 && ms >= pulsacion && ms - pulsacion <= 150 && (clip & 0xEFF) == 0x090;   // 0x100 = reflejado
      else if (previo != 33) suelo = false;
      pulsacion = -1;
    } else {
      const bool valida = suelo && previo == 33 && accion == 34 && (clip & 0xEFF) == 0x02D;
      suelo = false;
      pulsacion = -1;
      if (valida) {
        int& contador = direccion ? dirigidas : simples;
        if (contador < 3) { ++contador; return true; }
      }
    }
    return false;
  }
};
}  // namespace dbz3::iw
