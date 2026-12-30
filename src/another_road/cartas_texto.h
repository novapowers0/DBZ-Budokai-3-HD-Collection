// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <string>

namespace dbz3::another_road::cartas_ui {

enum Rotulo {
  Salud, Ki, Defensa, Cadena, Impacto, Proyectil, Persecucion, Especial, Definitiva,
  Atributos, Enlaces, Diagonales, Tienda, MisCartas, TiendaCartas, EnVenta, Todas, EnColeccion,
  Carta, Posees, Libres, Precio, Saldo, SaldoFinal, Agotada, Reto, Bloqueada, SinSaldo, Nada,
  Comprar, Equipar, Quitar, Abrir, Ranura, TodasAbiertas, Volver, Pestana, Filtro, Comparar,
  Nuevo, Cancelar, Confirmar, CompraFallida, RanuraFallida, RanuraAbierta, SinLibres, Vacia, LimiteCopias,
  EligeCarta, Premios, Seleccionar, BocaAbajo, OtraCarta, RivalCartas, EligeUna, Continuar,
  EfectoSalud, EfectoKi, EfectoDefensa, EfectoCadena, EfectoImpacto, EfectoProyectil,
  EfectoPersecucion, EfectoEspecial, EfectoDefinitiva, EfectoEnlace, Nivel, kRotulos
};

// Orden de idiomas de la interfaz: EN, JA, DE, FR, ES, IT y PT-BR.
inline constexpr std::array<std::array<const char*, 7>, kRotulos> kTextos{{
    {"Health", "体力", "Gesundheit", "Santé", "Salud", "Salute", "Vida"},
    {"Ki", "気力", "Ki", "Ki", "Ki", "Ki", "Ki"},
    {"Defense", "防御", "Verteidigung", "Défense", "Defensa", "Difesa", "Defesa"},
    {"Rush", "連撃", "Angriffsserie", "Enchaînement", "Cadena", "Combo", "Combo"},
    {"Smash", "強打", "Schmetterschlag", "Frappe", "Impacto", "Impatto", "Impacto"},
    {"Energy Blast", "気弾", "Energiegeschoss", "Tir d’énergie", "Proyectil", "Colpo d’energia", "Rajada de energia"},
    {"Chasing Attack", "追撃", "Verfolgungsangriff", "Attaque de poursuite", "Persecución", "Attacco d’inseguimento", "Ataque de perseguição"},
    {"Special Attack", "必殺技", "Spezialangriff", "Attaque spéciale", "Ataque especial", "Attacco speciale", "Ataque especial"},
    {"Ultimate Attack", "究極技", "Ultimativer Angriff", "Attaque ultime", "Ataque definitivo", "Attacco supremo", "Ataque supremo"},
    {"Stats", "能力", "Attribute", "Attributs", "Atributos", "Attributi", "Atributos"},
    {"Links", "連結", "Verbindungen", "Liens", "Enlaces", "Collegamenti", "Conexões"},
    {"Diagonals", "斜め", "Diagonalen", "Diagonales", "Diagonales", "Diagonali", "Diagonais"},
    {"Shop", "ショップ", "Laden", "Boutique", "Tienda", "Negozio", "Loja"},
    {"My cards", "所持カード", "Meine Karten", "Mes cartes", "Mis cartas", "Le mie carte", "Minhas cartas"},
    {"Card shop", "カードショップ", "Kartenladen", "Boutique de cartes", "Tienda de cartas", "Negozio di carte", "Loja de cartas"},
    {"Shop stock", "販売品", "Sortiment", "En rayon", "En venta", "In vendita", "À venda"},
    {"All cards", "全カード", "Alle Karten", "Toutes les cartes", "Catálogo", "Tutte le carte", "Catálogo"},
    {"Owned", "所持済み", "Im Besitz", "Possédées", "En colección", "In possesso", "Na coleção"},
    {"Card", "カード", "Karte", "Carte", "Carta", "Carta", "Carta"},
    {"Owned", "所持数", "Besitz", "Possédées", "En propiedad", "Possedute", "Em posse"},
    {"Free copies", "未装備", "Freie Kopien", "Copies libres", "Copias libres", "Copie libere", "Cópias livres"},
    {"Price", "価格", "Preis", "Prix", "Precio", "Prezzo", "Preço"},
    {"Balance", "所持金", "Guthaben", "Solde", "Saldo", "Saldo", "Saldo"},
    {"After purchase", "購入後の残高", "Nach dem Kauf", "Après achat", "Saldo final", "Saldo finale", "Saldo final"},
    {"Sold out", "売り切れ", "Ausverkauft", "Épuisée", "Agotada", "Esaurita", "Esgotada"},
    {"Challenge reward", "チャレンジ報酬", "Herausforderungsbelohnung", "Récompense de défi", "Premio de reto", "Ricompensa sfida", "Prêmio de desafio"},
    {"Locked", "未解放", "Gesperrt", "Verrouillée", "Bloqueada", "Bloccata", "Bloqueada"},
    {"Not enough Zenies", "ゼニーが足りません", "Nicht genug Zeni", "Zénis insuffisants", "Zenies insuficientes", "Zeni insufficienti", "Zeni insuficientes"},
    {"No cards in this filter", "該当カードなし", "Keine passenden Karten", "Aucune carte pour ce filtre", "No hay cartas en este filtro", "Nessuna carta per questo filtro", "Nenhuma carta neste filtro"},
    {"Buy", "購入", "Kaufen", "Acheter", "Comprar", "Compra", "Comprar"},
    {"Equip", "装備", "Ausrüsten", "Équiper", "Equipar", "Equipaggia", "Equipar"},
    {"Remove card", "カードを外す", "Karte entfernen", "Retirer la carte", "Quitar carta", "Rimuovi carta", "Remover carta"},
    {"Unlock slot", "スロット解放", "Platz freischalten", "Débloquer un emplacement", "Abrir ranura", "Sblocca slot", "Liberar espaço"},
    {"Slot", "スロット", "Platz", "Emplacement", "Ranura", "Slot", "Espaço"},
    {"All slots open", "全スロット解放済み", "Alle Plätze offen", "Tous les emplacements ouverts", "Todas las ranuras abiertas", "Tutti gli slot sbloccati", "Todos os espaços liberados"},
    {"Back", "戻る", "Zurück", "Retour", "Volver", "Indietro", "Voltar"},
    {"Tab", "タブ", "Reiter", "Onglet", "Pestaña", "Scheda", "Aba"},
    {"Filter", "絞り込み", "Filter", "Filtre", "Filtro", "Filtro", "Filtro"},
    {"Slot preview", "装備プレビュー", "Platzvorschau", "Aperçu d’équipement", "Vista de ranura", "Anteprima slot", "Prévia do espaço"},
    {"New", "新規", "Neu", "Nouveau", "Nueva", "Nuova", "Nova"},
    {"Cancel", "キャンセル", "Abbrechen", "Annuler", "Cancelar", "Annulla", "Cancelar"},
    {"Confirm", "決定", "Bestätigen", "Confirmer", "Confirmar", "Conferma", "Confirmar"},
    {"Purchase unavailable", "購入できません", "Kauf nicht verfügbar", "Achat indisponible", "Compra no disponible", "Acquisto non disponibile", "Compra indisponível"},
    {"Slot unavailable", "解放できません", "Platz nicht verfügbar", "Emplacement indisponible", "Ranura no disponible", "Slot non disponibile", "Espaço indisponível"},
    {"Slot unlocked", "スロット解放完了", "Platz freigeschaltet", "Emplacement débloqué", "Ranura abierta", "Slot sbloccato", "Espaço liberado"},
    {"No free copies", "未装備のカードがありません", "Keine freien Kopien", "Aucune copie libre", "Sin copias libres", "Nessuna copia libera", "Sem cópias livres"},
    {"Empty", "空き", "Leer", "Vide", "Libre", "Vuoto", "Vazio"},
    {"You already own 30 copies", "所持数はすでに30枚です", "Du besitzt bereits 30 Exemplare", "Tu possèdes déjà 30 copies", "Ya tienes 30 copias", "Possiedi già 30 copie", "Você já tem 30 cópias"},
    {"Choose a card", "カードを選択", "Karte wählen", "Choisir une carte", "Elige una carta", "Scegli una carta", "Escolha uma carta"},
    {"Rewards", "報酬", "Belohnungen", "Récompenses", "Premios", "Ricompense", "Prêmios"},
    {"Select", "選択", "Auswählen", "Sélectionner", "Seleccionar", "Seleziona", "Selecionar"},
    {"Face down until picked", "選ぶまで裏向き", "Bis zur Auswahl verdeckt", "Masquée jusqu’au choix", "Boca abajo hasta elegirla", "Coperta fino alla scelta", "Oculta até a escolha"},
    {"Pick another", "別のカードを選択", "Andere Karte wählen", "Choisir une autre carte", "Elige otra", "Scegli un’altra carta", "Escolha outra"},
    {"Your opponent left cards on the field", "相手が戦場にカードを残した", "Dein Gegner hat Karten zurückgelassen", "Ton adversaire a laissé des cartes", "Tu rival ha dejado cartas en el campo", "Il rivale ha lasciato delle carte", "O rival deixou cartas no campo"},
    {"Pick one", "一枚選んでください", "Wähle eine", "Choisis-en une", "Elige una", "Scegline una", "Escolha uma"},
    {"Continue", "続ける", "Weiter", "Continuer", "Continuar", "Continua", "Continuar"},
    {"Map HP +# (max. 7000).", "マップ体力が#増加。上限7000。", "Karten-LP +# (max. 7000).", "PV sur la carte +# (max. 7000).", "Vida máxima en el mapa +# (tope de 7000).", "PV sulla mappa +# (max 7000).", "Vida no mapa +# (máx. 7000)."},
    {"Special attack chance on the map +# percentage points.", "マップで必殺技の発動率が#ポイント増加。", "Spezialangriffschance auf der Karte +# Prozentpunkte.", "Chances d’attaque spéciale sur la carte +# points de pourcentage.", "Probabilidad de ataque especial en el mapa +# puntos porcentuales.", "Probabilità di attacco speciale sulla mappa +# punti percentuali.", "Chance de ataque especial no mapa +# pontos percentuais."},
    {"Defense +#. The map uses half the total, rounded up.", "防御が#増加。マップでは合計の半分を切り上げ。", "Verteidigung +#. Auf der Karte zählt die aufgerundete Hälfte.", "Défense +#. Sur la carte, le total est divisé par deux et arrondi au supérieur.", "Defensa +#. En el mapa se aplica la mitad del total, redondeada hacia arriba.", "Difesa +#. Sulla mappa si usa metà del totale, arrotondata per eccesso.", "Defesa +#. No mapa vale metade do total, arredondada para cima."},
    {"Rush power on the map +#.", "マップで連撃の威力が#増加。", "Serienschaden auf der Karte +#.", "Puissance d’enchaînement sur la carte +#.", "Potencia de cadena en el mapa +#.", "Potenza combo sulla mappa +#.", "Poder de combo no mapa +#."},
    {"Smash power on the map +#.", "マップで強打の威力が#増加。", "Schmetterschaden auf der Karte +#.", "Puissance de frappe sur la carte +#.", "Potencia de impacto en el mapa +#.", "Potenza d’impatto sulla mappa +#.", "Poder de impacto no mapa +#."},
    {"Energy blast power on the map +#.", "マップで気弾の威力が#増加。", "Energiegeschossstärke auf der Karte +#.", "Puissance des tirs de ki sur la carte +#.", "Potencia de proyectil en el mapa +#.", "Potenza dei colpi di ki sulla mappa +#.", "Poder de rajada de energia no mapa +#."},
    {"Extra hit chance +# percentage points.", "追撃の発動率が#ポイント増加。", "Chance auf Zusatztreffer +# Prozentpunkte.", "Chances de coup supplémentaire +# points de pourcentage.", "Probabilidad de golpe extra +# puntos porcentuales.", "Probabilità di colpo extra +# punti percentuali.", "Chance de golpe extra +# pontos percentuais."},
    {"Special attack power on the map +#.", "マップで必殺技の威力が#増加。", "Spezialangriffsstärke auf der Karte +#.", "Puissance d’attaque spéciale sur la carte +#.", "Potencia de ataque especial en el mapa +#.", "Potenza dell’attacco speciale sulla mappa +#.", "Poder de ataque especial no mapa +#."},
    {"Map special +#. Marked diagonals +#, except links.", "マップで必殺技が#増加。矢印の斜めカードに#追加。連結カードは対象外。", "Spezial auf der Karte +#. Markierte Diagonalen +#, außer Verbindungen.", "Spéciale sur la carte +#. Diagonales indiquées +#, sauf les liens.", "Ataque especial en el mapa +#. Diagonales marcadas +#, salvo enlaces.", "Attacco speciale sulla mappa +#. Diagonali indicate +#, tranne i collegamenti.", "Ataque especial no mapa +#. Diagonais indicadas +#, exceto conexões."},
    {"Adds # to cards along the arrows, except other links.", "矢印の先にあるカードに#追加。他の連結カードは対象外。", "Karten in Pfeilrichtung +#, außer anderen Verbindungen.", "Ajoute # aux cartes dans le sens des flèches, sauf aux autres liens.", "Suma # a las cartas que indican las flechas, salvo a otros enlaces.", "Aggiunge # alle carte indicate dalle frecce, tranne gli altri collegamenti.", "Soma # às cartas indicadas pelas setas, exceto outras conexões."},
    {"Level", "レベル", "Stufe", "Niveau", "Nivel", "Livello", "Nível"},
}};

inline constexpr int Columna(int idioma) {
  return idioma >= 1 && idioma <= 6 ? idioma - 1 : idioma == 9 ? 6 : 0;
}
inline const char* Tr(int idioma, Rotulo texto) { return kTextos[texto][Columna(idioma)]; }

inline std::string TextosJa() {
  std::string textos;
  for (const auto& texto : kTextos) textos += texto[1];
  return textos;
}

inline std::string Efecto(int idioma, Rotulo texto, int valor, int vecinos = 0) {
  std::string s = Tr(idioma, texto);
  auto separador = s.find('#');
  if (separador != std::string::npos) s.replace(separador, 1, std::to_string(valor));
  separador = s.find('#');
  if (separador != std::string::npos) s.replace(separador, 1, std::to_string(vecinos));
  return s;
}

}  // namespace dbz3::another_road::cartas_ui
