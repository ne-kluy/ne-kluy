#pragma once
// Игры. Каждая игра умеет начать раунд, раунд сам проверяет ответы и считает очки.
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "json.hpp"

namespace nk {

using Rng = std::mt19937;

struct BadAnswer : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class Round {
public:
    virtual ~Round() = default;
    virtual json::Value view() const = 0;  // что можно показать игроку: без правильных ответов
    // Принимает ответ и возвращает разбор. seconds: сколько прошло с начала раунда.
    virtual json::Value answer(const json::Value& input, double seconds) = 0;
    bool finished() const { return finished_; }
    int score() const { return score_; }

protected:
    void finish(int score);
    int score_ = 0;

private:
    bool finished_ = false;
};

class Game {
public:
    virtual ~Game() = default;
    virtual std::string id() const = 0;
    virtual std::unique_ptr<Round> start(Rng& rng) const = 0;
};

const std::vector<std::unique_ptr<Game>>& allGames();
const Game* findGame(const std::string& id);

// Способы подделать адрес. Возвращают адрес и объяснение подмены.
struct FakeAddress { std::string address, why; };
std::vector<FakeAddress> fakeAddresses(const std::string& name);

// Незаконченные раунды. Ключ раунда знает только тот, кто его начал.
class RoundBook {
public:
    struct Reply { json::Value body; bool finished = false; int score = 0; std::string game; };
    std::string open(const std::string& game, std::unique_ptr<Round> round, std::int64_t nowMs);
    std::optional<Reply> answer(const std::string& key, const std::string& game, const json::Value& input, std::int64_t nowMs);
    std::size_t size() const;

private:
    struct Entry { std::string game; std::unique_ptr<Round> round; std::int64_t started; };
    static constexpr std::int64_t kLifeMs = 30 * 60 * 1000;
    static constexpr std::size_t kLimit = 2000;
    mutable std::mutex m_;
    std::map<std::string, Entry> open_;
};

}  // namespace nk
