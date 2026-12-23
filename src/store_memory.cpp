// Хранилище в памяти: для проверок и запуска на своём компьютере.
#include "store.hpp"

#include <algorithm>
#include <mutex>

namespace nk {
namespace {

class MemoryStore final : public Store {
    struct Session { Id account; std::int64_t expires; };
    struct Row { Account account; std::string key; std::vector<Task> tasks; std::map<std::string, int> scores; };
    std::mutex m_;
    std::map<Id, Row> rows_;
    std::map<std::string, Session> sessions_;
    Id nextAccount_ = 1, nextTask_ = 1;

    static void sortTasks(std::vector<Task>& t) {
        std::stable_sort(t.begin(), t.end(), [](const Task& a, const Task& b) {
            if (a.done != b.done) return !a.done;
            if (a.due.empty() != b.due.empty()) return !a.due.empty();
            if (a.due != b.due) return a.due < b.due;
            return a.id < b.id;
        });
    }

public:
    std::optional<Id> addAccount(const std::string& nick, const std::string& key, const std::string& salt, const std::string& hash) override {
        std::lock_guard lock(m_);
        for (const auto& [id, row] : rows_) if (row.key == key) return std::nullopt;
        const Id id = nextAccount_++;
        rows_[id] = Row{{id, nick, salt, hash}, key, {}, {}};
        return id;
    }
    std::optional<Account> findAccount(const std::string& key) override {
        std::lock_guard lock(m_);
        for (const auto& [id, row] : rows_) if (row.key == key) return row.account;
        return std::nullopt;
    }
    void removeAccount(Id account) override {
        std::lock_guard lock(m_);
        rows_.erase(account);
        for (auto it = sessions_.begin(); it != sessions_.end();) it = it->second.account == account ? sessions_.erase(it) : std::next(it);
    }
    void addSession(const std::string& token, Id account, std::int64_t expires, std::int64_t now) override {
        std::lock_guard lock(m_);
        for (auto it = sessions_.begin(); it != sessions_.end();) it = it->second.expires <= now ? sessions_.erase(it) : std::next(it);
        sessions_[token] = {account, expires};
    }
    std::optional<Account> sessionAccount(const std::string& token, std::int64_t now) override {
        std::lock_guard lock(m_);
        const auto s = sessions_.find(token);
        if (s == sessions_.end() || s->second.expires <= now) return std::nullopt;
        const auto row = rows_.find(s->second.account);
        if (row == rows_.end()) return std::nullopt;
        return row->second.account;
    }
    void removeSession(const std::string& token) override {
        std::lock_guard lock(m_);
        sessions_.erase(token);
    }
    std::vector<Task> tasks(Id account) override {
        std::lock_guard lock(m_);
        const auto it = rows_.find(account);
        if (it == rows_.end()) return {};
        auto list = it->second.tasks;
        sortTasks(list);
        return list;
    }
    std::optional<Task> addTask(Id account, const std::string& title, const std::string& due, int limit) override {
        std::lock_guard lock(m_);
        auto& list = rows_.at(account).tasks;
        if (static_cast<int>(list.size()) >= limit) return std::nullopt;
        list.push_back({nextTask_++, title, due, false});
        return list.back();
    }
    bool updateTask(Id account, Id task, const TaskPatch& p) override {
        std::lock_guard lock(m_);
        const auto row = rows_.find(account);
        if (row == rows_.end()) return false;
        for (auto& t : row->second.tasks) {
            if (t.id != task) continue;
            t.title = p.title.value_or(t.title);
            t.due = p.due.value_or(t.due);
            t.done = p.done.value_or(t.done);
            return true;
        }
        return false;
    }
    bool removeTask(Id account, Id task) override {
        std::lock_guard lock(m_);
        const auto row = rows_.find(account);
        if (row == rows_.end()) return false;
        auto& list = row->second.tasks;
        const auto it = std::find_if(list.begin(), list.end(), [&](const Task& t) { return t.id == task; });
        if (it == list.end()) return false;
        list.erase(it);
        return true;
    }
    int keepScore(Id account, const std::string& game, int score) override {
        std::lock_guard lock(m_);
        auto& best = rows_.at(account).scores[game];
        return best = std::max(best, score);
    }
    std::map<std::string, int> scores(Id account) override {
        std::lock_guard lock(m_);
        const auto it = rows_.find(account);
        return it == rows_.end() ? std::map<std::string, int>{} : it->second.scores;
    }
    std::vector<RatingRow> rating(int limit) override {
        std::vector<RatingRow> out;
        {
            std::lock_guard lock(m_);
            for (const auto& [id, row] : rows_) {
                int sum = 0;
                for (const auto& [game, best] : row.scores) sum += best;
                if (sum > 0) out.push_back({row.account.nick, sum, 0});
            }
        }
        std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.total != b.total ? a.total > b.total : a.nick < b.nick; });
        if (static_cast<int>(out.size()) > limit) out.resize(static_cast<std::size_t>(limit));
        rank(out);
        return out;
    }
};

}  // namespace

void rank(std::vector<RatingRow>& rows) {
    for (std::size_t i = 0; i < rows.size(); ++i)
        rows[i].place = i && rows[i].total == rows[i - 1].total ? rows[i - 1].place : static_cast<int>(i) + 1;
}

std::unique_ptr<Store> memoryStore() { return std::make_unique<MemoryStore>(); }

}  // namespace nk
