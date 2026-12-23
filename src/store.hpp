#pragma once
// Хранилище: один интерфейс, две реализации (память и PostgreSQL).
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace nk {

using Id = std::int64_t;

struct Account { Id id = 0; std::string nick, salt, hash; };
struct Task { Id id = 0; std::string title, due; bool done = false; };
struct TaskPatch { std::optional<std::string> title, due; std::optional<bool> done; };
struct RatingRow { std::string nick; int total = 0; int place = 0; };

class Store {
public:
    virtual ~Store() = default;

    virtual std::optional<Id> addAccount(const std::string& nick, const std::string& key,
                                         const std::string& salt, const std::string& hash) = 0;
    virtual std::optional<Account> findAccount(const std::string& key) = 0;
    virtual void removeAccount(Id account) = 0;

    virtual void addSession(const std::string& tokenHash, Id account, std::int64_t expires, std::int64_t now) = 0;
    virtual std::optional<Account> sessionAccount(const std::string& tokenHash, std::int64_t now) = 0;
    virtual void removeSession(const std::string& tokenHash) = 0;

    virtual std::vector<Task> tasks(Id account) = 0;
    virtual std::optional<Task> addTask(Id account, const std::string& title, const std::string& due, int limit) = 0;
    virtual bool updateTask(Id account, Id task, const TaskPatch& patch) = 0;
    virtual bool removeTask(Id account, Id task) = 0;

    virtual int keepScore(Id account, const std::string& game, int score) = 0;  // вернёт лучший результат
    virtual std::map<std::string, int> scores(Id account) = 0;
    virtual std::vector<RatingRow> rating(int limit) = 0;  // по убыванию суммы, места ставит rank()
};

// Равные суммы делят место, следующее место пропускается: 1, 1, 3.
void rank(std::vector<RatingRow>& rows);

std::unique_ptr<Store> memoryStore();
std::unique_ptr<Store> postgresStore(const std::string& url);  // бросит ошибку, если собрано без PostgreSQL

}  // namespace nk
