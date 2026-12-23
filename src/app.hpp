#pragma once
// Правила сайта: аккаунты, личные дела, игры и рейтинг.
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>

#include "games.hpp"
#include "http.hpp"
#include "store.hpp"

namespace nk {

struct ApiError {
    int status;
    std::string text;
};

// Не больше limit событий за окно времени для одного ключа.
class Limiter {
public:
    Limiter(std::size_t limit, std::int64_t windowMs) : limit_(limit), window_(windowMs) {}
    bool full(const std::string& key, std::int64_t now);
    void hit(const std::string& key, std::int64_t now);
    bool allow(const std::string& key, std::int64_t now);
    void clear(const std::string& key);

private:
    void trim(std::int64_t now);
    std::size_t limit_;
    std::int64_t window_;
    std::mutex m_;
    std::map<std::string, std::deque<std::int64_t>> hits_;
};

struct AppOptions {
    std::function<std::int64_t()> now;  // миллисекунды; в проверках время задаётся вручную
    unsigned seed;
    std::uint32_t scryptCost = 16384;
};

class App {
public:
    App(Store& store, AppOptions options);
    std::optional<http::Response> handle(http::Request& request);

private:
    void routes();
    Account need(const http::Request& r);
    std::optional<Account> visitor(const http::Request& r);
    std::string passwordHash(const std::string& password, const std::string& salt);
    http::Response enter(const http::Request& r, const Account& a, int status);

    http::Response signUp(const http::Request& r);
    http::Response signIn(const http::Request& r);
    http::Response signOut(const http::Request& r);
    http::Response me(const http::Request& r);
    http::Response removeMe(const http::Request& r);
    http::Response listTasks(const http::Request& r);
    http::Response addTask(const http::Request& r);
    http::Response changeTask(const http::Request& r);
    http::Response startGame(const http::Request& r);
    http::Response answerGame(const http::Request& r);
    http::Response rating(const http::Request& r);

    Store& store_;
    AppOptions options_;
    http::Router router_;
    RoundBook rounds_;
    std::mutex rngLock_;
    Rng rng_;
    // Хеш пароля занимает 16 МБ, поэтому одновременно считаются не больше двух.
    std::mutex hashLock_;
    std::condition_variable hashFree_;
    int hashing_ = 0;
    Limiter wrongPassword_{8, 10 * 60 * 1000};
    Limiter signUps_{20, 60 * 60 * 1000};
    Limiter actions_{240, 60 * 1000};
};

// Проверки полей, вынесены для автотестов.
std::size_t letterCount(const std::string& utf8);
std::string foldCase(const std::string& utf8);
bool goodNick(const std::string& nick);
bool goodDate(const std::string& date);
bool hidesNumber(const std::string& text);  // похоже на карту, телефон или ИИН

}  // namespace nk
