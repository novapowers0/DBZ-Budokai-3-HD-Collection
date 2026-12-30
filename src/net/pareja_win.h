// Primitivas de Windows CNG. La clave de validacion del buzon NO cifra el codigo de sala.
#pragma once

#if !defined(_WIN32)
#error "pareja_win.h usa Windows CNG (bcrypt) y solo se puede incluir en Windows"
#endif

#include <windows.h>
#include <bcrypt.h>
#include <cstring>
#include <stdexcept>
#include <string>

namespace dbz3::lobby::crypto {

inline void Check(NTSTATUS status) {
  if (!BCRYPT_SUCCESS(status)) throw std::runtime_error("CNG");
}
struct Algorithm {
  BCRYPT_ALG_HANDLE h = nullptr;
  explicit Algorithm(LPCWSTR name, ULONG flags = 0) { Check(BCryptOpenAlgorithmProvider(&h, name, nullptr, flags)); }
  ~Algorithm() { BCryptCloseAlgorithmProvider(h, 0); }
  Algorithm(const Algorithm&) = delete;
};
struct Key {
  BCRYPT_KEY_HANDLE h = nullptr;
  Key() = default;
  Key(const Key&) = delete;
  ~Key() { if (h) BCryptDestroyKey(h); }
};
inline PUCHAR Bytes(const std::string& s) { return reinterpret_cast<PUCHAR>(const_cast<char*>(s.data())); }
inline std::string Random(ULONG n) {
  std::string b(n, 0);
  Check(BCryptGenRandom(nullptr, Bytes(b), n, BCRYPT_USE_SYSTEM_PREFERRED_RNG));
  return b;
}
inline std::string Hex(const std::string& b) {
  constexpr char digits[] = "0123456789abcdef";
  std::string result;
  for (unsigned char c : b) { result += digits[c >> 4]; result += digits[c & 15]; }
  return result;
}
inline bool IsHex(const std::string& s, size_t n) {
  return s.size() == n && s.find_first_not_of("0123456789abcdef") == std::string::npos;
}
inline std::string Decode(const std::string& s) {  // tras IsHex
  auto nibble = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
  std::string b;
  for (size_t i = 1; i < s.size(); i += 2) b += char(nibble(s[i - 1]) * 16 + nibble(s[i]));
  return b;
}
inline std::string Mac(const std::string& key, const std::string& text) {
  static const Algorithm alg(BCRYPT_SHA256_ALGORITHM, BCRYPT_ALG_HANDLE_HMAC_FLAG);
  std::string out(32, 0);
  Check(BCryptHash(alg.h, Bytes(key), ULONG(key.size()), Bytes(text), ULONG(text.size()), Bytes(out), 32));
  return out;
}
inline bool Equal(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  unsigned diff = 0;
  for (size_t i = 0; i < a.size(); ++i) diff |= unsigned(a[i] ^ b[i]);
  return diff == 0;
}

struct Ephemeral {
  Algorithm alg{BCRYPT_ECDH_P256_ALGORITHM};
  Key own;
  std::string pub;
  Ephemeral() {
    Check(BCryptGenerateKeyPair(alg.h, &own.h, 256, 0));
    Check(BCryptFinalizeKeyPair(own.h, 0));
    std::string blob(sizeof(BCRYPT_ECCKEY_BLOB) + 64, 0);
    ULONG n = 0;
    Check(BCryptExportKey(own.h, nullptr, BCRYPT_ECCPUBLIC_BLOB, Bytes(blob), ULONG(blob.size()), &n, 0));
    if (n != blob.size()) throw std::runtime_error("P256");
    pub = Hex(blob.substr(sizeof(BCRYPT_ECCKEY_BLOB)));
  }
  std::string Derive(const std::string& other, const std::string& context) const {
    if (!IsHex(other, 128) || other == pub) throw std::runtime_error("peer");
    BCRYPT_ECCKEY_BLOB header{BCRYPT_ECDH_PUBLIC_P256_MAGIC, 32};
    std::string blob(reinterpret_cast<const char*>(&header), sizeof header);
    blob += Decode(other);
    Key peer;
    Check(BCryptImportKeyPair(alg.h, nullptr, BCRYPT_ECCPUBLIC_BLOB, &peer.h, Bytes(blob), ULONG(blob.size()), 0));
    std::string material(32, 0);
    BCRYPT_SECRET_HANDLE secret = nullptr;
    Check(BCryptSecretAgreement(own.h, peer.h, &secret, 0));
    wchar_t sha[] = BCRYPT_SHA256_ALGORITHM;
    BCryptBuffer buffer{sizeof sha, KDF_HASH_ALGORITHM, sha};
    BCryptBufferDesc params{BCRYPTBUFFER_VERSION, 1, &buffer};
    ULONG n = 0;
    const auto status = BCryptDeriveKey(secret, BCRYPT_KDF_HASH, &params, Bytes(material), 32, &n, 0);
    BCryptDestroySecret(secret);
    Check(status);
    if (n != 32) throw std::runtime_error("KDF");
    return Mac(material, "dbz3-quick-v1:" + context);
  }
};

// Un unico sobre por pareja: nonce de 12 bytes, texto cifrado de 11, etiqueta de 16.
inline std::string Room(const std::string& shared, const std::string& input, bool seal) {
  if (seal ? input.size() != 11 : !IsHex(input, 78)) return {};
  Algorithm aes(BCRYPT_AES_ALGORITHM);
  wchar_t mode[] = BCRYPT_CHAIN_MODE_GCM;
  Check(BCryptSetProperty(aes.h, BCRYPT_CHAINING_MODE, reinterpret_cast<PUCHAR>(mode), sizeof mode, 0));
  Key key;
  const auto k = Mac(shared, "room");
  Check(BCryptGenerateSymmetricKey(aes.h, &key.h, nullptr, 0, Bytes(k), 32, 0));
  std::string box = seal ? Random(12) + std::string(27, 0) : Decode(input);
  BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
  BCRYPT_INIT_AUTH_MODE_INFO(info);
  info.pbNonce = Bytes(box);
  info.cbNonce = 12;
  info.pbTag = Bytes(box) + 23;
  info.cbTag = 16;
  ULONG n = 0;
  if (seal) {
    Check(BCryptEncrypt(key.h, Bytes(input), 11, &info, nullptr, 0, Bytes(box) + 12, 11, &n, 0));
    return n == 11 ? Hex(box) : std::string();
  }
  std::string code(11, 0);
  if (!BCRYPT_SUCCESS(BCryptDecrypt(key.h, Bytes(box) + 12, 11, &info, nullptr, 0, Bytes(code), 11, &n, 0))) return {};
  return n == 11 ? code : std::string();
}
}  // namespace dbz3::lobby::crypto
