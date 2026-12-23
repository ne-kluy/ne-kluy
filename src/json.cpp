#include "json.hpp"

#include <charconv>
#include <cmath>
#include <cstdio>

namespace nk::json {
namespace {

const Value kNull;
const Value::Array kEmpty;

void appendUtf8(std::string& out, std::uint32_t c) {
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 63));
    } else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 63));
        out += static_cast<char>(0x80 | (c & 63));
    } else {
        out += static_cast<char>(0xF0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 63));
        out += static_cast<char>(0x80 | ((c >> 6) & 63));
        out += static_cast<char>(0x80 | (c & 63));
    }
}

class Reader {
public:
    explicit Reader(const std::string& s) : s_(s) {}

    Value document() {
        Value v = value(0);
        skip();
        if (pos_ != s_.size()) fail("лишний текст после значения");
        return v;
    }

private:
    static constexpr int kMaxDepth = 16;
    const std::string& s_;
    std::size_t pos_ = 0;

    [[noreturn]] void fail(const char* why) const { throw ParseError(why); }

    void skip() {
        while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\n' || s_[pos_] == '\r' || s_[pos_] == '\t')) ++pos_;
    }
    char peek() const { return pos_ < s_.size() ? s_[pos_] : '\0'; }
    bool take(char c) {
        skip();
        if (peek() != c) return false;
        ++pos_;
        return true;
    }
    void word(const char* w) {
        for (; *w; ++w, ++pos_)
            if (peek() != *w) fail("неизвестное слово");
    }

    Value value(int depth) {
        if (depth > kMaxDepth) fail("слишком большая вложенность");
        skip();
        switch (peek()) {
            case '{': return object(depth);
            case '[': return array(depth);
            case '"': return Value(string());
            case 't': word("true"); return Value(true);
            case 'f': word("false"); return Value(false);
            case 'n': word("null"); return Value(nullptr);
            default: return number();
        }
    }

    Value object(int depth) {
        Value::Object out;
        ++pos_;
        if (take('}')) return Value(std::move(out));
        do {
            skip();
            if (peek() != '"') fail("ожидался ключ");
            std::string key = string();
            if (!take(':')) fail("ожидалось двоеточие");
            out.insert_or_assign(std::move(key), value(depth + 1));
        } while (take(','));
        if (!take('}')) fail("объект не закрыт");
        return Value(std::move(out));
    }

    Value array(int depth) {
        Value::Array out;
        ++pos_;
        if (take(']')) return Value(std::move(out));
        do out.push_back(value(depth + 1));
        while (take(','));
        if (!take(']')) fail("массив не закрыт");
        return Value(std::move(out));
    }

    std::uint32_t hex4() {
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i, ++pos_) {
            const char c = peek();
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<std::uint32_t>(c - 'A' + 10);
            else fail("неверный код символа");
        }
        return v;
    }

    std::string string() {
        std::string out;
        ++pos_;
        for (;;) {
            if (pos_ >= s_.size()) fail("строка не закрыта");
            const char c = s_[pos_++];
            if (c == '"') return out;
            if (static_cast<unsigned char>(c) < 0x20) fail("управляющий символ в строке");
            if (c != '\\') { out += c; continue; }
            const char e = peek();
            ++pos_;
            switch (e) {
                case '"': case '\\': case '/': out += e; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    std::uint32_t code = hex4();
                    if (code >= 0xDC00 && code < 0xE000) fail("неверная пара символов");
                    if (code >= 0xD800 && code < 0xDC00) {
                        if (peek() != '\\') fail("неверная пара символов");
                        ++pos_;
                        if (peek() != 'u') fail("неверная пара символов");
                        ++pos_;
                        const std::uint32_t low = hex4();
                        if (low < 0xDC00 || low > 0xDFFF) fail("неверная пара символов");
                        code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                    }
                    appendUtf8(out, code);
                    break;
                }
                default: fail("неизвестный знак после черты");
            }
        }
    }

    Value number() {
        const std::size_t begin = pos_;
        auto digits = [&] {
            const std::size_t from = pos_;
            while (peek() >= '0' && peek() <= '9') ++pos_;
            if (from == pos_) fail("ожидалась цифра");
        };
        if (peek() == '-') ++pos_;
        if (peek() == '0') ++pos_; else digits();
        if (peek() == '.') { ++pos_; digits(); }
        if (peek() == 'e' || peek() == 'E') {
            ++pos_;
            if (peek() == '+' || peek() == '-') ++pos_;
            digits();
        }
        double n = 0;
        const auto r = std::from_chars(s_.data() + begin, s_.data() + pos_, n);
        if (r.ec != std::errc() || !std::isfinite(n)) fail("неверное число");
        return Value(n);
    }
};

void quote(std::string& out, const std::string& s) {
    out += '"';
    for (const char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out += c;
                }
        }
    }
    out += '"';
}

struct Writer {
    std::string& out;
    void operator()(std::nullptr_t) const { out += "null"; }
    void operator()(bool b) const { out += b ? "true" : "false"; }
    void operator()(double n) const {
        char buf[32];
        const auto r = std::to_chars(buf, buf + sizeof buf, n);
        out.append(buf, r.ptr);
    }
    void operator()(const std::string& s) const { quote(out, s); }
    void operator()(const Value::Array& a) const {
        out += '[';
        bool first = true;
        for (const auto& v : a) {
            if (!first) out += ',';
            first = false;
            out += v.dump();
        }
        out += ']';
    }
    void operator()(const Value::Object& o) const {
        out += '{';
        bool first = true;
        for (const auto& [k, v] : o) {
            if (!first) out += ',';
            first = false;
            quote(out, k);
            out += ':';
            out += v.dump();
        }
        out += '}';
    }
};

}  // namespace

const Value& Value::operator[](const std::string& key) const {
    if (const auto* o = as<Object>())
        if (const auto it = o->find(key); it != o->end()) return it->second;
    return kNull;
}

std::string Value::text(const std::string& fallback) const {
    const auto* s = as<std::string>();
    return s ? *s : fallback;
}

int Value::integer(int low, int high, int fallback) const {
    const auto* n = as<double>();
    if (!n || *n < low || *n > high || std::floor(*n) != *n) return fallback;
    return static_cast<int>(*n);
}

const Value::Array& Value::items() const {
    const auto* a = as<Array>();
    return a ? *a : kEmpty;
}

std::string Value::dump() const {
    std::string out;
    std::visit(Writer{out}, data_);
    return out;
}

Value parse(const std::string& text) {
    if (!validUtf8(text)) throw ParseError("текст не в UTF-8");
    return Reader(text).document();
}

bool validUtf8(const std::string& s) {
    for (std::size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        int extra;
        std::uint32_t code, least;
        if (c < 0x80) { ++i; continue; }
        if ((c & 0xE0) == 0xC0) { extra = 1; code = c & 0x1F; least = 0x80; }
        else if ((c & 0xF0) == 0xE0) { extra = 2; code = c & 0x0F; least = 0x800; }
        else if ((c & 0xF8) == 0xF0) { extra = 3; code = c & 0x07; least = 0x10000; }
        else return false;
        if (i + static_cast<std::size_t>(extra) >= s.size()) return false;
        for (int k = 1; k <= extra; ++k) {
            const auto d = static_cast<unsigned char>(s[i + static_cast<std::size_t>(k)]);
            if ((d & 0xC0) != 0x80) return false;
            code = (code << 6) | (d & 0x3F);
        }
        if (code < least || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) return false;
        i += static_cast<std::size_t>(extra) + 1;
    }
    return true;
}

}  // namespace nk::json
