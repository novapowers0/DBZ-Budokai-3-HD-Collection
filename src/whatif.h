// What-If de Universo Dragon: historias de mods ([whatif] en su campana.toml) que se eligen en un catalogo tras la
// rueda nativa. Mientras se juega una, las tablas de campanas son SOLO las suyas y la partida de DU queda aparte:
// al acabar vuelve identica, y si el juego guarda (o se cierra) a mitad, el archivo conserva la ultima imagen buena.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

struct PPCContext;
namespace dbz3::whatif {
struct Falta {   // personaje que pide la historia y no esta en el elenco
  std::string mod;                         // su carpeta en mods/, que es tambien el id de su paquete
  std::map<std::string, std::string> nombre;
  int estado = 0;                          // 0 sin instalar, 1 apagado, 2 puesto: entra al reiniciar
};
struct Historia {
  std::string mod, escena;                 // carpeta del mod; clave de escenas3d.toml para la miniatura
  std::vector<uint32_t> casillas;          // casillas de la rueda en cuyo catalogo sale (ninguna si la protagoniza uno de mod)
  std::vector<Falta> faltan;               // con alguno, bloqueada
  uint32_t casilla = 0;                    // casilla en la que se juega (los codigos 50xx/54xx/58xx)
  int espera = 0;                          // aun no se puede jugar: 1 se esta preparando, 2 hay que reiniciar, 3 no se pudo preparar
  int luchador = -1;                       // ID del protagonista si es de un mod; -1 = el de la casilla
  std::string protagonista;                // su clave: tiene catalogo propio (L1/R1). Vacio = es del juego
  std::map<std::string, std::string> nombre;   // como se le llama en pantalla
  int orden = 0, dificultad = 1, total = 0, hechos = 0;
  bool completada = false, a_medias = false;
  std::map<std::string, std::string> titulo, subtitulo, descripcion, recompensa;   // idioma -> texto
};

struct Combate {                           // lo que el [[capitulo]] pide de su combate; -1 = nada
  int traje = -1, tope = -1;               // traje de quien juega y la forma mas alta que alcanza
  int rival = -1, rival2 = -1, traje2 = 0;   // rival de un mod (el del combate es un numero del juego) y su pareja
  bool tag = false;                        // el companero solo pelea con el Tag Team de las historias puesto
};

// campaigns.cpp (whatif_sesion.inl)
int EstadoMontaje();                                              // estado del lote que se prepara al abrir el juego
void Preparar();                                                     // al abrir el juego: monta las que falten, en segundo plano
bool RecuerdoDeBardock();
bool Activa();                                                       // se esta jugando una
std::vector<Historia> Historias(uint8_t* base);                      // las instaladas, con su progreso
bool Empezar(uint8_t* base, const Historia& h, bool nueva);
bool Vista();                                                        // ya ha pasado por la historia: lo siguiente es la vuelta
void Terminar(uint8_t* base);                                        // la partida y las tablas vuelven a como estaban
void Escena(uint8_t* base, uint32_t palabra);                        // cada escena que se lanza (victorias y final)
void Mapa(uint8_t* base, bool libre);                                // cada cuadro volando por el mapa
int Luchador(uint32_t casilla);                                      // ID del protagonista de mod en su casilla, o -1
int Traje();                                                         // indice del traje que se lleva puesto en la historia, o -1
int TrajeDe(int id);                                                 // lo mismo, solo si ese ID es quien la protagoniza
bool Ganada(const std::string& clave);                               // historia completada alguna vez; "mod:4" = ganado su 4.o combate
Combate EnCombate();                                                 // el ultimo lanzado
bool SinCompanero(uint32_t palabra);                                 // ese combate lo pide con Tag Team y esta apagado
int Planeta();
// Ficha propia del jugador en un combate con capsulas obligadas (op 16, lado 1): se completa con lo que lleve y quepa.
void Obligadas(uint8_t* base, uint32_t ficha);
bool EnPunto();                                                       // la escena abierta es un [[punto]] del mapa
std::string Aviso();                                                 // la capsula ganada, unos segundos al volver al mapa
const char* TextoCapsula(bool puesta);                               // whatif.cpp                                                       // mapa en el que empieza la historia, o -1

// whatif.cpp
class Retoque {                                                      // mueve piezas nativas justo mientras se pintan (820AFE60)
 public:
  explicit Retoque(uint8_t* base);
  ~Retoque();
 private:
  uint8_t* base_;
  std::vector<std::pair<uint32_t, uint32_t>> antes_;
};
bool Rueda();                                                        // la rueda abierta es la de What-If (sin formas ni paginas)
bool Titulo(uint8_t* base);                                          // cuadro de la escena 6 (titulo y menu de DU)
void Rueda(PPCContext& ctx, uint8_t* base, uint32_t obj);            // cuadro de la rueda, antes del juego
bool Confirmada(PPCContext& ctx, uint8_t* base, uint32_t rueda, bool a);   // la rueda pregunta si se confirmo
uint64_t Casillas(uint8_t* base);                                    // casillas de mas en la rueda (0 fuera de What-If)
}  // namespace dbz3::whatif
