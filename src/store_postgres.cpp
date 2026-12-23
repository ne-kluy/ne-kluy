// Хранилище в PostgreSQL. Все значения передаются отдельно от текста запроса.
#include "store.hpp"

#include <stdexcept>

#ifndef NK_POSTGRES
namespace nk {
std::unique_ptr<Store> postgresStore(const std::string&) { throw std::runtime_error("программа собрана без PostgreSQL"); }
}  // namespace nk
#else

#include <libpq-fe.h>

#include <chrono>
#include <condition_variable>
#include <initializer_list>
#include <mutex>

namespace nk {
namespace {

using Clock = std::chrono::steady_clock;
struct FreeConn { void operator()(PGconn* c) const { PQfinish(c); } };
struct FreeResult { void operator()(PGresult* r) const { PQclear(r); } };
using Conn = std::unique_ptr<PGconn, FreeConn>;

class Rows {
public:
    explicit Rows(PGresult* r) : r_(r) {}
    int size() const { return PQntuples(r_.get()); }
    int affected() const { return std::stoi("0" + std::string(PQcmdTuples(r_.get()))); }
    std::string text(int row, int col) const { return PQgetvalue(r_.get(), row, col); }
    std::int64_t number(int row, int col) const { return std::stoll(text(row, col)); }
    bool flag(int row, int col) const { return text(row, col) == "t"; }
    explicit operator bool() const { return size() > 0; }

private:
    std::unique_ptr<PGresult, FreeResult> r_;
};

// Несколько готовых соединений: поток берёт свободное и возвращает его.
class Pool {
    struct Slot { Conn conn; Clock::time_point used; };
    std::string url_;
    std::mutex m_;
    std::condition_variable free_;
    std::vector<Slot> slots_;

    static bool alive(PGconn* c) {
        if (PQstatus(c) != CONNECTION_OK) return false;
        const std::unique_ptr<PGresult, FreeResult> r(PQexec(c, "SELECT 1"));
        return PQresultStatus(r.get()) == PGRES_TUPLES_OK;
    }
    void give(Slot slot) {
        { std::lock_guard lock(m_); slots_.push_back(std::move(slot)); }
        free_.notify_one();
    }

public:
    Pool(std::string url, int size) : url_(std::move(url)) {
        for (int i = 0; i < size; ++i) slots_.push_back({});
    }
    class Lease {
    public:
        Lease(Pool& p, Slot s) : pool_(p), slot_(std::move(s)) {}
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        ~Lease() { slot_.used = Clock::now(); pool_.give(std::move(slot_)); }
        PGconn* get() const { return slot_.conn.get(); }
        // Соединение проверяется, если долго простаивало: база могла уснуть.
        void wake() {
            auto& c = slot_.conn;
            if (c && PQstatus(c.get()) == CONNECTION_OK && Clock::now() - slot_.used < std::chrono::seconds(20)) return;
            if (c && alive(c.get())) return;
            c.reset(PQconnectdb(pool_.url_.c_str()));
            if (PQstatus(c.get()) != CONNECTION_OK) throw std::runtime_error("нет связи с базой данных");
        }

    private:
        Pool& pool_;
        Slot slot_;
    };
    Slot take() {
        std::unique_lock lock(m_);
        free_.wait(lock, [this] { return !slots_.empty(); });
        Slot s = std::move(slots_.back());
        slots_.pop_back();
        return s;
    }
};

const char* const kTables[] = {
    "CREATE TABLE IF NOT EXISTS accounts (id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY, nick TEXT NOT NULL,"
    " nick_key TEXT NOT NULL UNIQUE, salt TEXT NOT NULL, hash TEXT NOT NULL, created TIMESTAMPTZ NOT NULL DEFAULT now())",
    "CREATE TABLE IF NOT EXISTS sessions (token_hash TEXT PRIMARY KEY,"
    " account_id BIGINT NOT NULL REFERENCES accounts ON DELETE CASCADE, expires BIGINT NOT NULL)",
    "CREATE TABLE IF NOT EXISTS tasks (id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,"
    " account_id BIGINT NOT NULL REFERENCES accounts ON DELETE CASCADE, title TEXT NOT NULL,"
    " due TEXT NOT NULL DEFAULT '', done BOOLEAN NOT NULL DEFAULT FALSE)",
    "CREATE TABLE IF NOT EXISTS scores (account_id BIGINT NOT NULL REFERENCES accounts ON DELETE CASCADE,"
    " game TEXT NOT NULL, best INTEGER NOT NULL CHECK (best BETWEEN 0 AND 100), PRIMARY KEY (account_id, game))",
    "CREATE INDEX IF NOT EXISTS tasks_account ON tasks (account_id)"};

class PostgresStore final : public Store {
    Pool pool_;

    Rows run(const char* sql, std::initializer_list<std::optional<std::string>> args = {}) {
        Pool::Lease lease(pool_, pool_.take());
        lease.wake();
        std::vector<const char*> raw;
        for (const auto& a : args) raw.push_back(a ? a->c_str() : nullptr);
        PGresult* r = PQexecParams(lease.get(), sql, static_cast<int>(raw.size()), nullptr, raw.data(), nullptr, nullptr, 0);
        Rows rows(r);
        const auto status = PQresultStatus(r);
        if (status != PGRES_TUPLES_OK && status != PGRES_COMMAND_OK) throw std::runtime_error(std::string("запрос к базе: ") + PQerrorMessage(lease.get()));
        return rows;
    }
    static std::string s(std::int64_t n) { return std::to_string(n); }

public:
    explicit PostgresStore(const std::string& url) : pool_(url, 3) {
        for (const char* sql : kTables) run(sql);
    }
    std::optional<Id> addAccount(const std::string& nick, const std::string& key, const std::string& salt, const std::string& hash) override {
        const auto r = run("INSERT INTO accounts (nick, nick_key, salt, hash) VALUES ($1,$2,$3,$4) ON CONFLICT (nick_key) DO NOTHING RETURNING id", {nick, key, salt, hash});
        if (!r) return std::nullopt;
        return r.number(0, 0);
    }
    std::optional<Account> findAccount(const std::string& key) override {
        const auto r = run("SELECT id, nick, salt, hash FROM accounts WHERE nick_key=$1", {key});
        if (!r) return std::nullopt;
        return Account{r.number(0, 0), r.text(0, 1), r.text(0, 2), r.text(0, 3)};
    }
    void removeAccount(Id a) override { run("DELETE FROM accounts WHERE id=$1::bigint", {s(a)}); }
    void addSession(const std::string& token, Id a, std::int64_t expires, std::int64_t now) override {
        run("DELETE FROM sessions WHERE expires <= $1::bigint", {s(now)});
        run("INSERT INTO sessions (token_hash, account_id, expires) VALUES ($1,$2::bigint,$3::bigint)", {token, s(a), s(expires)});
    }
    std::optional<Account> sessionAccount(const std::string& token, std::int64_t now) override {
        const auto r = run("SELECT a.id, a.nick, a.salt, a.hash FROM sessions s JOIN accounts a ON a.id=s.account_id WHERE s.token_hash=$1 AND s.expires>$2::bigint", {token, s(now)});
        if (!r) return std::nullopt;
        return Account{r.number(0, 0), r.text(0, 1), r.text(0, 2), r.text(0, 3)};
    }
    void removeSession(const std::string& token) override { run("DELETE FROM sessions WHERE token_hash=$1", {token}); }
    std::vector<Task> tasks(Id a) override {
        const auto r = run("SELECT id, title, due, done FROM tasks WHERE account_id=$1::bigint ORDER BY done, (due=''), due, id", {s(a)});
        std::vector<Task> out;
        for (int i = 0; i < r.size(); ++i) out.push_back({r.number(i, 0), r.text(i, 1), r.text(i, 2), r.flag(i, 3)});
        return out;
    }
    std::optional<Task> addTask(Id a, const std::string& title, const std::string& due, int limit) override {
        const auto r = run("INSERT INTO tasks (account_id, title, due) SELECT $1::bigint, $2::text, $3::text"
                           " WHERE (SELECT count(*) FROM tasks WHERE account_id=$1::bigint) < $4::bigint RETURNING id", {s(a), title, due, s(limit)});
        if (!r) return std::nullopt;
        return Task{r.number(0, 0), title, due, false};
    }
    bool updateTask(Id a, Id t, const TaskPatch& p) override {
        std::optional<std::string> done;
        if (p.done) done = *p.done ? "true" : "false";
        return run("UPDATE tasks SET title=COALESCE($3::text,title), due=COALESCE($4::text,due), done=COALESCE($5::boolean,done)"
                   " WHERE account_id=$1::bigint AND id=$2::bigint", {s(a), s(t), p.title, p.due, done}).affected() > 0;
    }
    bool removeTask(Id a, Id t) override {
        return run("DELETE FROM tasks WHERE account_id=$1::bigint AND id=$2::bigint", {s(a), s(t)}).affected() > 0;
    }
    int keepScore(Id a, const std::string& game, int score) override {
        return static_cast<int>(run("INSERT INTO scores (account_id, game, best) VALUES ($1::bigint,$2,$3::integer)"
                                    " ON CONFLICT (account_id, game) DO UPDATE SET best=GREATEST(scores.best, EXCLUDED.best) RETURNING best", {s(a), game, s(score)}).number(0, 0));
    }
    std::map<std::string, int> scores(Id a) override {
        const auto r = run("SELECT game, best FROM scores WHERE account_id=$1::bigint", {s(a)});
        std::map<std::string, int> out;
        for (int i = 0; i < r.size(); ++i) out[r.text(i, 0)] = static_cast<int>(r.number(i, 1));
        return out;
    }
    std::vector<RatingRow> rating(int limit) override {
        const auto r = run("SELECT a.nick, sum(s.best) AS total FROM scores s JOIN accounts a ON a.id=s.account_id"
                           " GROUP BY a.id, a.nick HAVING sum(s.best)>0 ORDER BY total DESC, a.nick COLLATE \"C\" LIMIT $1::bigint", {s(limit)});
        std::vector<RatingRow> out;
        for (int i = 0; i < r.size(); ++i) out.push_back({r.text(i, 0), static_cast<int>(r.number(i, 1)), 0});
        rank(out);
        return out;
    }
};

}  // namespace

std::unique_ptr<Store> postgresStore(const std::string& url) { return std::make_unique<PostgresStore>(url); }

}  // namespace nk
#endif
