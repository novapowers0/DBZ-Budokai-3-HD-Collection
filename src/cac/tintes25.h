#pragma once
#include <charconv>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include "cac.h"

namespace dbz3::cac::tintes25 {
using Colores = std::map<std::string, Hsv, std::less<>>;

inline bool Clave(std::string_view s) {
  return s.size()==64 && s.find_first_not_of("0123456789abcdef")==s.npos;
}
inline bool Neutro(const Hsv& c) {
  return !c.h && !c.s && !c.v;
}
inline bool Numero(std::string_view s, int& valor, int minimo, int maximo) {
  const size_t signo=s.starts_with('-') ? 1 : 0;
  if ((signo && minimo>=0) || s.size()<=signo || s.size()>3+signo) return false;
  const auto [fin, error]=std::from_chars(s.data(),s.data()+s.size(),valor);
  return error==std::errc{} && fin==s.data()+s.size() && valor>=minimo && valor<=maximo;
}
inline std::optional<Colores> Leer(std::string_view texto, std::string_view clave) {
  if (texto.empty()) return Colores{};
  if (texto.size()>512 || !Clave(clave) || texto.size()<67 || texto[64]!='@' || texto.substr(0,64)!=clave)
    return std::nullopt;
  texto.remove_prefix(65);
  Colores colores;
  while (!texto.empty()) {
    const auto separador=texto.find('|');
    const auto campo=texto.substr(0,separador);
    const auto dos=campo.find(':');
    if (dos==0 || dos>24 || colores.size()>=16) return std::nullopt;
    const auto zona=campo.substr(0,dos);
    if (zona.front()<'a' || zona.front()>'z' ||
        zona.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_")!=zona.npos) return std::nullopt;
    const auto terna=campo.substr(dos+1);
    const auto a=terna.find(',');
    const auto b=a==terna.npos ? a : terna.find(',',a+1);
    Hsv color;
    if (b==terna.npos || !Numero(terna.substr(0,a),color.h,0,360) ||
        !Numero(terna.substr(a+1,b-a-1),color.s,-100,100) ||
        !Numero(terna.substr(b+1),color.v,-100,100) ||
        !colores.emplace(std::string(zona),color).second) return std::nullopt;
    if (separador==texto.npos) return colores;
    texto.remove_prefix(separador+1);
  }
  return std::nullopt;
}

inline std::string Escribir(std::string_view clave, const Colores& colores) {
  std::string salida;
  for (const auto& [zona,c] : colores) {
    if (Neutro(c)) continue;
    if (salida.empty()) salida=std::string(clave)+'@';
    else salida+='|';
    salida+=zona+':'+std::to_string(c.h)+','+std::to_string(c.s)+','+std::to_string(c.v);
  }
  return salida;
}
}  // namespace dbz3::cac::tintes25
