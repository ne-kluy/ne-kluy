// Автотесты без сторонних библиотек. Запуск: tests [unit|store|api]
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <set>
#include <thread>

#include "../src/app.hpp"
#include "../src/game_texts.hpp"
#include "../src/hash.hpp"
#include "../src/tasks.hpp"

using namespace nk;
using json::Value;

namespace {

int passed = 0, failed = 0;
void check(const std::string& name, bool ok) {
    std::cout << (ok ? "OK    " : "FAIL  ") << name << "\n";
    ok ? ++passed : ++failed;
}
template <class E, class F> bool throws(F f) {
    try { f(); } catch (const E&) { return true; } catch (...) {}
    return false;
}
Value J(const std::string& s) { return json::parse(s); }

// ---------- отдельные модули ----------
void unit() {
    const auto hexOf = [](const hash::Digest& d) { return hash::hex(d.data(), d.size()); };
    check("SHA-256: образец abc", hexOf(hash::sha256("abc")) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    check("SHA-256: пустая строка", hexOf(hash::sha256("")) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    check("HMAC: образец RFC 4231", hexOf(hash::hmac("Jefe", "what do ya want for nothing?")) == "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
    check("PBKDF2: образец RFC 7914", hash::hex(hash::pbkdf2("passwd", "salt", 1, 64)) == "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc49ca9cccf179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783");
    check("scrypt: образец 1 RFC 7914", hash::hex(hash::scrypt("", "", {16, 1, 1}, 64)) == "77d6576238657b203b19ca42c18a0497f16b4844e3074ae8dfdffa3fede21442fcd0069ded0948f8326a753a0fc81f17e8d3e0fb2e0d3628cf35e20c38d18906");
    check("scrypt: образец 2 RFC 7914", hash::hex(hash::scrypt("password", "NaCl", {1024, 8, 16}, 64)) == "fdbabe1c9d3472007856e7190d01e9fe7c6ad7cbc8237830e77376634b3731622eaf30d92e22a3886ff109279d9830dac727afb94a83ee6d8360cbdfa2cc0640");
    check("Случайные ключи не повторяются", hash::randomHex(16) != hash::randomHex(16) && hash::randomHex(16).size() == 32);
    check("Сравнение хешей", hash::sameText("abc", "abc") && !hash::sameText("abc", "abd") && !hash::sameText("abc", "ab"));

    check("JSON: разбор и сборка", J(R"({"b":[1,true,null,"ы\n"],"a":-2.5})").dump() == R"({"a":-2.5,"b":[1,true,null,"ы\n"]})");
    check("JSON: символ из двух частей", J(R"("\ud83d\udc1f")").text() == "\xF0\x9F\x90\x9F");
    bool bad = true;
    for (const char* s : {"", "{", "[1,]", "{\"a\"}", "01", "1.", "\"\\ud800\"", "tru", "1 2", "\"\n\"", "1e999"}) bad = bad && throws<json::ParseError>([&] { J(s); });
    check("JSON: 11 неверных текстов отклонены", bad);
    check("JSON: слишком глубокая вложенность", throws<json::ParseError>([] { J(std::string(40, '[') + std::string(40, ']')); }));
    check("JSON: неверный UTF-8", throws<json::ParseError>([] { J("\"\xC0\xAF\""); }));

    const auto parse = [](const std::string& s) { http::RequestParser p; p.feed(s.data(), s.size()); return p; };
    http::RequestParser slow;
    const std::string post = "POST /api/x?y=1 HTTP/1.1\r\nContent-Length: 4\r\nCookie: a=1; nk=2\r\n\r\nтю";
    for (const char c : post) slow.feed(&c, 1);
    check("HTTP: запрос по одному байту", slow.state() == http::RequestParser::State::Ready && slow.request().body == "тю" && slow.request().path == "/api/x" && slow.request().cookie("nk") == "2");
    check("HTTP: неверная первая строка: 400", parse("ПРИВЕТ\r\n\r\n").error() == 400);
    check("HTTP: большое тело: 413", parse("POST / HTTP/1.1\r\nContent-Length: 99999\r\n\r\n").error() == 413);
    check("HTTP: большой заголовок: 431", parse("GET / HTTP/1.1\r\nA: " + std::string(20000, 'x')).error() == 431);
    check("HTTP: две длины: 400", parse("POST / HTTP/1.1\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\n").error() == 400);

    http::WorkQueue<int> queue(1000);
    std::atomic<int> sum{0};
    std::vector<std::thread> crew;
    for (int i = 0; i < 4; ++i) crew.emplace_back([&] { while (auto n = queue.pop()) sum += *n; });
    for (int i = 1; i <= 500; ++i) queue.push(i);
    queue.close();
    for (auto& t : crew) t.join();
    check("Очередь: 4 потока забрали все 500 задач", sum == 125250 && !queue.push(1));

    check("Ник: казахские и русские буквы", goodNick("Әлия_07") && goodNick("Рыбак") && foldCase("ӘЛИЯ Ёж ҚҰС") == "әлия ёж құс");
    check("Ник: короткий, с пробелом, только цифры", !goodNick("ab") && !goodNick("a b c") && !goodNick("12345") && !goodNick("a7771234567"));
    check("Дата: високосный год и ошибки", goodDate("2028-02-29") && !goodDate("2027-02-29") && !goodDate("2026-13-01") && !goodDate("завтра"));
    check("Номера карт и телефонов замечены", hidesNumber("карта 1234 5678 9012 3456") && hidesNumber("+7 (777) 123-45-67") && !hidesNumber("позвонить 102 до 2027-01-15"));

    Limiter limiter(2, 1000);
    const bool two = limiter.allow("a", 0) && limiter.allow("a", 1) && !limiter.allow("a", 2);
    check("Ограничитель: третья попытка и новое окно", two && limiter.allow("b", 2) && limiter.allow("a", 1001));

    const std::string today = "2026-12-24";
    const std::vector<Task> none, tasks{{1, "Сменить пароль почты", "2026-12-23", false}, {2, "Позвонить в банк", "2026-12-24", false},
        {3, "Новый ПАРОЛЬ для игр", "", false}, {4, "Проверить телефон", "2026-12-20", true}, {5, "Поговорить с бабушкой", "2027-01-05", false}};
    const auto ids = [](const std::vector<Task>& list) { std::string s; for (const auto& t : list) s += std::to_string(t.id); return s; };
    check("Дела: отбор по условию", ids(selectTasks(tasks, Show::All, today)) == "12345" && ids(selectTasks(tasks, Show::Open, today)) == "1235" && ids(selectTasks(tasks, Show::Done, today)) == "4");
    check("Дела: просрочено вчерашнее, но не сегодняшнее и не выполненное", ids(selectTasks(tasks, Show::Late, today)) == "1");
    check("Дела: поиск части слова без учёта регистра", ids(findTasks(tasks, "парол")) == "13" && ids(findTasks(tasks, "БАНК")) == "2" && ids(findTasks(tasks, "")) == "12345");
    check("Дела: поиск без совпадений", findTasks(tasks, "самолёт").empty());
    const auto c = countTasks(tasks, today);
    check("Дела: подсчёт", c.total == 5 && c.open == 4 && c.late == 1 && c.done == 1);
    const auto nearest = nearestTask(tasks, today);
    check("Дела: ближайший срок", nearest && nearest->id == 2 && nearestTask(tasks, "2026-12-25")->id == 5 && !nearestTask(tasks, "2027-01-06"));
    check("Дела: пустой список", selectTasks(none, Show::Open, today).empty() && findTasks(none, "а").empty() && countTasks(none, today).total == 0 && !nearestTask(none, today));

    std::vector<RatingRow> rows{{"а", 300, 0}, {"б", 300, 0}, {"в", 200, 0}};
    rank(rows);
    check("Рейтинг: места 1, 1, 3", rows[0].place == 1 && rows[1].place == 1 && rows[2].place == 3);
}

// ---------- игры ----------
void games() {
    bool different = true, reserved = true;
    int count = 0;
    for (const auto& shop : texts::shops())
        for (const auto& f : fakeAddresses(shop.name)) {
            ++count;
            different = different && f.address != shop.name + ".example" && !f.why.empty();
            const auto dot = f.address.rfind('.');
            reserved = reserved && (f.address.substr(dot) == ".example" || f.address.substr(dot) == ".test");
        }
    check("Подделки отличаются от настоящих адресов (" + std::to_string(count) + ")", different && count >= 48);
    check("Адреса только в учебных зонах .example и .test", reserved);

    bool views = true, range = true;
    std::set<std::string> kinds;
    for (unsigned seed = 0; seed < 400; ++seed) {
        Rng rng(seed);
        for (const auto& g : allGames()) {
            const auto round = g->start(rng);
            kinds.insert(g->id());
            const std::string shown = round->view().dump();
            views = views && shown.find("\"why\"") == std::string::npos && shown.find("\"points\"") == std::string::npos && !round->finished();
        }
        auto r = findGame("address")->start(rng);
        Value::Array all(8, Value(true));
        const Value review = r->answer(Value::Object{{"fake", all}}, 1);
        range = range && r->finished() && r->score() >= 37 && r->score() <= 62;
    }
    check("400 раундов: ответы не видны заранее", views && kinds.size() == 4);
    check("Адреса: «всё подделка» не даёт 100", range);

    Rng rng(7);
    auto hook = findGame("hook")->start(rng);
    Value::Array marks;
    const Value hookView = hook->view();
    for (const auto& shown : hookView["letters"].items())
        for (const auto& l : texts::letters()) {
            if (l.from != shown["from"].text()) continue;
            Value::Array one;
            for (std::size_t i = 0; i < l.parts.size(); ++i) if (!l.parts[i].why.empty()) one.push_back(static_cast<int>(i));
            marks.push_back(one);
        }
    hook->answer(Value::Object{{"marks", marks}}, 5);
    check("Крючок: все признаки: 100", hook->score() == 100);
    auto greedy = findGame("hook")->start(rng);
    Value::Array everything(3, Value(Value::Array{0, 1, 2, 3, 4, 5}));
    greedy->answer(Value::Object{{"marks", everything}}, 5);
    check("Крючок: отметить всё подряд невыгодно", greedy->score() < 40);

    auto talkBy = [](int want) {
        Rng r(3);
        auto t = findGame("talk")->start(r);
        const Value first = t->view();
        Value line = first["line"];
        while (!t->finished()) {
            int choice = 0;
            for (int i = 0; i < 3; ++i)
                for (const auto& talk : texts::talks()) for (const auto& s : talk.steps) for (const auto& rep : s.replies)
                    if (s.says == line["says"].text() && rep.text == line["replies"].items()[static_cast<std::size_t>(i)].text() && rep.points == want) choice = i;
            const Value got = t->answer(Value::Object{{"step", line["step"]}, {"reply", choice}}, 1);
            line = got["line"];
        }
        return t->score();
    };
    check("Разговор: лучшие 100, средние 50, худшие 0", talkBy(20) == 100 && talkBy(10) == 50 && talkBy(0) == 0);
    auto talk = findGame("talk")->start(rng);
    talk->answer(J(R"({"step":0,"reply":0})"), 1);
    check("Разговор: повтор шага не принят", throws<BadAnswer>([&] { talk->answer(J(R"({"step":0,"reply":0})"), 1); }));

    const auto knot = [](double seconds, int weak) {
        Rng r(11);
        auto k = findGame("knot")->start(r);
        const Value view = k->view();
        Value::Array pick;
        int needWeak = weak, needStrong = 5 - weak;
        const auto& words = view["words"].items();
        for (std::size_t i = 0; i < words.size(); ++i) {
            const auto& s = texts::strongWords();
            int& need = std::find(s.begin(), s.end(), words[i].text()) != s.end() ? needStrong : needWeak;
            if (need > 0) { --need; pick.push_back(static_cast<int>(i)); }
        }
        k->answer(Value::Object{{"words", pick}}, seconds);
        return k->score();
    };
    check("Узел: быстро 100, 40 секунд 90, минута 80", knot(15, 0) == 100 && knot(40, 0) == 90 && knot(60, 0) == 80);
    check("Узел: одно слабое слово 64, опоздание 0", knot(10, 1) == 64 && knot(64, 0) == 0);
    auto k = findGame("knot")->start(rng);
    check("Узел: одно слово пять раз не принято", throws<BadAnswer>([&] { k->answer(J(R"({"words":[1,1,1,1,1]})"), 1); }));

    RoundBook book;
    const auto key = book.open("knot", findGame("knot")->start(rng), 0);
    const bool wrongGame = !book.answer(key, "talk", Value(), 1);
    book.answer(key, "knot", J(R"({"words":[0,1,2,3,4]})"), 1000);
    check("Раунд засчитан один раз", wrongGame && !book.answer(key, "knot", J(R"({"words":[0,1,2,3,4]})"), 1000));
    const auto old = book.open("hook", findGame("hook")->start(rng), 0);
    check("Раунд старше 30 минут закрыт", !book.answer(old, "hook", Value(), 31 * 60 * 1000));
}

// ---------- хранилище: одни и те же проверки для памяти и PostgreSQL ----------
void storage(Store& s, const std::string& label) {
    const std::string mark = hash::randomHex(4);
    const auto a = s.addAccount("Тест-А", "a" + mark, "соль", "хеш"), b = s.addAccount("Тест-Б", "b" + mark, "соль", "хеш");
    check(label + ": повторный ник не создаётся", a && b && !s.addAccount("x", "a" + mark, "", ""));
    const auto found = s.findAccount("a" + mark);
    check(label + ": аккаунт найден целиком", found && found->id == *a && found->nick == "Тест-А" && found->salt == "соль" && found->hash == "хеш");
    s.addSession("t" + mark, *a, 1000, 0);
    check(label + ": вход действует до срока", s.sessionAccount("t" + mark, 999) && !s.sessionAccount("t" + mark, 1000));

    const auto t1 = s.addTask(*a, "Без срока", "", 3), t2 = s.addTask(*a, "Позже", "2027-02-01", 3), t3 = s.addTask(*a, "'); DROP TABLE tasks;--", "2027-01-01", 3);
    check(label + ": предел числа дел", t1 && t2 && t3 && !s.addTask(*a, "Лишнее", "", 3));
    auto list = s.tasks(*a);
    check(label + ": порядок по срокам, текст цел", list.size() == 3 && list[0].id == t3->id && list[0].title == t3->title && list[2].id == t1->id);
    check(label + ": чужое дело не изменить и не удалить", !s.updateTask(*b, t1->id, {std::nullopt, std::nullopt, true}) && !s.removeTask(*b, t1->id) && s.tasks(*b).empty());
    s.updateTask(*a, t3->id, {std::nullopt, std::nullopt, true});
    list = s.tasks(*a);
    check(label + ": выполненное внизу, поля целы", list[2].id == t3->id && list[2].done && list[2].due == "2027-01-01");
    s.updateTask(*a, t2->id, {std::nullopt, std::string(), std::nullopt});
    check(label + ": срок можно убрать", s.tasks(*a)[1].due.empty() && s.removeTask(*a, t2->id) && s.tasks(*a).size() == 2);

    s.keepScore(*a, "hook", 70);
    check(label + ": хранится лучший результат", s.keepScore(*a, "hook", 40) == 70 && s.keepScore(*a, "hook", 90) == 90);
    s.keepScore(*a, "talk", 60);
    s.keepScore(*b, "talk", 100);
    const auto rows = s.rating(1000);
    const auto place = [&](const std::string& nick) { return std::find_if(rows.begin(), rows.end(), [&](const auto& r) { return r.nick == nick; }); };
    check(label + ": рейтинг по сумме", place("Тест-А") < place("Тест-Б") && place("Тест-А") != rows.end() && place("Тест-А")->total == 150);
    s.addSession("u" + mark, *a, 1000, 0);
    s.removeAccount(*a);
    s.removeAccount(*b);
    check(label + ": вместе с аккаунтом удалены все данные", !s.findAccount("a" + mark) && !s.sessionAccount("u" + mark, 1) && s.tasks(*a).empty() && s.scores(*a).empty());
}

// ---------- сайт целиком, без сети ----------
struct Client {
    App& app;
    std::string cookie = "", ip = "10.0.0.1";
    http::Response last = {};
    int call(const std::string& method, const std::string& path, const std::string& body = "{}", const std::string& type = "application/json") {
        http::Request r;
        r.method = method; r.path = path; r.body = body;
        r.headers = {{"content-type", type}, {"cookie", cookie}, {"x-forwarded-for", ip}, {"x-forwarded-proto", "https"}};
        last = *app.handle(r);
        for (const auto& [k, v] : last.headers) if (k == "Set-Cookie") cookie = v.substr(0, v.find(';'));
        return last.status;
    }
    Value data() const { return json::parse(last.body); }
};

void api() {
    const auto store = memoryStore();
    std::int64_t now = 1'000'000;
    App app(*store, {[&] { return now; }, 5, 16});
    Client one{app}, two{app};

    check("Регистрация: 201", one.call("POST", "/api/register", R"({"nick":"Рыбак","password":"тихая-гавань"})") == 201);
    bool safe = false;
    for (const auto& [k, v] : one.last.headers) if (k == "Set-Cookie") safe = v.find("HttpOnly") != std::string::npos && v.find("Secure") != std::string::npos && v.find("SameSite=Lax") != std::string::npos;
    check("Cookie закрыта от скриптов", safe);
    const auto saved = store->findAccount("рыбак");
    check("Пароль хранится только хешем", saved && saved->hash.size() == 64 && saved->hash.find("тихая") == std::string::npos && one.last.body.find("тихая") == std::string::npos);
    check("Ник занят при другом регистре: 409", two.call("POST", "/api/register", R"({"nick":"РЫБАК","password":"другой-пароль"})") == 409);
    check("Короткий пароль и плохой ник: 400", two.call("POST", "/api/register", R"({"nick":"Гость","password":"123"})") == 400 && two.call("POST", "/api/register", R"({"nick":"87771234567","password":"12345678"})") == 400);
    check("Форма с чужого сайта: 415", two.call("POST", "/api/login", "nick=a", "text/plain") == 415);
    check("Сломанный JSON: 400", two.call("POST", "/api/login", "{") == 400);
    check("Неверный пароль: 401", two.call("POST", "/api/login", R"({"nick":"Рыбак","password":"не тот"})") == 401);
    check("Дела без входа: 401", two.call("GET", "/api/tasks") == 401);
    two.call("POST", "/api/register", R"({"nick":"Сосед","password":"другой-пароль"})");

    check("Дело добавлено: 201", one.call("POST", "/api/tasks", R"({"title":"Сменить пароль почты","due":"2027-01-10"})") == 201);
    const std::string task = "/api/tasks/" + std::to_string(one.data()["id"].integer(1, 1000, 0));
    check("Чужое дело не найдено: 404", two.call("PATCH", task, R"({"done":true})") == 404 && two.call("DELETE", task) == 404);
    check("Дело отмечено", one.call("PATCH", task, R"({"done":true})") == 200 && one.call("GET", "/api/tasks") == 200 && *one.data()["tasks"].items()[0]["done"].as<bool>());
    one.call("POST", "/api/tasks", R"({"title":"Позвонить бабушке","due":"2027-01-12"})");
    check("Список: поиск, счётчики и срок от сервера", one.call("POST", "/api/tasks/list", R"({"text":"ПАРОЛЬ","show":"done","today":"2027-01-11"})") == 200 && one.data()["tasks"].items().size() == 1 &&
        one.data()["counts"]["all"].integer(0, 50, -1) == 2 && one.data()["counts"]["late"].integer(0, 50, -1) == 0 && one.data()["nearest"]["due"].text() == "2027-01-12");
    check("Список: чужих дел не видно, без входа 401", two.call("POST", "/api/tasks/list", R"({"today":"2027-01-11"})") == 200 && two.data()["tasks"].items().empty() && two.data()["nearest"].isNull() && Client{app}.call("POST", "/api/tasks/list", R"({"today":"2027-01-11"})") == 401);
    check("Список: неверный отбор и дата: 400", one.call("POST", "/api/tasks/list", R"({"show":"x","today":"2027-01-11"})") == 400 && one.call("POST", "/api/tasks/list", R"({"today":"2027-02-30"})") == 400);
    check("Номер карты в деле: 400", one.call("POST", "/api/tasks", R"({"title":"карта 1234 5678 9012 3456"})") == 400);
    check("Неверная дата: 400", one.call("POST", "/api/tasks", R"({"title":"дело","due":"2026-02-30"})") == 400);

    one.call("POST", "/api/games/knot/start");
    const std::string round = one.data()["round"].text();
    int expected = 0;
    for (std::size_t i = 0; i < 5; ++i) {
        const auto& strong = texts::strongWords();
        expected += std::count(strong.begin(), strong.end(), one.data()["task"]["words"].items()[i].text()) ? 16 : 0;
    }
    if (expected == 80) expected = 100;
    now += 5000;
    check("Очки от браузера не принимаются", one.call("POST", "/api/games/knot/answer", R"({"round":")" + round + R"(","words":[0,1,2,3,4],"score":100})") == 200 && one.data()["score"].integer(0, 100, -1) == expected && *one.data()["saved"].as<bool>());
    const int got = one.data()["score"].integer(0, 100, -1);
    one.call("GET", "/api/me");
    check("Счёт в профиле посчитал сервер", one.data()["total"].integer(0, 400, -1) == got);
    check("Повтор раунда: 404", one.call("POST", "/api/games/knot/answer", R"({"round":")" + round + R"(","words":[0,1,2,3,4]})") == 404);
    Client guest{app};
    guest.call("POST", "/api/games/address/start");
    guest.call("POST", "/api/games/address/answer", R"({"round":")" + guest.data()["round"].text() + R"(","fake":[true,true,true,true,true,true,true,true]})");
    check("Гость играет, но в рейтинг не попадает", guest.last.status == 200 && !*guest.data()["saved"].as<bool>());
    check("Неизвестная игра и адрес: 404, метод: 405", guest.call("POST", "/api/games/none/start") == 404 && guest.call("GET", "/api/none") == 404 && guest.call("PUT", "/api/login") == 405);

    Client thief{app, "", "10.0.0.9"};
    for (int i = 0; i < 8; ++i) thief.call("POST", "/api/login", R"({"nick":"Сосед","password":"подбор"})");
    check("Подбор пароля остановлен: 429", thief.call("POST", "/api/login", R"({"nick":"Сосед","password":"другой-пароль"})") == 429);
    now += 10 * 60 * 1000;
    check("Через 10 минут вход снова открыт", thief.call("POST", "/api/login", R"({"nick":"Сосед","password":"другой-пароль"})") == 200);

    const std::string stolen = one.cookie;
    one.call("POST", "/api/logout");
    one.cookie = stolen;
    check("После выхода старый ключ не работает", one.call("GET", "/api/tasks") == 401);
    one.call("POST", "/api/login", R"({"nick":"рыбак","password":"тихая-гавань"})");
    check("Удаление: нужен верный пароль", one.call("DELETE", "/api/me", R"({"password":"нет"})") == 403 && one.call("DELETE", "/api/me", R"({"password":"тихая-гавань"})") == 200 && !store->findAccount("рыбак"));
}

}  // namespace

int main(int argc, char** argv) {
    const std::string part = argc > 1 ? argv[1] : "all";
    try {
        if (part == "unit" || part == "all") unit();
        if (part == "games" || part == "all") games();
        if (part == "store" || part == "all") {
            const auto memory = memoryStore();
            storage(*memory, "Память");
            if (const char* url = std::getenv("TEST_DATABASE_URL"); url && *url) {
                const auto pg = postgresStore(url);
                storage(*pg, "PostgreSQL");
            }
        }
        if (part == "api" || part == "all") api();
    } catch (const std::exception& e) {
        check(std::string("неожиданная ошибка: ") + e.what(), false);
    }
    std::cout << "Пройдено: " << passed << ", ошибок: " << failed << "\n";
    return failed ? 1 : 0;
}
