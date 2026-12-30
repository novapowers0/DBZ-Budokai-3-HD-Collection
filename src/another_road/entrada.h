// SPDX-License-Identifier: MIT
#pragma once

namespace dbz3::another_road {
bool Activo();
void RegistrarEntrada();  // Llamar desde el dibujo del HUB.
void Abrir();
void Cerrar();
bool Abierto();  // Conserva la sesión también durante el 1 contra 1.
}  // namespace dbz3::another_road
