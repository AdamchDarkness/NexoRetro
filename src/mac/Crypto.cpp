// Crypto sous macOS : SHA-256, nombres aléatoires et AES-256-GCM avec
// CommonCrypto, la bibliothèque de chiffrement fournie avec macOS.
//
// CommonCrypto n'offre pas (publiquement) le mode GCM : on le construit
// nous-mêmes, exactement comme le décrit la norme (NIST SP 800-38D), à partir
// du chiffrement AES d'un bloc de 16 octets. Le format des paquets est celui
// de la version Windows (net/Crypto.cpp, BCrypt) et d'Android :
//   nonce (12 octets) | texte chiffré | étiquette (16 octets)
// Un Mac, un PC et un téléphone se comprennent donc à travers le même relais.

#include "../net/Crypto.hpp"

#include <CommonCrypto/CommonCrypto.h>
#include <CommonCrypto/CommonRandom.h>

#include <algorithm>
#include <cstring>
#include <strings.h> // timingsafe_bcmp

namespace net {

namespace {

constexpr size_t kNonce = 12;
constexpr size_t kTag = 16;

// La clé AES, gardée en clair dans l'objet (32 octets).
struct Key {
    uint8_t bytes[32];
};

// Un bloc de 128 bits vu comme deux entiers de 64 bits, octets de poids fort
// d'abord (la norme GCM numérote les bits de gauche à droite).
struct Block {
    uint64_t hi = 0, lo = 0;
};

Block load(const uint8_t* p)
{
    Block b;
    for (int i = 0; i < 8; ++i) {
        b.hi = (b.hi << 8) | p[i];
        b.lo = (b.lo << 8) | p[8 + i];
    }
    return b;
}

void store(const Block& b, uint8_t* p)
{
    for (int i = 0; i < 8; ++i) {
        p[i] = static_cast<uint8_t>(b.hi >> (56 - 8 * i));
        p[8 + i] = static_cast<uint8_t>(b.lo >> (56 - 8 * i));
    }
}

// La multiplication dans le corps GF(2^128) de GCM (algorithme 1 de la norme) :
// lente mais simple, largement suffisante pour quelques paquets réseau.
Block multiply(const Block& x, const Block& y)
{
    Block z, v = y;
    for (int i = 0; i < 128; ++i) {
        const uint64_t word = i < 64 ? x.hi : x.lo;
        if ((word >> (63 - (i % 64))) & 1) {
            z.hi ^= v.hi;
            z.lo ^= v.lo;
        }
        const bool carry = v.lo & 1;
        v.lo = (v.lo >> 1) | (v.hi << 63);
        v.hi >>= 1;
        if (carry)
            v.hi ^= 0xE100000000000000ull; // le polynôme R = 11100001 || 0^120
    }
    return z;
}

// AES-256 d'un seul bloc (mode ECB : chaque bloc chiffré seul).
class Aes {
public:
    explicit Aes(const uint8_t* key)
    {
        m_ok = CCCryptorCreate(kCCEncrypt, kCCAlgorithmAES, kCCOptionECBMode, key, 32, nullptr, &m_cryptor) ==
               kCCSuccess;
    }
    ~Aes()
    {
        if (m_cryptor)
            CCCryptorRelease(m_cryptor);
    }
    Aes(const Aes&) = delete;
    Aes& operator=(const Aes&) = delete;

    bool ok() const { return m_ok; }
    void encrypt(const uint8_t in[16], uint8_t out[16]) const
    {
        size_t moved = 0;
        CCCryptorUpdate(m_cryptor, in, 16, out, 16, &moved);
    }

private:
    CCCryptorRef m_cryptor = nullptr;
    bool m_ok = false;
};

// GHASH : l'empreinte du texte chiffré (sans données associées), avec la clé H.
Block ghash(const Block& h, const uint8_t* data, size_t size)
{
    Block y;
    for (size_t pos = 0; pos < size; pos += 16) {
        uint8_t chunk[16] = {}; // le dernier morceau est complété par des zéros
        std::memcpy(chunk, data + pos, std::min<size_t>(16, size - pos));
        const Block c = load(chunk);
        y.hi ^= c.hi;
        y.lo ^= c.lo;
        y = multiply(y, h);
    }
    // Dernier bloc : longueur des données associées (0) et du texte, en bits.
    y.lo ^= static_cast<uint64_t>(size) * 8;
    return multiply(y, h);
}

// Le mode compteur : chaque bloc de texte est mélangé (XOR) avec le
// chiffrement d'un compteur qui part de J0 + 1.
void counterMode(const Aes& aes, const uint8_t j0[16], const uint8_t* in, uint8_t* out, size_t size)
{
    uint8_t counter[16];
    std::memcpy(counter, j0, 16);
    uint8_t stream[16];
    for (size_t pos = 0; pos < size; pos += 16) {
        // Incrémente les 32 derniers bits (gros-boutiste), comme le veut la norme.
        for (int i = 15; i >= 12; --i)
            if (++counter[i] != 0)
                break;
        aes.encrypt(counter, stream);
        const size_t n = std::min<size_t>(16, size - pos);
        for (size_t i = 0; i < n; ++i)
            out[pos + i] = in[pos + i] ^ stream[i];
    }
}

// Chiffre (texte chiffré + étiquette) ou déchiffre et vérifie l'étiquette.
std::string aesGcm(bool encrypt, const uint8_t* key, const uint8_t* nonce, const uint8_t* data, size_t size, bool& ok)
{
    ok = false;
    const Aes aes(key);
    if (!aes.ok())
        return {};
    // H = AES(0) ; J0 = nonce || 00 00 00 01.
    uint8_t zero[16] = {}, hBytes[16];
    aes.encrypt(zero, hBytes);
    const Block h = load(hBytes);
    uint8_t j0[16] = {};
    std::memcpy(j0, nonce, kNonce);
    j0[15] = 1;
    uint8_t ej0[16];
    aes.encrypt(j0, ej0);

    if (encrypt) {
        std::string out(size + kTag, '\0');
        auto* o = reinterpret_cast<uint8_t*>(out.data());
        counterMode(aes, j0, data, o, size);
        uint8_t tag[16];
        store(ghash(h, o, size), tag);
        for (size_t i = 0; i < kTag; ++i)
            o[size + i] = tag[i] ^ ej0[i];
        ok = true;
        return out;
    }

    if (size < kTag)
        return {};
    const size_t textSize = size - kTag;
    uint8_t tag[16];
    store(ghash(h, data, textSize), tag);
    for (size_t i = 0; i < kTag; ++i)
        tag[i] ^= ej0[i];
    // Comparaison en temps constant : ne rien révéler sur l'étiquette attendue.
    if (timingsafe_bcmp(tag, data + textSize, kTag) != 0)
        return {};
    std::string plain(textSize, '\0');
    counterMode(aes, j0, data, reinterpret_cast<uint8_t*>(plain.data()), textSize);
    ok = true;
    return plain;
}

} // namespace

void randomBytes(void* out, size_t size)
{
    // Le générateur cryptographique du système.
    CCRandomGenerateBytes(out, size);
}

std::array<uint8_t, 32> sha256(const std::string& data)
{
    std::array<uint8_t, 32> digest{};
    CC_SHA256(data.data(), static_cast<CC_LONG>(data.size()), digest.data());
    return digest;
}

SecureChannel::~SecureChannel()
{
    reset();
}

void SecureChannel::reset()
{
    delete static_cast<Key*>(m_key);
    m_key = nullptr;
}

bool SecureChannel::init(const std::array<uint8_t, 16>& secret)
{
    reset();
    // Même clé que sous Windows : SHA-256 du préfixe et du secret.
    const std::array<uint8_t, 32> key =
        sha256("NexoRetro-relais-v1" + std::string(reinterpret_cast<const char*>(secret.data()), secret.size()));
    auto* k = new Key;
    std::memcpy(k->bytes, key.data(), 32);
    m_key = k;
    randomBytes(m_prefix, sizeof(m_prefix));
    m_counter = 0;
    return true;
}

std::string SecureChannel::seal(const std::string& plain)
{
    if (!m_key)
        return {};
    uint8_t nonce[kNonce];
    std::memcpy(nonce, m_prefix, 4);
    const uint64_t counter = ++m_counter;
    std::memcpy(nonce + 4, &counter, 8);
    bool ok = false;
    const std::string sealed = aesGcm(true, static_cast<Key*>(m_key)->bytes, nonce,
                                      reinterpret_cast<const uint8_t*>(plain.data()), plain.size(), ok);
    if (!ok)
        return {};
    return std::string(reinterpret_cast<const char*>(nonce), kNonce) + sealed;
}

bool SecureChannel::open(const uint8_t* data, size_t size, std::string& plain) const
{
    if (!m_key || size < kNonce + kTag)
        return false;
    bool ok = false;
    plain = aesGcm(false, static_cast<Key*>(m_key)->bytes, data, data + kNonce, size - kNonce, ok);
    return ok;
}

} // namespace net
