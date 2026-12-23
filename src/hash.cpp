#include "hash.hpp"

#include <algorithm>
#include <cstring>
#include <random>
#include <stdexcept>
#include <vector>

namespace nk::hash {
namespace {

constexpr std::uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

constexpr std::uint32_t right(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
constexpr std::uint32_t left(std::uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

// Ключ HMAC подготавливается один раз, дальше копируется готовое состояние.
class Mac {
public:
    explicit Mac(const std::string& key) {
        std::array<std::uint8_t, 64> pad{};
        if (key.size() > pad.size()) {
            const Digest d = sha256(key);
            std::copy(d.begin(), d.end(), pad.begin());
        } else {
            std::copy(key.begin(), key.end(), pad.begin());
        }
        for (auto& b : pad) b ^= 0x36;
        inner_.add(pad.data(), pad.size());
        for (auto& b : pad) b ^= 0x36 ^ 0x5c;
        outer_.add(pad.data(), pad.size());
    }
    Digest operator()(const void* data, std::size_t size) const {
        Sha256 in = inner_, out = outer_;
        const Digest d = in.add(data, size).finish();
        return out.add(d.data(), d.size()).finish();
    }

private:
    Sha256 inner_, outer_;
};

void salsa8(std::uint32_t b[16]) {
    std::uint32_t x[16];
    std::copy(b, b + 16, x);
    auto quarter = [&x](int a, int b1, int c, int d) {
        x[b1] ^= left(x[a] + x[d], 7);
        x[c] ^= left(x[b1] + x[a], 9);
        x[d] ^= left(x[c] + x[b1], 13);
        x[a] ^= left(x[d] + x[c], 18);
    };
    for (int i = 0; i < 4; ++i) {
        quarter(0, 4, 8, 12); quarter(5, 9, 13, 1); quarter(10, 14, 2, 6); quarter(15, 3, 7, 11);
        quarter(0, 1, 2, 3); quarter(5, 6, 7, 4); quarter(10, 11, 8, 9); quarter(15, 12, 13, 14);
    }
    for (int i = 0; i < 16; ++i) b[i] += x[i];
}

void blockMix(std::vector<std::uint32_t>& b, std::vector<std::uint32_t>& tmp, std::size_t r) {
    std::uint32_t x[16];
    std::copy(b.end() - 16, b.end(), x);
    for (std::size_t i = 0; i < 2 * r; ++i) {
        for (std::size_t k = 0; k < 16; ++k) x[k] ^= b[i * 16 + k];
        salsa8(x);
        const std::size_t to = (i / 2 + (i % 2 ? r : 0)) * 16;
        std::copy(x, x + 16, tmp.begin() + static_cast<std::ptrdiff_t>(to));
    }
    b.swap(tmp);
}

}  // namespace

void Sha256::block(const std::uint8_t* p) {
    std::uint32_t w[64];
    for (int i = 0; i < 16; ++i)
        w[i] = std::uint32_t(p[i * 4]) << 24 | std::uint32_t(p[i * 4 + 1]) << 16 |
               std::uint32_t(p[i * 4 + 2]) << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; ++i) {
        const auto s0 = right(w[i - 15], 7) ^ right(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const auto s1 = right(w[i - 2], 17) ^ right(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    auto [a, b, c, d, e, f, g, h] = h_;
    for (int i = 0; i < 64; ++i) {
        const auto t1 = h + (right(e, 6) ^ right(e, 11) ^ right(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
        const auto t2 = (right(a, 2) ^ right(a, 13) ^ right(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    const std::uint32_t add[8] = {a, b, c, d, e, f, g, h};
    for (std::size_t i = 0; i < 8; ++i) h_[i] += add[i];
}

Sha256& Sha256::add(const void* data, std::size_t size) {
    const auto* p = static_cast<const std::uint8_t*>(data);
    total_ += size;
    while (size) {
        const std::size_t part = std::min(size, buf_.size() - used_);
        std::memcpy(buf_.data() + used_, p, part);
        used_ += part; p += part; size -= part;
        if (used_ == buf_.size()) { block(buf_.data()); used_ = 0; }
    }
    return *this;
}

Digest Sha256::finish() {
    const std::uint64_t bits = total_ * 8;
    const std::uint8_t one = 0x80, zero = 0;
    add(&one, 1);
    while (used_ != 56) add(&zero, 1);
    std::uint8_t tail[8];
    for (int i = 0; i < 8; ++i) tail[i] = static_cast<std::uint8_t>(bits >> (56 - 8 * i));
    add(tail, 8);
    Digest out;
    for (std::size_t i = 0; i < 32; ++i) out[i] = static_cast<std::uint8_t>(h_[i / 4] >> (24 - 8 * (i % 4)));
    return out;
}

Digest sha256(const std::string& text) { return Sha256().add(text.data(), text.size()).finish(); }
Digest hmac(const std::string& key, const std::string& text) { return Mac(key)(text.data(), text.size()); }

std::string pbkdf2(const std::string& pass, const std::string& salt, unsigned rounds, std::size_t size) {
    const Mac mac(pass);
    std::string out;
    for (std::uint32_t i = 1; out.size() < size; ++i) {
        std::string first = salt;
        for (int s = 24; s >= 0; s -= 8) first += static_cast<char>(i >> s);
        Digest u = mac(first.data(), first.size());
        Digest sum = u;
        for (unsigned k = 1; k < rounds; ++k) {
            u = mac(u.data(), u.size());
            for (std::size_t b = 0; b < sum.size(); ++b) sum[b] ^= u[b];
        }
        out.append(reinterpret_cast<const char*>(sum.data()), std::min(sum.size(), size - out.size()));
    }
    return out;
}

std::string scrypt(const std::string& pass, const std::string& salt, ScryptCost c, std::size_t size) {
    if (c.n < 2 || (c.n & (c.n - 1)) || !c.r || !c.p) throw std::invalid_argument("scrypt: неверная стоимость");
    const std::size_t words = 32 * std::size_t(c.r);
    std::string mixed = pbkdf2(pass, salt, 1, words * 4 * c.p);
    std::vector<std::uint32_t> x(words), tmp(words), memory(words * c.n);
    for (std::size_t part = 0; part < c.p; ++part) {
        auto* bytes = reinterpret_cast<std::uint8_t*>(&mixed[part * words * 4]);
        for (std::size_t i = 0; i < words; ++i)
            x[i] = bytes[i * 4] | std::uint32_t(bytes[i * 4 + 1]) << 8 |
                   std::uint32_t(bytes[i * 4 + 2]) << 16 | std::uint32_t(bytes[i * 4 + 3]) << 24;
        for (std::size_t i = 0; i < c.n; ++i) {
            std::copy(x.begin(), x.end(), memory.begin() + static_cast<std::ptrdiff_t>(i * words));
            blockMix(x, tmp, c.r);
        }
        for (std::size_t i = 0; i < c.n; ++i) {
            const std::size_t j = x[words - 16] & (c.n - 1);
            for (std::size_t k = 0; k < words; ++k) x[k] ^= memory[j * words + k];
            blockMix(x, tmp, c.r);
        }
        for (std::size_t i = 0; i < words; ++i)
            for (std::size_t b = 0; b < 4; ++b) bytes[i * 4 + b] = static_cast<std::uint8_t>(x[i] >> (8 * b));
    }
    return pbkdf2(pass, mixed, 1, size);
}

std::string hex(const void* data, std::size_t size) {
    static const char* digits = "0123456789abcdef";
    const auto* p = static_cast<const std::uint8_t*>(data);
    std::string out;
    out.reserve(size * 2);
    for (std::size_t i = 0; i < size; ++i) { out += digits[p[i] >> 4]; out += digits[p[i] & 15]; }
    return out;
}
std::string hex(const std::string& b) { return hex(b.data(), b.size()); }

std::string randomHex(std::size_t bytes) {
    thread_local std::random_device device;
    std::string raw(bytes, '\0');
    for (auto& c : raw) c = static_cast<char>(device() & 0xFF);
    return hex(raw);
}

bool sameText(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    unsigned diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i) diff |= static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i]);
    return diff == 0;
}

}  // namespace nk::hash
