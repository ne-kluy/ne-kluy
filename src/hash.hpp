#pragma once
// Хеширование: SHA-256, HMAC, PBKDF2 и scrypt (RFC 6234, 2104, 8018, 7914).
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace nk::hash {

using Digest = std::array<std::uint8_t, 32>;

class Sha256 {
public:
    Sha256& add(const void* data, std::size_t size);
    Digest finish();

private:
    void block(const std::uint8_t* p);
    std::array<std::uint32_t, 8> h_{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                    0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::array<std::uint8_t, 64> buf_{};
    std::size_t used_ = 0;
    std::uint64_t total_ = 0;
};

Digest sha256(const std::string& text);
Digest hmac(const std::string& key, const std::string& text);
std::string pbkdf2(const std::string& pass, const std::string& salt, unsigned rounds, std::size_t size);

struct ScryptCost { std::uint32_t n = 16384, r = 8, p = 1; };
std::string scrypt(const std::string& pass, const std::string& salt, ScryptCost cost, std::size_t size);

std::string hex(const void* data, std::size_t size);
std::string hex(const std::string& bytes);
std::string randomHex(std::size_t bytes);
bool sameText(const std::string& a, const std::string& b);  // время не зависит от места отличия

}  // namespace nk::hash
