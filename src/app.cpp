#include "app.hpp"

#include <algorithm>
#include <charconv>

#include "hash.hpp"
#include "tasks.hpp"

namespace nk {
namespace {

using http::Request;
using http::Response;
using json::Value;
using Array = Value::Array;
using Object = Value::Object;

constexpr std::int64_t kSessionMs = 30LL * 24 * 60 * 60 * 1000;
constexpr int kTaskLimit = 50;
constexpr const char* kCookie = "nk_session";

Response reply(const Value& body, int status = 200) {
    Response r;
    r.status = status;
    r.body = body.dump();
    r.headers.emplace_back("Cache-Control", "no-store");
    return r;
}

Value body(const Request& r) {
    // Чужая страница не может отправить такой тип без разрешения браузера.
    if (r.header("content-type").compare(0, 16, "application/json") != 0) throw ApiError{415, "Нужен запрос в формате JSON"};
    try {
        Value v = json::parse(r.body);
        if (!v.as<Object>()) throw ApiError{400, "Запрос не распознан"};
        return v;
    } catch (const json::ParseError&) {
        throw ApiError{400, "Запрос не распознан"};
    }
}

std::vector<std::uint32_t> decode(const std::string& s) {
    std::vector<std::uint32_t> out;
    for (std::size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i++]);
        const int extra = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
        std::uint32_t code = extra == 0 ? c : c & (0x3Fu >> extra);
        for (int k = 0; k < extra && i < s.size(); ++k) code = code << 6 | (static_cast<unsigned char>(s[i++]) & 0x3Fu);
        out.push_back(code);
    }
    return out;
}

bool isDigit(std::uint32_t c) { return c >= '0' && c <= '9'; }

std::uint32_t foldLetter(std::uint32_t c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    if (c >= 0x410 && c <= 0x42F) return c + 32;   // А–Я
    if (c >= 0x400 && c <= 0x40F) return c + 80;   // Ё, І и другие
    if (c >= 0x48A && c <= 0x4BF && c % 2 == 0) return c + 1;  // Қ, Ғ, Ң, Ү, Ұ, Һ
    if (c >= 0x4D0 && c <= 0x52F && c % 2 == 0) return c + 1;  // Ә, Ө
    return c;
}

bool isLetter(std::uint32_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0x400 && c <= 0x481) || (c >= 0x48A && c <= 0x52F);
}

std::string clean(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::string clientOf(const Request& r) {
    const std::string forwarded = r.header("x-forwarded-for");
    return clean(forwarded.substr(0, forwarded.find(',')));
}

Id idFrom(const Request& r) {
    const auto it = r.params.find("id");
    const std::string& s = it->second;
    Id id = 0;
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), id);
    if (ec != std::errc() || end != s.data() + s.size() || id <= 0) throw ApiError{404, "Дело не найдено"};
    return id;
}

std::string taskTitle(const Value& v) {
    const std::string title = clean(v.text());
    if (title.empty()) throw ApiError{400, "Напишите, что нужно сделать"};
    if (letterCount(title) > 120) throw ApiError{400, "Сократите текст до 120 символов"};
    if (hidesNumber(title)) throw ApiError{400, "Не записывайте сюда номера карт, телефонов и документов"};
    return title;
}

std::string taskDue(const Value& v) {
    const std::string due = v.text();
    if (!due.empty() && !goodDate(due)) throw ApiError{400, "Проверьте дату"};
    return due;
}

Value taskView(const Task& t) {
    return Object{{"id", t.id}, {"title", t.title}, {"due", t.due}, {"done", t.done}};
}

Show showFrom(const Value& v) {
    const std::string s = v.text();
    if (s.empty() || s == "all") return Show::All;
    if (s == "open") return Show::Open;
    if (s == "late") return Show::Late;
    if (s == "done") return Show::Done;
    throw ApiError{400, "Такого отбора нет"};
}

std::string cookieLine(const Request& r, const std::string& token, std::int64_t seconds) {
    std::string line = std::string(kCookie) + "=" + token + "; Path=/; HttpOnly; SameSite=Lax; Max-Age=" + std::to_string(seconds);
    if (r.header("x-forwarded-proto") == "https") line += "; Secure";
    return line;
}

}  // namespace

std::size_t letterCount(const std::string& s) { return decode(s).size(); }

std::string foldCase(const std::string& s) {
    std::string out;
    for (const auto c : decode(s)) {
        const auto f = foldLetter(c);
        if (f < 0x80) out += static_cast<char>(f);
        else if (f < 0x800) { out += static_cast<char>(0xC0 | f >> 6); out += static_cast<char>(0x80 | (f & 63)); }
        else if (f < 0x10000) { out += static_cast<char>(0xE0 | f >> 12); out += static_cast<char>(0x80 | (f >> 6 & 63)); out += static_cast<char>(0x80 | (f & 63)); }
        else { out += static_cast<char>(0xF0 | f >> 18); out += static_cast<char>(0x80 | (f >> 12 & 63)); out += static_cast<char>(0x80 | (f >> 6 & 63)); out += static_cast<char>(0x80 | (f & 63)); }
    }
    return out;
}

bool goodNick(const std::string& nick) {
    const auto letters = decode(nick);
    if (letters.size() < 3 || letters.size() > 16 || hidesNumber(nick)) return false;
    return std::all_of(letters.begin(), letters.end(), [](std::uint32_t c) { return isLetter(c) || isDigit(c) || c == '_' || c == '-'; }) &&
           std::any_of(letters.begin(), letters.end(), isLetter);
}

bool goodDate(const std::string& d) {
    if (d.size() != 10 || d[4] != '-' || d[7] != '-') return false;
    for (const std::size_t i : {0, 1, 2, 3, 5, 6, 8, 9}) if (!isDigit(static_cast<unsigned char>(d[i]))) return false;
    const int y = std::stoi(d.substr(0, 4)), m = std::stoi(d.substr(5, 2)), day = std::stoi(d.substr(8, 2));
    if (y < 2020 || y > 2100 || m < 1 || m > 12 || day < 1) return false;
    const int days[] = {31, (y % 4 == 0 && y % 100 != 0) || y % 400 == 0 ? 29 : 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return day <= days[m - 1];
}

bool hidesNumber(const std::string& s) {
    int run = 0;
    for (const char c : s) {
        if (isDigit(static_cast<unsigned char>(c))) { if (++run >= 10) return true; }
        else if (c != ' ' && c != '-' && c != '(' && c != ')' && c != '+') run = 0;
    }
    return false;
}

void Limiter::trim(std::int64_t now) {
    for (auto it = hits_.begin(); it != hits_.end();) {
        auto& q = it->second;
        while (!q.empty() && now - q.front() >= window_) q.pop_front();
        it = q.empty() ? hits_.erase(it) : std::next(it);
    }
}
bool Limiter::full(const std::string& key, std::int64_t now) {
    std::lock_guard lock(m_);
    const auto it = hits_.find(key);
    if (it == hits_.end()) return false;
    auto& q = it->second;
    while (!q.empty() && now - q.front() >= window_) q.pop_front();
    return q.size() >= limit_;
}
void Limiter::hit(const std::string& key, std::int64_t now) {
    std::lock_guard lock(m_);
    if (hits_.size() > 5000) trim(now);
    hits_[key].push_back(now);
}
bool Limiter::allow(const std::string& key, std::int64_t now) {
    if (full(key, now)) return false;
    hit(key, now);
    return true;
}
void Limiter::clear(const std::string& key) {
    std::lock_guard lock(m_);
    hits_.erase(key);
}

App::App(Store& store, AppOptions options) : store_(store), options_(std::move(options)), rng_(options_.seed) { routes(); }

void App::routes() {
    const auto to = [this](Response (App::*method)(const Request&)) { return [this, method](const Request& r) { return (this->*method)(r); }; };
    router_.on("GET", "/api/health", [](const Request&) { return reply(Object{{"ok", true}}); });
    router_.on("POST", "/api/register", to(&App::signUp));
    router_.on("POST", "/api/login", to(&App::signIn));
    router_.on("POST", "/api/logout", to(&App::signOut));
    router_.on("GET", "/api/me", to(&App::me));
    router_.on("DELETE", "/api/me", to(&App::removeMe));
    router_.on("GET", "/api/tasks", [this](const Request& r) {
        Array list;
        for (const auto& t : store_.tasks(need(r).id)) list.push_back(taskView(t));
        return reply(Object{{"tasks", list}});
    });
    router_.on("POST", "/api/tasks/list", to(&App::listTasks));
    router_.on("POST", "/api/tasks", to(&App::addTask));
    router_.on("PATCH", "/api/tasks/:id", to(&App::changeTask));
    router_.on("DELETE", "/api/tasks/:id", [this](const Request& r) {
        if (!store_.removeTask(need(r).id, idFrom(r))) throw ApiError{404, "Дело не найдено"};
        return reply(Object{{"ok", true}});
    });
    router_.on("POST", "/api/games/:game/start", to(&App::startGame));
    router_.on("POST", "/api/games/:game/answer", to(&App::answerGame));
    router_.on("GET", "/api/rating", to(&App::rating));
}

std::optional<Response> App::handle(Request& r) {
    const auto fail = [](int status, const std::string& text) { return reply(Object{{"error", text}}, status); };
    if (r.path.compare(0, 5, "/api/") != 0) return std::nullopt;
    try {
        if (r.path != "/api/health" && !actions_.allow(clientOf(r), options_.now())) throw ApiError{429, "Слишком много запросов. Подождите минуту"};
        auto answer = router_.dispatch(r);
        return answer ? std::move(answer) : fail(404, "Такого адреса нет");
    } catch (const ApiError& e) {
        return fail(e.status, e.text);
    } catch (const BadAnswer& e) {
        return fail(400, e.what());
    }
}

std::optional<Account> App::visitor(const Request& r) {
    const std::string token = r.cookie(kCookie);
    if (token.size() != 64) return std::nullopt;
    const auto d = hash::sha256(token);
    return store_.sessionAccount(hash::hex(d.data(), d.size()), options_.now());
}

Account App::need(const Request& r) {
    auto a = visitor(r);
    if (!a) throw ApiError{401, "Сначала войдите в аккаунт"};
    return *a;
}

std::string App::passwordHash(const std::string& password, const std::string& salt) {
    {
        std::unique_lock lock(hashLock_);
        hashFree_.wait(lock, [this] { return hashing_ < 2; });
        ++hashing_;
    }
    struct Release {
        App& app;
        ~Release() { { std::lock_guard lock(app.hashLock_); --app.hashing_; } app.hashFree_.notify_one(); }
    } release{*this};
    return hash::hex(hash::scrypt(password, salt, {options_.scryptCost, 8, 1}, 32));
}

Response App::enter(const Request& r, const Account& a, int status) {
    const std::string token = hash::randomHex(32);
    const auto d = hash::sha256(token);
    const auto now = options_.now();
    store_.addSession(hash::hex(d.data(), d.size()), a.id, now + kSessionMs, now);
    Response out = reply(Object{{"nick", a.nick}}, status);
    out.headers.emplace_back("Set-Cookie", cookieLine(r, token, kSessionMs / 1000));
    return out;
}

Response App::signUp(const Request& r) {
    const Value in = body(r);
    const std::string nick = clean(in["nick"].text()), password = in["password"].text();
    if (!goodNick(nick)) throw ApiError{400, "Ник: от 3 до 16 знаков, буквы, цифры, «_» и «-». Не пишите телефон"};
    const auto size = letterCount(password);
    if (size < 8) throw ApiError{400, "Пароль: не меньше 8 знаков"};
    if (size > 100) throw ApiError{400, "Пароль: не больше 100 знаков"};
    if (foldCase(password) == foldCase(nick)) throw ApiError{400, "Пароль не должен совпадать с ником"};
    if (!signUps_.allow(clientOf(r), options_.now())) throw ApiError{429, "Слишком много новых аккаунтов. Попробуйте через час"};
    const std::string salt = hash::randomHex(16), hashed = passwordHash(password, salt);
    const auto id = store_.addAccount(nick, foldCase(nick), salt, hashed);
    if (!id) throw ApiError{409, "Этот ник уже занят"};
    return enter(r, Account{*id, nick, salt, hashed}, 201);
}

Response App::signIn(const Request& r) {
    const Value in = body(r);
    const std::string key = foldCase(clean(in["nick"].text())), password = in["password"].text();
    if (key.empty() || key.size() > 64 || password.empty() || password.size() > 400) throw ApiError{401, "Неверный ник или пароль"};
    const std::string attempt = key + "|" + clientOf(r);
    if (wrongPassword_.full(attempt, options_.now())) throw ApiError{429, "Много неверных попыток. Подождите 10 минут"};
    const auto a = store_.findAccount(key);
    // Для чужого ника считаем такой же хеш: по времени ответа не узнать, есть ли аккаунт.
    const std::string got = passwordHash(password, a ? a->salt : "нет такого аккаунта");
    if (!a || !hash::sameText(got, a->hash)) {
        wrongPassword_.hit(attempt, options_.now());
        throw ApiError{401, "Неверный ник или пароль"};
    }
    wrongPassword_.clear(attempt);
    return enter(r, *a, 200);
}

Response App::signOut(const Request& r) {
    body(r);
    const std::string token = r.cookie(kCookie);
    if (token.size() == 64) {
        const auto d = hash::sha256(token);
        store_.removeSession(hash::hex(d.data(), d.size()));
    }
    Response out = reply(Object{{"ok", true}});
    out.headers.emplace_back("Set-Cookie", cookieLine(r, "", 0));
    return out;
}

Response App::me(const Request& r) {
    const auto a = visitor(r);
    if (!a) return reply(Object{{"nick", nullptr}});
    Object best;
    int total = 0;
    for (const auto& [game, score] : store_.scores(a->id)) { best[game] = score; total += score; }
    return reply(Object{{"nick", a->nick}, {"scores", best}, {"total", total}});
}

Response App::removeMe(const Request& r) {
    const Account a = need(r);
    const std::string attempt = "delete|" + std::to_string(a.id), password = body(r)["password"].text();
    if (wrongPassword_.full(attempt, options_.now())) throw ApiError{429, "Много неверных попыток. Подождите 10 минут"};
    if (password.size() > 400 || !hash::sameText(passwordHash(password, a.salt), a.hash)) {
        wrongPassword_.hit(attempt, options_.now());
        throw ApiError{403, "Пароль не подошёл"};
    }
    store_.removeAccount(a.id);
    Response out = reply(Object{{"ok", true}});
    out.headers.emplace_back("Set-Cookie", cookieLine(r, "", 0));
    return out;
}

// Слова поиска личные, поэтому они приходят в теле запроса, а не в адресе.
Response App::listTasks(const Request& r) {
    const Account a = need(r);
    const Value in = body(r);
    const std::string text = clean(in["text"].text()), today = in["today"].text();
    if (letterCount(text) > 120) throw ApiError{400, "Сократите текст до 120 символов"};
    if (!goodDate(today)) throw ApiError{400, "Проверьте дату"};
    const auto all = store_.tasks(a.id);
    const auto counts = countTasks(all, today);
    const auto nearest = nearestTask(all, today);
    Array list;
    for (const auto& t : findTasks(selectTasks(all, showFrom(in["show"]), today), text)) list.push_back(taskView(t));
    return reply(Object{{"tasks", list},
                        {"counts", Object{{"all", counts.total}, {"open", counts.open}, {"late", counts.late}, {"done", counts.done}}},
                        {"nearest", nearest ? taskView(*nearest) : Value()}});
}

Response App::addTask(const Request& r) {
    const Account a = need(r);
    const Value in = body(r);
    const auto t = store_.addTask(a.id, taskTitle(in["title"]), taskDue(in["due"]), kTaskLimit);
    if (!t) throw ApiError{409, "В списке уже 50 дел. Удалите выполненные"};
    return reply(taskView(*t), 201);
}

Response App::changeTask(const Request& r) {
    const Account a = need(r);
    const Value in = body(r);
    TaskPatch patch;
    if (!in["title"].isNull()) patch.title = taskTitle(in["title"]);
    if (!in["due"].isNull()) patch.due = taskDue(in["due"]);
    if (const bool* done = in["done"].as<bool>()) patch.done = *done;
    if (!store_.updateTask(a.id, idFrom(r), patch)) throw ApiError{404, "Дело не найдено"};
    return reply(Object{{"ok", true}});
}

Response App::startGame(const Request& r) {
    body(r);
    const Game* game = findGame(r.params.at("game"));
    if (!game) throw ApiError{404, "Такой игры нет"};
    std::unique_ptr<Round> round;
    {
        std::lock_guard lock(rngLock_);
        round = game->start(rng_);
    }
    const Value view = round->view();
    return reply(Object{{"round", rounds_.open(game->id(), std::move(round), options_.now())}, {"task", view}}, 201);
}

Response App::answerGame(const Request& r) {
    const Value in = body(r);
    const auto result = rounds_.answer(in["round"].text(), r.params.at("game"), in, options_.now());
    if (!result) throw ApiError{404, "Раунд закончился. Начните новый"};
    Object out{{"result", result->body}, {"finished", result->finished}};
    if (result->finished) {
        out["score"] = result->score;
        const auto a = visitor(r);
        out["saved"] = a.has_value();
        if (a) out["best"] = store_.keepScore(a->id, result->game, result->score);
    }
    return reply(out);
}

Response App::rating(const Request&) {
    Array rows;
    for (const auto& row : store_.rating(50)) rows.push_back(Object{{"nick", row.nick}, {"total", row.total}, {"place", row.place}});
    return reply(Object{{"rows", rows}});
}

}  // namespace nk
