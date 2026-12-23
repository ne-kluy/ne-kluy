#pragma once
// HTTP: разбор запроса, маршруты и сервер с рабочими потоками.
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace nk::http {

struct Request {
    std::string method, path, body;
    std::map<std::string, std::string> headers;  // имена строчными буквами
    std::map<std::string, std::string> params;   // части пути вида :id
    std::string header(const std::string& name) const;
    std::string cookie(const std::string& name) const;
};

struct Response {
    int status = 200;
    std::string type = "application/json; charset=utf-8";
    std::string body;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string wire(bool withBody) const;
};

// Собирает запрос из кусков, которые приходят из сети.
class RequestParser {
public:
    enum class State { Head, Body, Ready, Failed };
    static constexpr std::size_t kHeadLimit = 16 * 1024, kBodyLimit = 32 * 1024;

    State feed(const char* data, std::size_t size);
    State state() const { return state_; }
    int error() const { return error_; }
    Request& request() { return request_; }

private:
    State fail(int code) { error_ = code; return state_ = State::Failed; }
    State readHead(std::size_t end);
    std::string buffer_;
    std::size_t bodySize_ = 0;
    State state_ = State::Head;
    int error_ = 0;
    Request request_;
};

using Handler = std::function<Response(const Request&)>;

class Router {
public:
    void on(std::string method, const std::string& pattern, Handler handler);
    // Пусто, если такого пути нет вообще.
    std::optional<Response> dispatch(Request& request) const;

private:
    struct Route { std::string method; std::vector<std::string> parts; Handler handler; };
    std::vector<Route> routes_;
};

// Очередь, на которой потоки спят, пока нет работы.
template <class T> class WorkQueue {
public:
    explicit WorkQueue(std::size_t limit) : limit_(limit) {}
    bool push(T item) {
        {
            std::lock_guard lock(m_);
            if (closed_ || items_.size() >= limit_) return false;
            items_.push_back(std::move(item));
        }
        ready_.notify_one();
        return true;
    }
    std::optional<T> pop() {
        std::unique_lock lock(m_);
        ready_.wait(lock, [this] { return closed_ || !items_.empty(); });
        if (items_.empty()) return std::nullopt;
        std::optional<T> item(std::move(items_.front()));
        items_.pop_front();
        return item;
    }
    void close() {
        { std::lock_guard lock(m_); closed_ = true; }
        ready_.notify_all();
    }

private:
    std::mutex m_;
    std::condition_variable ready_;
    std::deque<T> items_;
    std::size_t limit_;
    bool closed_ = false;
};

// Работает, пока stop не станет true.
void serve(int port, unsigned workers, const Handler& handler, const std::atomic<bool>& stop);

}  // namespace nk::http
