// SPDX-License-Identifier: MIT
#pragma once
#include "lamina_sb2.h"

namespace dbz3::another_road::retratos {

// Referencias a una carpeta opcional del usuario. Ningún nombre viene del
// diálogo, de la plantilla del equipo ni de un mod. Las coordenadas conservan
// las partes separadas (puños, pelo, halo) y excluyen el relleno transparente.
struct DibujoLocal {
  MarcoLamina marco;
  bool miraDerecha;
  int ancho, alto;
  const char* nombre;
  std::string_view huella;
  std::string_view traje = {};
};
// Las primeras 40 entradas se cotejan con kPosesSB2 en el mismo orden.
// La chaqueta y la armadura son dibujos distintos incluso en la misma forma.
inline constexpr DibujoLocal kDibujosLocales[] = {
    {{"gok", 0, 492, 16, 1644, 2032}, false, 2048, 2048, "psp/2048x2048/0000000040da8cd1a87641b3",
     "50437db4138511e8f7bf714e3aee05d72393fe757d2ed4d1db11eb466b328034"},
    {{"gok", 1, 492, 16, 1644, 2032}, false, 2048, 2048, "psp/2048x2048/00000000fa77e444182392a0",
     "c2cac17a217835f2aeacceceb455b88070aeb6aa0391f79b0acbd2d356c65149"},
    {{"gok", 2, 464, 4, 1588, 2044}, true, 2048, 2048, "psp/2048x2048/00000000d08b36adc1557447",
     "e324907ab61ee8c06072bd58b3222fa3c21ee31a1213ff15f95fce695bc7e5bd"},
    {{"gok", 3, 40, 6, 969, 2040}, true, 1024, 2048, "psp/1024x2048/00000000eddbfea9688df2e4",
     "ee6ba7f91714abf7585debf9916f3a8dd7c7f74b29bd176b39a4f30ff9bce48e"},
    {{"gok", 4, 108, 68, 1940, 1984}, true, 2048, 2048, "psp/2048x2048/0000000038e13779e06e373c",
     "33daa7715f91ebccf62a1f8ed07d786af5914ed82c2dce2af9b079547c8f5214"},
    {{"ghl", 0, 32, 70, 996, 1984}, false, 1024, 2048, "psp/1024x2048/0000000015e12c87a0ca3d3a",
     "0975003178cae1aabfcaf5aa5d78948cdbe6279659e7efef837a3145d62a6ba8"},
    {{"ghl", 1, 432, 88, 1624, 1968}, false, 2048, 2048, "psp/2048x2048/000000002270add66a50baa8",
     "cc995bd8f2b6c25a61891ac7ad00c20fa7f2d94bae3879288a9d6399d15283e9"},
    {{"ghl", 2, 424, 80, 1468, 1972}, false, 2048, 2048, "psp/2048x2048/000000008b84c8ff6349dc4f",
     "144194ae36632442ac2d79aa422b260dcfc540844a8c3f83d1f91453c4e5cf26"},
    {{"ghm", 0, 456, 16, 1600, 2040}, true, 2048, 2048, "psp/2048x2048/00000000dee36eb322b1e2af",
     "8354bfc83b9d8eef8c240d2f14a07587f10298e1b306435735704d4704975682"},
    {{"ghm", 1, 70, 13, 896, 2040}, true, 1024, 2048, "psp/1024x2048/00000000cd27fe5fc9883dc7",
     "8e84e95d0dbb1a89d580f8a2f6ddb22b592149e0caf3d3e38a14b7d65ec63a31"},
    {{"ghm", 2, 448, 12, 1604, 2040}, true, 2048, 2048, "psp/2048x2048/00000000513c8ecc97bad426",
     "1bd5081f4b9866f1bd5310474ae978fb9e7e130e563ac2c5f75e7c311921fc34"},
    {{"ghm", 3, 255, 16, 1796, 2036}, true, 2048, 2048, "psp/2048x2048/000000001dcf0ac21c85f431",
     "14b7c6ac77629f031e6e93792db82cc57e902b2721b128ba1516167bae9ddb80"},
    {{"vgt", 0, 68, 56, 1004, 1996}, true, 1024, 2048, "psp/1024x2048/000000008a8c003a8c965ea6",
     "3b8934bb2795d17ee37854d291f2acbba6c7af4d842c78b59596f36612dc299f"},
    {{"vgt", 1, 331, 16, 1722, 2036}, true, 2048, 2048, "psp/2048x2048/00000000a2fc27c3fc192575",
     "db4479326731dc128046f3806c7dba7d95a177af97f603ab89188c9580a02248"},
    {{"vgt", 2, 300, 15, 1753, 2036}, true, 2048, 2048, "psp/2048x2048/00000000b2cf432158c9412b",
     "f845abdb38404af53638f4b4cf45dcaabc4931f0f47d7adba61c5a53263b657d"},
    {{"vgt", 3, 8, 8, 1012, 2040}, true, 1024, 2048, "psp/1024x2048/00000000fc113946692d4ac1",
     "de5407fe83e2d89eb12ab81dc206cd2f23a190c48f0a5d4203d6d9f2c1b24ed8"},
    {{"trf", 0, 276, 56, 1776, 1997}, true, 2048, 2048, "psp/2048x2048/00000000f2be406702080f59",
     "55e6c4f08d931619bba4d78c1f41b50e821d4e14e140c8da3cb36221b03bcc85"},
    {{"trf", 1, 204, 19, 1848, 2032}, true, 2048, 2048, "psp/2048x2048/000000008fa08e7ad71af136",
     "85f1193a25bb42fe08f51f3690eed6f7299e77a19f8d48128b1c8d79e40b411d"},
    {{"gtx", 0, 32, 99, 982, 1948}, true, 1024, 2048, "psp/1024x2048/000000006a7bf5ad9003b424",
     "4b79af2e24bcb2d7d14a56c80a45fdf215598376a524f4f3037065dd05712abb"},
    {{"gtx", 1, 340, 8, 1708, 2040}, false, 2048, 2048, "psp/2048x2048/0000000072dac6f59530e015",
     "4c56f25fa9fdc3c6560cec906c06a7adf69ab74fd773bbfff9785e4704f77723"},
    {{"gtx", 2, 212, 12, 1836, 2037}, false, 2048, 2048, "psp/2048x2048/00000000bf0a0b30f9f9c674",
     "7a04bcf8c11581e548bf7bec3cfb09efaf48e0fc2fc56cb8a67086a17dddbbf6"},
    {{"ggt", 0, 11, 52, 1016, 1996}, true, 1024, 2048, "psp/1024x2048/00000000c72ebc45af369a5b",
     "527173532a46e0ea65cdea5f967217d372adc71865b3ee3935686b30fac9b753"},
    {{"vto", 0, 268, 94, 1781, 1956}, true, 2048, 2048, "psp/2048x2048/0000000056a79c5d3f18c090",
     "46b1f7f1021aab006f04f452d77b04981c0b995350a8275997f0c890a6784bae"},
    {{"vto", 1, 224, 23, 1824, 2028}, true, 2048, 2048, "psp/2048x2048/00000000a2583c7846e59bd7",
     "a00cb5e4476982abd0d9169d50fa9b76b48d46047c085d3197ff6caa9b4643ac"},
    {{"kll", 0, 292, 172, 1764, 1880}, false, 2048, 2048, "psp/2048x2048/00000000f3862e4f3a6630cd",
     "f6668f5a337292c002fd2513a9a04358985831ed891345a8d661096a0be4a06b"},
    {{"kll", 1, 280, 184, 1776, 1868}, true, 2048, 2048, "psp/2048x2048/000000009da61c23ea48eed1",
     "0bc027ea57a671beaae39b731070a8aab00fe2646fae5adb618f0c37a960284b"},
    {{"18g", 0, 492, 49, 1556, 1996}, true, 2048, 2048, "psp/2048x2048/00000000c6ef7513f8aec423",
     "4c80c72b536608f5bd06b691c3b2d680ff9d6cbdccf2e1874654171e12203a23"},
    {{"pic", 0, 331, 136, 1722, 1908}, true, 2048, 2048, "psp/2048x2048/00000000e5c6c050e8592bf3",
     "34c1d0fd30ff656adafb7cbca76d1eaf2a44733b23c93a686c991cce6e1ee5b5"},
    {{"pic", 1, 16, 285, 2037, 1769}, true, 2048, 2048, "psp/2048x2048/00000000695b6aa6a2778d73",
     "90ec88fe850d4d12dce27fc711ee02c62310d7522a6c08a429208b538bf9cc8f"},
    {{"pkh", 0, 20, 16, 2040, 2037}, true, 2048, 2048, "psp/2048x2048/00000000ce23a4cf1387c821",
     "80120a804bc160f99c4992d534428d9e98d43d13e8882bf2e1b162c7973bef3a"},
    {{"frz", 0, 457, 180, 1600, 1869}, true, 2048, 2048, "psp/2048x2048/00000000a344bcb8dade97e5",
     "7d2637d86b27a6873c096aa312bb99b3bfd000a3626b0569bfb1b5cdc9f3ff29"},
    {{"frz", 1, 263, 280, 1788, 1768}, true, 2048, 2048, "psp/2048x2048/00000000d3935412db3f18f8",
     "7c67ace3effb5920502191c43a9af9cd1f66babb0f526ab80473c2011f02c6fe"},
    {{"cel", 0, 263, 12, 1794, 2036}, true, 2048, 2048, "psp/2048x2048/0000000015616bbea9f301e2",
     "25fd8594b6680a981e976d3edded19953006453229d7d3dd3752d89e7f7f69f6"},
    {{"cel", 1, 160, 12, 1896, 2036}, true, 2048, 2048, "psp/2048x2048/00000000723d01c9b2c7b8b5",
     "c1e8f26cb17885d5db63966bebd7119195c7433b18713451db6197a35bedb50e"},
    {{"brl", 0, 129, 8, 1927, 2040}, true, 2048, 2048, "psp/2048x2048/00000000d24b8bb3a684cacc",
     "a4cf601b3b1a28ded90bb8965bbe3cb48eb97e8cab6db4f6ff1aba6bad9ace51"},
    {{"brl", 1, 8, 124, 2040, 1924}, true, 2048, 2048, "psp/2048x2048/0000000015fac570f9a87ac6",
     "4e43830bcdc577bb7f13b27df7621381204d35d5eaa584d819a27084ce0bfa6b"},
    {{"bul", 0, 373, 196, 1681, 1856}, true, 2048, 2048, "psp/2048x2048/000000004d0af31a91d8c7ae",
     "7b98becd8d52d73734ebf95957b25843bb314abc09d6b0e43c6945440592b4d0"},
    {{"coo", 0, 428, 48, 1627, 2000}, true, 2048, 2048, "psp/2048x2048/0000000063de6e8929a83c98",
     "146647db273fa2f177ad987e1deea961d57619553eadc167922307031b88751c"},
    {{"coo", 1, 290, 19, 1767, 2032}, true, 2048, 2048, "psp/2048x2048/0000000011991ec1ee38f777",
     "95abae6e5954f771e64f72ea98a02c1123602ae22ccd8c88d30e0e38de176ff7"},
    {{"jnb", 0, 312, 8, 1735, 2044}, false, 2048, 2048, "psp/2048x2048/000000009534d31e774b28d0",
     "9ad3e89b9b885a08202dc2833ccb7ad190555b6e96c2882df98c1f4322525be1"},
    {{"bdk", 0, 0, 117, 957, 1200}, true, 1024, 2048, "psp/1024x2048/00000000a659bae708f74980",
     "35621a40aec138eab777b7d9cfdc16c60cfc4ec4786f5bfca4b4c8e2e2a93ebc"},
    {{"ghf", 0, 16, 196, 768, 1088}, false, 1024, 2048, "psp/1024x2048/00000000192169e104f67a71",
     "c394a630dc04acca6ea918d04dda85fb7485880ab0d88d4711ff9081e0b63e94"},
    {{"ghf", 0, 0, 190, 752, 1088}, true, 1024, 2048, "psp/1024x2048/00000000eb64523c6a6a3765",
     "0e50670aaec90db1fe361b6ec4acc24f5f0cf9560d1e90febfaf20862e3a76d4"},
    {{"ghf", 1, 0, 232, 912, 1200}, true, 1024, 2048, "psp/1024x2048/00000000564b1e19b53048d6",
     "23940a3cab97e5fb9d9d3b9efd434a07a3a27f8c1b262cccdc9e7bfeb4c3c26a"},
    {{"ghf", 2, 0, 169, 956, 1200}, true, 1024, 2048, "psp/1024x2048/00000000f6e86e479a9a8064",
     "2f80c295eef8c0f62666b84e47170c226e03738faa451f53ebf6d61c38d68fad"},
    {{"ghf", 3, 88, 207, 960, 1200}, false, 1024, 2048, "psp/1024x2048/0000000086b8b3bf110b2a92",
     "d248b68f1f97d3b771031c8a74396a863b5cb43c5650ea0c212334b5d8716851"},
    {{"dbr", 0, 420, 348, 1920, 1660}, true, 2048, 2048, "psp/2048x2048/00000000bae6f825414f00cf",
     "113b21f99aca5565965efd92a1ed8f300f13fe0fe4a1ebae537689751a7bf6b4"},
    {{"bum", 0, 0, 273, 959, 1200}, true, 1024, 2048, "psp/1024x2048/00000000c1a8bc8faa0eed90",
     "9c534e28239252348ef524d36cdc2e02739ee36543fa220b8d8d9e1d03da60b1"},
    {{"bus", 0, 4, 84, 620, 1088}, true, 1024, 2048, "psp/1024x2048/000000001c103f0d901ee959",
     "51c0891d39f9c0e190272efeaf192ee90c509184538ff47a563383617ee76e4c"},
    {{"bus", 1, 0, 82, 955, 1200}, true, 1024, 2048, "psp/1024x2048/00000000a2e7c8aa22a30f85",
     "b1ad1b220c087bd2458c636196183ef44f403e028d14309eca13e4bd754cadd3"},
    {{"bus", 2, 0, 134, 956, 1200}, true, 1024, 2048, "psp/1024x2048/00000000459051f292a39db1",
     "ab92e1af6e5c60bb98f269c3cf8acc0c122532998bac22f720eddfc60bc1e4b3"},
    {{"coo", 2, 0, 226, 976, 1200}, true, 1024, 2048, "psp/1024x2048/00000000a9074f2e96df196c",
     "231801b941924f20195f65e86d0dd7fdd87cb617160f19d03e8d55adbdb628a0"},
    {{"gok", 5, 4, 56, 928, 1200}, true, 1024, 2048, "psp/1024x2048/00000000190cd709352583b5",
     "8132b8f8ade84a9546d62d705f76ad758167232522c023845a58e7211ff0246a"},
    {{"trf", 0, 40, 231, 891, 1200}, true, 2048, 2048, "psp/2048x2048/00000000230a6e79e72c56db",
     "02a5f63289363e3bea0a470d6da03237b68bad0cc4bebf9d76d796b50c9b6dfd", "armadura"},
    {{"trf", 1, 287, 120, 1832, 1552}, true, 2048, 2048, "psp/2048x2048/000000002cf5e5bd85d84099",
     "55d99f899c8d20f1071b6b723a275b12420d4ad5e172cc60e7cb1572e160ca1a", "armadura"},
    {{"bab", 0, 0, 239, 856, 1188}, true, 1024, 2048, "psp/1024x2048/000000003142d48e5168884b",
     "a14aa6959fb7ec02dc4dc824a43c675e22f4eae2bbe265571ab3d067526d82df"},
    {{"llanura", -3, 0, 0, 1920, 1088}, false, 2048, 2048, "psp/2048x2048/00000000244d621a6c867530",
     "5729e43cec70144a5a54e8bb86ee8e417eb40a0a46c14f2a18ddd1aab1a6ffea"},
    {{"aldea", -3, 0, 0, 1920, 1088}, false, 2048, 2048, "psp/2048x2048/000000002bdfaecd74d0d08e",
     "5f8668a602b8710a734503c088ca1562a2498d8eab77be1f4dcdf58d211dae57"},
    {{"canon", -3, 0, 0, 1920, 1088}, false, 2048, 2048, "psp/2048x2048/0000000036f66e126a0d36b0",
     "7b184ee6cb0fd4a9325348c8173540506e4c012b410ebd98a117a9087149ba10"},
    {{"otromundo", -3, 0, 0, 1920, 1088}, false, 2048, 2048, "psp/2048x2048/000000004ece1bc7ad8a663e",
     "d42959a89d2a45ecc94f46b04b695a75b5ea928e511d9cef397267ae92c398e3"},
    {{"islas", -3, 0, 0, 1920, 1088}, false, 2048, 2048, "psp/2048x2048/00000000609942896e60d2fe",
     "f424ca925fdb1bb6d680c2e0d10bc747c90c700582435cb62e9bfcc9e10bfdfe"},
    {{"urbana", -3, 0, 0, 1920, 1088}, false, 2048, 2048, "psp/2048x2048/00000000ae8ae6740c8a8f44",
     "58003820253a969cb5459ccf1cf33963f2a02026625ff98325ede458c0074190"},
    {{"ciudad", -3, 0, 0, 1920, 1088}, false, 2048, 2048, "psp/2048x2048/00000000b2d46e0e3675c121",
     "62b289e437e2468d52c2ce314d2be2a82f46e19e32129e1191f49e6788f11671"},
    {{"namek", -3, 0, 0, 1920, 1088}, false, 2048, 2048, "psp/2048x2048/00000000b3aaa75850aeed5f",
     "78a1df9d34d13376ad8a1de90ab9279851ac1ce7e896952808e975c3f2e3ea97"},
    {{"kaiosama", -3, 0, 0, 1920, 1088}, false, 2048, 2048, "psp/2048x2048/00000000b3b730484fc87442",
     "1bff73e6dac7906d5aa17ed67fb4fd68a5e2954bc50d02b160a3e0e77cd94083"},
    {{"meseta", -3, 0, 0, 1920, 1088}, false, 2048, 2048, "psp/2048x2048/00000000f238829c0cdf1f16",
     "e1a9d11dde5832e5556f508ec7b26a31dc7eb21cc106537730dfc58c40e9860c"},
};

// El diálogo de Another Road usa la mano extendida. La pose inclinada de la
// lámina sigue disponible para la ficha y como reserva si falta la de diálogo.
inline constexpr DibujoLocal kPaikuhanDialogo =
    {{"pkh", 0, 272, 52, 1668, 2048}, true, 2048, 2048, "psp/2048x2048/00000000696e061bcb410b56",
     "215007f83195ad8a7f35ac2cb4d97594ed70da671f6ae79578304870ed329a08"};
inline constexpr DibujoLocal kPaikuhanSonrisa =
    {{"pkh", 0, 0, 0, 793, 1200}, true, 1024, 2048, "psp/1024x2048/0000000086721a6b57eae46d",
     "2c1a55a231de01b58ab3501b920045ecfa13ac571049f6b83e8bca76b9e2c134"};
inline constexpr DibujoLocal kPaikuhanGrito =
    {{"pkh", 0, 0, 0, 793, 1200}, true, 1024, 2048, "psp/1024x2048/000000006b0cafb8e088d457",
     "d70aa31eb3e877382177c9a7784d6a5fd916f522334584b86af4295b178024bd"};

#include "gestos_sb2.inl"

constexpr const DibujoLocal* ExpresionPaikuhan(std::string_view gesto) {
  if (gesto == "sonrisa") return &kPaikuhanSonrisa;
  if (gesto == "grito") return &kPaikuhanGrito;
  return nullptr;
}

constexpr const DibujoLocal* FichaLocal(std::string_view nombre) {
  if (!nombre.starts_with("psp/")) return nullptr;
  if (nombre == kPaikuhanDialogo.nombre) return &kPaikuhanDialogo;
  if (nombre == kPaikuhanSonrisa.nombre) return &kPaikuhanSonrisa;
  if (nombre == kPaikuhanGrito.nombre) return &kPaikuhanGrito;
  for (const auto& d : kDibujosLocales)
    if (nombre == d.nombre) return &d;
  for (const auto& d : kCaras)
    if (nombre == d.nombre) return &d;
  return nullptr;
}

constexpr const DibujoLocal* BustoLocal(std::string_view clave, int forma,
                                       std::string_view traje, bool ladoDerecho) {
  if (forma < -1 || forma > 7) return nullptr;
  if (!traje.empty() && (clave != "trf" || traje != "armadura")) return nullptr;
  // La radio usa una pose de identificación. La forma de combate no cambia.
  if (forma == -1) forma = 0;
  const DibujoLocal* alternativa = nullptr;
  for (const auto& d : kDibujosLocales) {
    if (clave != d.marco.clave || forma != d.marco.forma || traje != d.traje) continue;
    if (d.miraDerecha != ladoDerecho) return &d;
    alternativa = &d;
  }
  return alternativa;
}

constexpr const DibujoLocal* PaisajeLocal(std::string_view lugar) {
  for (const auto& d : kDibujosLocales)
    if (d.marco.forma == -3 && d.marco.clave == lugar) return &d;
  return nullptr;
}

// Estatura visible sobre una misma línea de apoyo. No duplicar el efecto
// con una escala en el ancho ni con la altura de vuelo del modelo de combate.
constexpr float EscalaDialogo(std::string_view clave, int forma = -1) {
  // Misma cabeza que su forma 1: el pelo base es mas bajo.
  if (clave == "ghf" && forma <= 0) return .876f;
  if (clave == "bab") return .71f;
  if (clave == "gtx" || clave == "kll" || clave == "ghl") return .78f;
  if (clave == "bul" || clave == "frz") return .83f;
  if (clave == "18g" || clave == "vgt") return .89f;
  if (clave == "trf" || clave == "trx" || clave == "ghm" || clave == "ghf" || clave == "gok" || clave == "bdk") return .93f;
  return 1.f;
}
static_assert([] {
  for (const auto& d : kDibujosLocales) {
    const auto& m = d.marco;
    if (m.x < 0 || m.y < 0 || m.finX > d.ancho || m.finY > d.alto ||
        m.Ancho() <= 0 || m.Alto() <= 0 || d.huella.size() != 64 ||
        !std::string_view(d.nombre).starts_with("psp/")) return false;
  }
  for (const auto& m : kPosesSB2) {
    if (!BustoLocal(m.clave, m.forma, {}, false)) return false;
  }
  return true;
}());
}  // namespace dbz3::another_road::retratos
