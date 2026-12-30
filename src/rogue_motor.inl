// dbz3 - Dragon Rogue: motor de efectos en combate (OP-R, 25/12/2026). Sin dependencias del juego: lo usan rogue.cpp
// (memoria real) y rework/pruebas/motor_test.cpp (comprobacion y simulacion por lotes).
//
// Un efecto es un texto "suceso>accion" con un valor, y sale de cartas, reliquias, pactos, sellos o jefes:
//   sucesos  inicio golpe racha(cada 5 golpes seguidos) tecnica definitiva hiper forma tele esquiva bloqueo rush persecucion
//            golpeado calma(8 s sin recibir) reloj(cada 10 s) apuro(tu vida < 30 %, una vez) mitad(rival < 50 %, una vez)
//   acciones ki(% del tope) kirival(% del tope) vida(% del tope) furia(+% dano 6 s) guardia(-% recibido 6 s) escudo(puntos)
//            robo(% del ultimo golpe) dano(puntos, nunca remata) abre(segundos sin armadura del jefe)
//   estados  si_hiper si_forma si_killeno(>=80 %) si_kibajo(<=25 %) si_vidabaja(<=35 %) si_vidaalta(>=80 %) si_escudo si_aire
//            si_prisa(20 primeros s) si_racha(5+ golpes), con acciones fuerza(+% dano) aguante(-% recibido) ki(%/s) vida(puntos/s)
namespace motor {

enum Suceso { kInicio, kGolpe, kRacha, kTecnica, kDefinitiva, kHiper, kForma, kTele, kEsquiva, kBloqueo, kRush, kPersecucion,
              kGolpeado, kCalma, kReloj, kApuro, kMitad, kNSucesos };
enum Estado { kSiHiper = 100, kSiForma, kSiKiLleno, kSiKiBajo, kSiVidaBaja, kSiVidaAlta, kSiEscudo, kSiAire, kSiPrisa, kSiRacha };
enum Accion { kKi, kKiRival, kVida, kFuria, kGuardia, kEscudo, kRobo, kDano, kAbre, kFuerza, kAguante };

struct Nombre { const char* n; int v; };
inline constexpr Nombre kCuando[] = {
    {"inicio", kInicio}, {"golpe", kGolpe}, {"racha", kRacha}, {"tecnica", kTecnica}, {"definitiva", kDefinitiva},
    {"hiper", kHiper}, {"forma", kForma}, {"tele", kTele}, {"esquiva", kEsquiva}, {"bloqueo", kBloqueo}, {"rush", kRush},
    {"persecucion", kPersecucion}, {"golpeado", kGolpeado}, {"calma", kCalma}, {"reloj", kReloj}, {"apuro", kApuro},
    {"mitad", kMitad}, {"si_hiper", kSiHiper}, {"si_forma", kSiForma}, {"si_killeno", kSiKiLleno}, {"si_kibajo", kSiKiBajo},
    {"si_vidabaja", kSiVidaBaja}, {"si_vidaalta", kSiVidaAlta}, {"si_escudo", kSiEscudo}, {"si_aire", kSiAire},
    {"si_prisa", kSiPrisa}, {"si_racha", kSiRacha}};
inline constexpr Nombre kQue[] = {
    {"ki", kKi}, {"kirival", kKiRival}, {"vida", kVida}, {"furia", kFuria}, {"guardia", kGuardia}, {"escudo", kEscudo},
    {"robo", kRobo}, {"dano", kDano}, {"abre", kAbre}, {"fuerza", kFuerza}, {"aguante", kAguante}};

struct Efecto {
  int cuando = -1, que = -1, val = 0;
  int origen = -1;   // indice del nombre que se ensena al saltar (-1 = callado)
};

// false = texto que el combate no sabe aplicar (el cargador de datos lo rechaza)
inline bool Leer(const std::string& s, int val, Efecto* e) {
  const size_t i = s.find('>');
  if (i == std::string::npos) return false;
  Efecto x;
  x.val = val;
  for (const Nombre& n : kCuando) if (s.compare(0, i, n.n) == 0) x.cuando = n.v;
  for (const Nombre& n : kQue) if (s.compare(i + 1, std::string::npos, n.n) == 0) x.que = n.v;
  if (x.cuando < 0 || x.que < 0) return false;
  const bool continuo = x.cuando >= kSiHiper;
  if (continuo ? !(x.que == kFuerza || x.que == kAguante || x.que == kKi || x.que == kVida) : x.que >= kFuerza) return false;
  if (e) *e = x;
  return true;
}

inline int SucesoDe(const std::string& s) {
  for (const Nombre& n : kCuando) if (n.v < kSiHiper && s == n.n) return n.v;
  return -1;
}

struct Jefe {   // armadura que solo se abre con una jugada concreta, y sus trucos; [1] = desde media vida
  bool hay = false;
  int armadura[2] = {}, abre[2] = {-1, -1}, abre_s[2] = {5, 5};
  std::vector<Efecto> trucos[2];
};

struct Lado {   // lo que se lee (y se corrige: hp, ki) de un luchador
  float hp = 0, hpmax = 0, ki = 0, kimax = 0;
  int accion = 0, codigo = 0, forma = 0;
  bool hiper = false;
};

struct Aviso { int origen = -1, cuadro = -9999, que = -1, val = 0; };

struct Vivo {   // memoria de una pelea, por lado
  float hp = -1, ki = -1, ultimo_golpe = 0, escudo = 0;
  int accion = 0, codigo = 0, forma = -1;
  bool hiper = false, bajando = false, apuro = false, mitad = false;
  int racha = 0, c_golpe = -9999, c_recibido = 0;
  int furia = 0, c_furia = 0, guardia = 0, c_guardia = 0, abierto = 0;
  int c_suceso[kNSucesos] = {};
  std::vector<char> puesto;   // estados (si_*) activos en el fotograma anterior
};

inline constexpr int kDuraEfecto = 360, kTopeFuria = 120, kTopeGuardia = 50, kTopeEscudo = 1500;

struct Motor {
  std::vector<Efecto> efectos;   // los del jugador
  Jefe jefe;
  Vivo v[2];
  Aviso aviso;
  int f = 0;
  int regla = 0;   // veces que un truco del jefe ha actuado en esta fase (registro y pruebas)
  int cuenta[kNSucesos] = {};   // sucesos del jugador en la pelea (registro y pruebas)
  bool fase2 = false;
  int suma_fuerza = 0, suma_aguante = 0;   // lo activo ahora mismo, para el marcador

  void Empezar() {
    v[0] = v[1] = Vivo{};
    aviso = {};
    f = regla = 0;
    fase2 = false;
    for (int& c : cuenta) c = 0;
    for (Vivo& x : v) for (int& c : x.c_suceso) c = -9999;
  }
  const std::vector<Efecto>& De(int k) const { return k == 0 ? efectos : jefe.trucos[fase2 ? 1 : 0]; }

  static float Tope(float x, float a, float b) { return x < a ? a : x > b ? b : x; }

  void Aplicar(const Efecto& e, int k, Lado* s) {
    Lado &yo = s[k], &el = s[1 - k];
    Vivo& m = v[k];
    switch (e.que) {
      case kKi: yo.ki = Tope(yo.ki + yo.kimax * float(e.val) / 100, 0, yo.kimax); break;
      case kKiRival: el.ki = Tope(el.ki - el.kimax * float(e.val) / 100, 0, el.kimax); break;
      case kVida: if (yo.hp > 0) yo.hp = Tope(yo.hp + yo.hpmax * float(e.val) / 100, 1, yo.hpmax); break;
      case kRobo: if (yo.hp > 0) yo.hp = Tope(yo.hp + m.ultimo_golpe * float(e.val) / 100, 1, yo.hpmax); break;
      case kDano: if (el.hp > 1) el.hp = std::max(1.0f, el.hp - float(e.val)); break;
      case kFuria:
        m.furia = f < m.c_furia ? std::min(kTopeFuria, m.furia + e.val) : std::min(kTopeFuria, e.val);
        m.c_furia = f + kDuraEfecto;
        break;
      case kGuardia:
        m.guardia = f < m.c_guardia ? std::min(kTopeGuardia, m.guardia + e.val) : std::min(kTopeGuardia, e.val);
        m.c_guardia = f + kDuraEfecto;
        break;
      case kEscudo: m.escudo = std::min(float(kTopeEscudo), m.escudo + float(e.val)); break;
      case kAbre: v[1].abierto = std::max(v[1].abierto, f + e.val * 60); break;
      default: break;
    }
  }

  void Avisar(int k, const Efecto& e, int espera) {
    if (k == 0 && e.origen >= 0 && f - aviso.cuadro > espera) aviso = {e.origen, f, e.que, e.val};
  }

  void Lanzar(int suc, int k, Lado* s) {
    Vivo& m = v[k];
    // una misma jugada no cuenta dos veces: la animacion de un Dragon Rush cambia de codigo varias veces
    const int espera = suc == kRush ? 180 : suc == kGolpe || suc == kGolpeado || suc == kRacha ? 0 : 45;
    if (f - m.c_suceso[suc] < espera) return;
    m.c_suceso[suc] = f;
    if (k == 0) {
      ++cuenta[suc];
      if (jefe.hay && jefe.abre[fase2 ? 1 : 0] == suc) v[1].abierto = f + jefe.abre_s[fase2 ? 1 : 0] * 60;
    }
    for (const Efecto& e : De(k)) {
      if (e.cuando != suc) continue;
      Aplicar(e, k, s);
      regla += k;
      Avisar(k, e, suc == kGolpe || suc == kGolpeado ? 300 : 60);   // lo que salta a cada golpe se dice de vez en cuando
    }
  }

  bool En(int est, int k, const Lado* s) const {
    const Lado& x = s[k];
    switch (est) {
      case kSiHiper: return x.hiper;
      case kSiForma: return x.forma > 0;
      case kSiKiLleno: return x.kimax > 0 && x.ki >= x.kimax * 0.8f;
      case kSiKiBajo: return x.kimax > 0 && x.ki <= x.kimax * 0.25f;
      case kSiVidaBaja: return x.hp <= x.hpmax * 0.35f;
      case kSiVidaAlta: return x.hp >= x.hpmax * 0.8f;
      case kSiEscudo: return v[k].escudo > 0;
      case kSiAire: return (x.codigo & 0xF00) == 0x300;
      case kSiPrisa: return f < 1200;
      case kSiRacha: return v[k].racha >= 5;
      default: return false;
    }
  }

  bool ArmaduraPuesta() const { return jefe.hay && jefe.armadura[fase2 ? 1 : 0] > 0 && f >= v[1].abierto; }

  // Un fotograma. `s` trae la vida y el ki ya leidos (con el dano del golpe ya escalado) y sale corregido.
  // *hecho / *recibido: % de dano del siguiente fotograma sobre los de la partida.
  void Paso(Lado* s, int* hecho, int* recibido) {
    if (f == 0) {
      for (int k = 0; k < 2; ++k) {
        v[k].hp = s[k].hp;
        v[k].ki = s[k].ki;
        v[k].forma = s[k].forma;
      }
    }
    bool pega[2] = {};
    for (int k = 0; k < 2; ++k) {   // escudo y golpes, con la vida del fotograma anterior
      Vivo& m = v[k];
      float baja = m.hp - s[k].hp;
      const bool golpe = baja > 0.5f && s[k].hp > 0;
      if (golpe && m.escudo > 0) {
        const float para = std::min(baja, m.escudo);
        m.escudo -= para;
        s[k].hp += para;
      }
      if (golpe) v[1 - k].ultimo_golpe = baja;
      if (golpe && !m.bajando) pega[1 - k] = true;
      m.bajando = golpe;
    }
    if (f == 0) for (int k = 0; k < 2; ++k) Lanzar(kInicio, k, s);
    if (jefe.hay && !fase2 && s[1].hp > 0 && s[1].hp <= s[1].hpmax * 0.5f) {
      fase2 = true;
      regla = 0;
      v[1].abierto = 0;
    }
    for (int k = 0; k < 2; ++k) {
      Vivo& m = v[k];
      const Lado x = s[k];   // lo leido, antes de aplicar nada
      if (f - m.c_golpe > 90) m.racha = 0;
      if (pega[k]) {
        m.c_golpe = f;
        ++m.racha;
        v[1 - k].racha = 0;
        v[1 - k].c_recibido = f;
        Lanzar(kGolpe, k, s);
        if (m.racha % 5 == 0) Lanzar(kRacha, k, s);
        Lanzar(kGolpeado, 1 - k, s);
      }
      if (x.accion != m.accion) {
        if (x.accion == 39) Lanzar(kTele, k, s);
        if (x.accion == 38) Lanzar(kEsquiva, k, s);
        if (x.accion == 26) Lanzar(kBloqueo, k, s);
        if (x.accion == 40) Lanzar(kPersecucion, k, s);
      }
      const int c = x.codigo;
      if (c != m.codigo) {
        if (c == 0x259 || c == 0x359) Lanzar(kDefinitiva, k, s);
        if (c >= 0x400 && c <= 0x43F) Lanzar(kRush, k, s);
      }
      const bool gasto_propio = c == 0x258 || c == 0x358 || c == 0x259 || c == 0x359 || (c >= 0x2E0 && c <= 0x2F7) ||
                                (c >= 0x3E0 && c <= 0x3F7);   // hiper, definitiva y transformacion no son tecnicas
      if (x.kimax > 0 && m.ki - x.ki >= 500 && !gasto_propio) Lanzar(kTecnica, k, s);
      if (x.hiper && !m.hiper) Lanzar(kHiper, k, s);
      if (m.forma >= 0 && x.forma > m.forma) Lanzar(kForma, k, s);
      if (f - m.c_recibido >= 480) {
        m.c_recibido = f;
        Lanzar(kCalma, k, s);
      }
      if (f > 0 && f % 600 == 0) Lanzar(kReloj, k, s);
      if (!m.apuro && s[k].hp > 0 && s[k].hp <= s[k].hpmax * 0.3f) {
        m.apuro = true;
        Lanzar(kApuro, k, s);
      }
      if (!m.mitad && s[1 - k].hp > 0 && s[1 - k].hp <= s[1 - k].hpmax * 0.5f) {
        m.mitad = true;
        Lanzar(kMitad, k, s);
      }
      m.accion = x.accion;
      m.codigo = x.codigo;
      m.forma = x.forma;
      m.hiper = x.hiper;
    }
    int fuerza[2] = {}, aguante[2] = {};
    for (int k = 0; k < 2; ++k) {
      const std::vector<Efecto>& ef = De(k);
      v[k].puesto.resize(ef.size(), 0);
      for (size_t i = 0; i < ef.size(); ++i) {
        const Efecto& e = ef[i];
        const bool on = e.cuando >= kSiHiper && En(e.cuando, k, s);
        if (on && !v[k].puesto[i]) Avisar(k, e, 60), regla += k;
        v[k].puesto[i] = on;
        if (!on) continue;
        if (e.que == kFuerza) fuerza[k] += e.val;
        else if (e.que == kAguante) aguante[k] += e.val;
        else if (e.que == kKi) s[k].ki = Tope(s[k].ki + s[k].kimax * float(e.val) / 6000, 0, s[k].kimax);
        else if (e.que == kVida && s[k].hp > 0) s[k].hp = Tope(s[k].hp + float(e.val) / 60, 1, s[k].hpmax);
      }
      if (f < v[k].c_furia) fuerza[k] += v[k].furia;
      if (f < v[k].c_guardia) aguante[k] += v[k].guardia;
      v[k].hp = s[k].hp;
      v[k].ki = s[k].ki;
    }
    // el dano de cada uno: su fuerza y el aguante del otro
    suma_fuerza = fuerza[0];
    suma_aguante = aguante[0];
    *hecho = std::max(10, (100 + fuerza[0]) * std::max(20, 100 - aguante[1]) / 100);
    *recibido = std::max(10, (100 + fuerza[1]) * std::max(20, 100 - aguante[0]) / 100);
    ++f;
  }
};

}  // namespace motor
