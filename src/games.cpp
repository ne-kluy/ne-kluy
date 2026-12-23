#include "games.hpp"

#include <algorithm>
#include <numeric>
#include <set>

#include "game_texts.hpp"
#include "hash.hpp"

namespace nk {
namespace {

using json::Value;
using Array = Value::Array;
using Object = Value::Object;

std::vector<int> pickSome(std::size_t total, std::size_t need, Rng& rng) {
    std::vector<int> all(total);
    std::iota(all.begin(), all.end(), 0);
    std::shuffle(all.begin(), all.end(), rng);
    all.resize(std::min(total, need));
    return all;
}

// Набор разных номеров от 0 до count-1.
std::set<int> readChoice(const Value& list, int count) {
    std::set<int> out;
    if (!list.as<Array>()) throw BadAnswer("Ответ не распознан");
    for (const auto& v : list.items()) {
        const int n = v.integer(0, count - 1, -1);
        if (n < 0 || !out.insert(n).second) throw BadAnswer("Ответ не распознан");
    }
    return out;
}

// 1. Найди крючок: отметить признаки обмана в трёх сообщениях.
class HookRound final : public Round {
    std::vector<int> picked_;

public:
    explicit HookRound(Rng& rng) : picked_(pickSome(texts::letters().size(), 3, rng)) {}

    Value view() const override {
        Array letters;
        for (const int i : picked_) {
            const auto& l = texts::letters()[static_cast<std::size_t>(i)];
            Array parts;
            for (const auto& p : l.parts) parts.push_back(p.text);
            letters.push_back(Object{{"from", l.from}, {"parts", parts}});
        }
        return Object{{"letters", letters}};
    }
    Value answer(const Value& input, double) override {
        const auto& given = input["marks"].items();
        if (given.size() != picked_.size()) throw BadAnswer("Нужно ответить по всем сообщениям");
        int caught = 0, total = 0;
        Array review;
        for (std::size_t i = 0; i < picked_.size(); ++i) {
            const auto& parts = texts::letters()[static_cast<std::size_t>(picked_[i])].parts;
            const auto marks = readChoice(given[i], static_cast<int>(parts.size()));
            int right = 0, wrong = 0;
            Array notes;
            for (std::size_t k = 0; k < parts.size(); ++k) {
                const bool hook = !parts[k].why.empty(), marked = marks.count(static_cast<int>(k)) > 0;
                total += hook;
                right += hook && marked;
                wrong += !hook && marked;
                notes.push_back(Object{{"hook", hook}, {"marked", marked}, {"why", parts[k].why}});
            }
            caught += std::max(0, right - wrong);
            review.push_back(notes);
        }
        finish(caught * 100 / total);
        return Object{{"review", review}};
    }
};

// 2. Разговор: пять реплик мошенника, на каждую три ответа в случайном порядке.
class TalkRound final : public Round {
    const texts::Talk& talk_;
    std::vector<std::vector<int>> order_;
    std::size_t step_ = 0;
    int sum_ = 0;

    Value line() const {
        const auto& s = talk_.steps[step_];
        Array replies;
        for (const int i : order_[step_]) replies.push_back(s.replies[static_cast<std::size_t>(i)].text);
        return Object{{"step", static_cast<int>(step_)}, {"says", s.says}, {"replies", replies}};
    }

public:
    explicit TalkRound(Rng& rng) : talk_(texts::talks()[rng() % texts::talks().size()]) {
        for (const auto& s : talk_.steps) order_.push_back(pickSome(s.replies.size(), s.replies.size(), rng));
    }
    Value view() const override {
        return Object{{"who", talk_.who}, {"total", static_cast<int>(talk_.steps.size())}, {"line", line()}};
    }
    Value answer(const Value& input, double) override {
        // Номер шага не даёт засчитать повторно отправленный ответ.
        if (input["step"].integer(0, 99, -1) != static_cast<int>(step_)) throw BadAnswer("Этот ответ уже принят");
        const auto& order = order_[step_];
        const int choice = input["reply"].integer(0, static_cast<int>(order.size()) - 1, -1);
        if (choice < 0) throw BadAnswer("Ответ не распознан");
        const auto& reply = talk_.steps[step_].replies[static_cast<std::size_t>(order[static_cast<std::size_t>(choice)])];
        sum_ += reply.points;
        Object out{{"points", reply.points}, {"note", reply.note}};
        if (++step_ == talk_.steps.size()) {
            finish(sum_ * 100 / (20 * static_cast<int>(talk_.steps.size())));
            out["ending"] = talk_.ending;
        } else {
            out["line"] = line();
        }
        return out;
    }
};

// 3. Настоящий или подделка: восемь адресов, примерно половина поддельные.
class AddressRound final : public Round {
    struct Item { std::string shop, real, shown, why; };
    std::vector<Item> items_;

public:
    explicit AddressRound(Rng& rng) {
        const auto& shops = texts::shops();
        const auto chosen = pickSome(shops.size(), 8, rng);
        std::vector<bool> fake(chosen.size());
        const std::size_t fakes = 3 + rng() % 3;  // 3, 4 или 5: число заранее не угадать
        std::fill_n(fake.begin(), fakes, true);
        std::shuffle(fake.begin(), fake.end(), rng);
        for (std::size_t i = 0; i < chosen.size(); ++i) {
            const auto& shop = shops[static_cast<std::size_t>(chosen[i])];
            const std::string real = shop.name + ".example";
            Item item{shop.title, real, real, ""};
            if (fake[i]) {
                const auto options = fakeAddresses(shop.name);
                const auto& f = options[rng() % options.size()];
                item.shown = f.address;
                item.why = f.why;
            }
            items_.push_back(std::move(item));
        }
    }
    Value view() const override {
        Array out;
        for (const auto& i : items_) out.push_back(Object{{"shop", i.shop}, {"real", i.real}, {"shown", i.shown}});
        return Object{{"items", out}};
    }
    Value answer(const Value& input, double) override {
        const auto& given = input["fake"].items();
        if (given.size() != items_.size()) throw BadAnswer("Нужно ответить по всем адресам");
        int right = 0;
        Array review;
        for (std::size_t i = 0; i < items_.size(); ++i) {
            const bool* said = given[i].as<bool>();
            if (!said) throw BadAnswer("Ответ не распознан");
            const bool fake = !items_[i].why.empty(), ok = *said == fake;
            right += ok;
            review.push_back(Object{{"ok", ok}, {"fake", fake}, {"why", fake ? items_[i].why : "Адрес совпадает буква в букву."}});
        }
        finish(right * 100 / static_cast<int>(items_.size()));
        return Object{{"review", review}};
    }
};

// 4. Крепкий узел: собрать пароль из пяти случайных слов за минуту.
class KnotRound final : public Round {
    static constexpr int kNeed = 5, kSeconds = 60;
    struct Word { std::string text, weak; };
    std::vector<Word> words_;

public:
    explicit KnotRound(Rng& rng) {
        for (const int i : pickSome(texts::strongWords().size(), 9, rng)) words_.push_back({texts::strongWords()[static_cast<std::size_t>(i)], ""});
        for (const int i : pickSome(texts::weakWords().size(), 7, rng)) {
            const auto& w = texts::weakWords()[static_cast<std::size_t>(i)];
            words_.push_back({w.text, w.why});
        }
        std::shuffle(words_.begin(), words_.end(), rng);
    }
    Value view() const override {
        Array out;
        for (const auto& w : words_) out.push_back(w.text);
        return Object{{"words", out}, {"need", kNeed}, {"seconds", kSeconds}};
    }
    Value answer(const Value& input, double seconds) override {
        const auto chosen = readChoice(input["words"], static_cast<int>(words_.size()));
        const bool late = seconds > kSeconds + 3;  // три секунды на дорогу по сети
        if (!late && chosen.size() != kNeed) throw BadAnswer("Нужно выбрать пять слов");
        int strong = 0;
        Array review;
        for (const int i : chosen) {
            const auto& w = words_[static_cast<std::size_t>(i)];
            strong += w.weak.empty();
            review.push_back(Object{{"word", w.text}, {"ok", w.weak.empty()}, {"why", w.weak}});
        }
        int points = 0;
        if (!late) {
            points = strong * 16;
            // Надбавка за скорость только за полностью крепкий пароль.
            if (strong == kNeed) points += std::clamp(static_cast<int>((kSeconds - seconds) / 2), 0, 20);
        }
        finish(points);
        return Object{{"review", review}, {"late", late}, {"seconds", static_cast<int>(seconds)}};
    }
};

template <class R> class GameOf final : public Game {
    std::string id_;

public:
    explicit GameOf(std::string id) : id_(std::move(id)) {}
    std::string id() const override { return id_; }
    std::unique_ptr<Round> start(Rng& rng) const override { return std::make_unique<R>(rng); }
};

}  // namespace

void Round::finish(int score) {
    score_ = std::clamp(score, 0, 100);
    finished_ = true;
}

const std::vector<std::unique_ptr<Game>>& allGames() {
    static const auto games = [] {
        std::vector<std::unique_ptr<Game>> g;
        g.push_back(std::make_unique<GameOf<HookRound>>("hook"));
        g.push_back(std::make_unique<GameOf<TalkRound>>("talk"));
        g.push_back(std::make_unique<GameOf<AddressRound>>("address"));
        g.push_back(std::make_unique<GameOf<KnotRound>>("knot"));
        return g;
    }();
    return games;
}

const Game* findGame(const std::string& id) {
    for (const auto& g : allGames()) if (g->id() == id) return g.get();
    return nullptr;
}

std::vector<FakeAddress> fakeAddresses(const std::string& name) {
    static const std::pair<const char*, const char*> twins[] = {{"m", "rn"}, {"o", "0"}, {"l", "1"}, {"i", "l"}, {"e", "3"}};
    std::vector<FakeAddress> out;
    for (const auto& [from, to] : twins) {
        const auto at = name.find(from);
        if (at == std::string::npos) continue;
        std::string s = name;
        s.replace(at, 1, to);
        out.push_back({s + ".example", std::string("Вместо «") + from + "» стоит похожее «" + to + "»."});
        break;
    }
    for (std::size_t i = 1; i + 2 < name.size(); ++i) {
        if (name[i] == name[i + 1] || name[i] == '-' || name[i + 1] == '-') continue;
        std::string s = name;
        std::swap(s[i], s[i + 1]);
        out.push_back({s + ".example", "Две соседние буквы переставлены местами."});
        break;
    }
    const std::size_t middle = name.size() / 2;
    if (name[middle] != '-') out.push_back({name.substr(0, middle) + name[middle] + name.substr(middle) + ".example", "Одна буква лишняя: она написана дважды."});
    out.push_back({name + ".example.podarki.test", "Главное в адресе стоит в конце. Здесь сайт на самом деле podarki.test."});
    out.push_back({name + ".test", "Другое окончание: у настоящего сайта .example."});
    out.push_back({name + "-bonus.example", "К названию приписали лишнее слово. Это уже другой сайт."});
    return out;
}

std::string RoundBook::open(const std::string& game, std::unique_ptr<Round> round, std::int64_t now) {
    std::string key = hash::randomHex(16);
    std::lock_guard lock(m_);
    for (auto it = open_.begin(); it != open_.end();) it = now - it->second.started > kLifeMs ? open_.erase(it) : std::next(it);
    if (open_.size() >= kLimit) {
        const auto oldest = std::min_element(open_.begin(), open_.end(), [](const auto& a, const auto& b) { return a.second.started < b.second.started; });
        open_.erase(oldest);
    }
    open_[key] = {game, std::move(round), now};
    return key;
}

std::optional<RoundBook::Reply> RoundBook::answer(const std::string& key, const std::string& game, const Value& input, std::int64_t now) {
    std::lock_guard lock(m_);
    const auto it = open_.find(key);
    if (it == open_.end() || it->second.game != game || now - it->second.started > kLifeMs) return std::nullopt;
    auto& round = *it->second.round;
    Reply reply;
    reply.body = round.answer(input, static_cast<double>(now - it->second.started) / 1000.0);
    reply.finished = round.finished();
    reply.score = round.score();
    reply.game = game;
    if (reply.finished) open_.erase(it);  // раунд засчитывается один раз
    return reply;
}

std::size_t RoundBook::size() const {
    std::lock_guard lock(m_);
    return open_.size();
}

}  // namespace nk
