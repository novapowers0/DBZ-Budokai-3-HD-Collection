// Incluido por sdbh.inl. El registro privado no utiliza roster[8], ni consume un proxy.
bool RegistrarRemateAR(unsigned lados) try {
  if (!lados || lados > 3 || !PermitirRemateAR()) return false;
  const auto dir = ModsRoot() / "_roster/ar_trunks20";
  if (roster::HuellaSesion(dir / "heroes.sdb") != "8dfcb0eefd209dec8c8bae06ddfef230510b79087849649423a03a588d324ba5" ||
      roster::HuellaSesion(dir / "xml_focos.bin") != "68156ac34ded95aa4d25db47a0b1e220425961e340d288063d5bee9d62a6f869" ||
      roster::HuellaSesion(dir / "heroes.sdg") != "2f60ec0f56703b7f6e8aa83c3af2f812730479d65bba2e72dbc111cb233251bf")
    return false;
  auto b = std::make_shared<EscenaMod>();
  std::ifstream sdb(dir / "heroes.sdb", std::ios::binary);
  std::ifstream foc(dir / "xml_focos.bin", std::ios::binary);
  if (!sdb || !foc || !b->Leer(sdb) || !b->LeerFocos(foc) ||
      b->titulo != "Burning Attack" || b->codigos.size() != 1 || b->manos.size() < 4 ||
      !b->escena || b->accesorio || b->focos.size() != 312 || b->efectos.size() != 1 || b->sonidos.size() != 6) return false;
  const auto& t = b->codigos.front();
  if (t.codigo != 0x4a0 || t.pista != 2 || t.inicio || t.duracion != 312 || t.reloj != 312)
    return false;
  for (int i = 0; i < 2; ++i)
    if ((lados & (1u << i)) && !another_road::trunks20::ActorEnDuelo(i)) return false;
  b->capa = dir / "heroes.sdg";
  b->tenaza = true;
  std::lock_guard lock(mutex);
  if (bancoAR || !PermitirRemateAR()) return false;
  bancoAR = std::move(b);
  ladosAR.store(lados);
  return true;
} catch (const std::exception&) {
  return false;
}

void RetirarRemateAR() {
  std::lock_guard lock(mutex);
  if (!bancoAR) return;
  ladosAR.store(0);
  for (int i = 0; i < 2; ++i) {
    if (publicada.lado[i].banco == bancoAR) Cortar(i);
    for (auto* e : {&publicada, &dibujable}) {
      if (e->lado[i].banco != bancoAR) continue;
      e->lado[i] = {};
      if (e->camaraAR) e->camara = e->camaraAR = false;
    }
  }
  corteSPX = false;
  activo = publicada.lado[0].banco || publicada.lado[1].banco;
  bancoAR.reset();
}
