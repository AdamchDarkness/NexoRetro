// Vérifie l'AES-256-GCM écrit à la main pour macOS (src/mac/Crypto.cpp)
// avec un exemple officiel de la norme (test case 15 de la publication GCM
// de McGrew et Viega) : si ce test passe, un Mac chiffre exactement comme
// Windows et Android, et ils se comprennent sur le relais du jeu en ligne.
//
//   clang++ -std=c++20 tools/mac/gcm_test.cpp -o gcm_test && ./gcm_test

#include "../../src/mac/Crypto.cpp" // [C++] inclus en entier : on accède à aesGcm (privée)

#include <cstdio>
#include <string>

namespace {

std::string fromHex(const char* hex)
{
    std::string out;
    for (size_t i = 0; hex[i] && hex[i + 1]; i += 2)
        out.push_back(static_cast<char>(std::stoi(std::string(hex + i, 2), nullptr, 16)));
    return out;
}

} // namespace

int main()
{
    const std::string key = fromHex("feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308");
    const std::string nonce = fromHex("cafebabefacedbaddecaf888");
    const std::string plain = fromHex("d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
                                      "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b391aafd255");
    const std::string expected = fromHex("522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa"
                                         "8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662898015ad"
                                         "b094dac5d93471bdec1a502270e3cc6c"); // texte chiffré + étiquette
    const auto* k = reinterpret_cast<const uint8_t*>(key.data());
    const auto* n = reinterpret_cast<const uint8_t*>(nonce.data());

    bool ok = false;
    const std::string sealed =
        net::aesGcm(true, k, n, reinterpret_cast<const uint8_t*>(plain.data()), plain.size(), ok);
    if (!ok || sealed != expected) {
        std::puts("ÉCHEC : le chiffrement ne donne pas le résultat de la norme");
        return 1;
    }
    const std::string opened =
        net::aesGcm(false, k, n, reinterpret_cast<const uint8_t*>(sealed.data()), sealed.size(), ok);
    if (!ok || opened != plain) {
        std::puts("ÉCHEC : le déchiffrement ne retrouve pas le texte");
        return 1;
    }
    std::string tampered = sealed;
    tampered[3] ^= 1;
    net::aesGcm(false, k, n, reinterpret_cast<const uint8_t*>(tampered.data()), tampered.size(), ok);
    if (ok) {
        std::puts("ÉCHEC : un paquet modifié a été accepté");
        return 1;
    }
    std::puts("AES-256-GCM : conforme à la norme");
    return 0;
}
