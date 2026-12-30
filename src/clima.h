// dbz3 - CLIMA (ficha 10): el cielo del escenario se oscurece durante el combate. Ver clima.cpp. Solo US.
#pragma once

#include <cstdint>

namespace dbz3::clima {

// Encendido: opcion dbz3_clima, regla de reto (Activar) o DBZ3_CLIMA en pruebas. Apagado por defecto.
bool Activo();
// Regla de reto: true durante el reto, false al salir.
void Activar(bool on);
// Hilo del juego: la noche de AR se consume al cargar el escenario y se limpia al salir del duelo.
void PrepararNocheAR(bool activa);
// Lo que cae ahora en este escenario: 0 nada, 1 lluvia, 2 nieve, 4 tormenta. 0 fuera de la pelea y en interiores.
int Precipitacion();
// Gancho de escenarios.cpp: se pide el escenario de un combate (sub_820C26E0): todo vuelve a empezar. Al cambiar de
// zona en plena pelea (`misma_pelea`) la hora y el tiempo siguen como estaban.
void EscenarioPedido(bool misma_pelea = false);

}  // namespace dbz3::clima
