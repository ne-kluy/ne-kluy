#pragma once
// Маленький JSON: разбор и сборка текста.
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace nk::json {

struct ParseError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class Value {
public:
    using Array = std::vector<Value>;
    using Object = std::map<std::string, Value>;

    Value() = default;
    Value(std::nullptr_t) {}
    Value(bool b) : data_(b) {}
    Value(int n) : data_(static_cast<double>(n)) {}
    Value(std::int64_t n) : data_(static_cast<double>(n)) {}
    Value(double n) : data_(n) {}
    Value(const char* s) : data_(std::string(s)) {}
    Value(std::string s) : data_(std::move(s)) {}
    Value(Array a) : data_(std::move(a)) {}
    Value(Object o) : data_(std::move(o)) {}

    template <class T> const T* as() const { return std::get_if<T>(&data_); }

    // Безопасное чтение поля: если его нет, вернётся пустое значение.
    const Value& operator[](const std::string& key) const;
    std::string text(const std::string& fallback = "") const;
    // Целое число из диапазона [low, high]; иначе fallback.
    int integer(int low, int high, int fallback) const;
    const Array& items() const;
    bool isNull() const { return std::holds_alternative<std::nullptr_t>(data_); }

    std::string dump() const;

private:
    std::variant<std::nullptr_t, bool, double, std::string, Array, Object> data_{nullptr};
};

Value parse(const std::string& text);
bool validUtf8(const std::string& text);

}  // namespace nk::json
