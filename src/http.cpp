#include "http.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <csignal>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace nk::http {
namespace {

#ifdef _WIN32
using Handle = SOCKET;
constexpr Handle kNoSocket = INVALID_SOCKET;
void closeHandle(Handle h) { closesocket(h); }
int waitRead(Handle h, int ms) { WSAPOLLFD p{h, POLLRDNORM, 0}; return WSAPoll(&p, 1, ms); }
struct Network {
    Network() { WSADATA d; if (WSAStartup(MAKEWORD(2, 2), &d)) throw std::runtime_error("сеть недоступна"); }
    ~Network() { WSACleanup(); }
};
constexpr int kSendFlags = 0;
#else
using Handle = int;
constexpr Handle kNoSocket = -1;
void closeHandle(Handle h) { ::close(h); }
int waitRead(Handle h, int ms) { pollfd p{h, POLLIN, 0}; return ::poll(&p, 1, ms); }
struct Network { Network() { std::signal(SIGPIPE, SIG_IGN); } };
constexpr int kSendFlags = MSG_NOSIGNAL;
#endif

// Владеет сокетом: закрывает его ровно один раз.
class Socket {
public:
    explicit Socket(Handle h = kNoSocket) : h_(h) {}
    Socket(Socket&& o) noexcept : h_(std::exchange(o.h_, kNoSocket)) {}
    Socket& operator=(Socket&& o) noexcept { std::swap(h_, o.h_); return *this; }
    ~Socket() { if (h_ != kNoSocket) closeHandle(h_); }
    explicit operator bool() const { return h_ != kNoSocket; }
    Handle get() const { return h_; }

private:
    Handle h_;
};

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t") - a + 1);
}
std::vector<std::string> split(const std::string& s, char by) {
    std::vector<std::string> out;
    std::size_t from = 0;
    for (std::size_t to; (to = s.find(by, from)) != std::string::npos; from = to + 1) out.push_back(s.substr(from, to - from));
    out.push_back(s.substr(from));
    return out;
}

const char* reason(int status) {
    switch (status) {
        case 200: return "OK"; case 201: return "Created"; case 304: return "Not Modified";
        case 400: return "Bad Request"; case 401: return "Unauthorized"; case 403: return "Forbidden";
        case 404: return "Not Found"; case 405: return "Method Not Allowed"; case 408: return "Request Timeout";
        case 409: return "Conflict"; case 413: return "Content Too Large"; case 415: return "Unsupported Media Type";
        case 429: return "Too Many Requests"; case 431: return "Request Header Fields Too Large";
        case 501: return "Not Implemented"; case 503: return "Service Unavailable";
        default: return "Internal Server Error";
    }
}

void sendAll(const Socket& s, const std::string& data) {
    for (std::size_t sent = 0; sent < data.size();) {
        const auto part = static_cast<int>(std::min<std::size_t>(data.size() - sent, 64 * 1024));
        const auto n = ::send(s.get(), data.data() + sent, part, kSendFlags);
        if (n <= 0) return;
        sent += static_cast<std::size_t>(n);
    }
}

Response problem(int status, const std::string& text) {
    Response r;
    r.status = status;
    r.body = "{\"error\":\"" + text + "\"}";
    return r;
}

void talk(const Socket& s, const Handler& handler) {
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::seconds(10);
    RequestParser parser;
    char chunk[4096];
    while (parser.state() == RequestParser::State::Head || parser.state() == RequestParser::State::Body) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
        if (left <= 0 || waitRead(s.get(), static_cast<int>(left)) <= 0) return sendAll(s, problem(408, "Запрос пришёл не полностью").wire(true));
        const auto n = ::recv(s.get(), chunk, sizeof chunk, 0);
        if (n <= 0) return;
        parser.feed(chunk, static_cast<std::size_t>(n));
    }
    Response response;
    if (parser.state() == RequestParser::State::Failed) {
        response = problem(parser.error(), "Запрос не принят");
    } else {
        try {
            response = handler(parser.request());
        } catch (const std::exception& e) {
            std::cerr << "ошибка обработки: " << e.what() << std::endl;
            response = problem(500, "Ошибка сервера. Попробуйте ещё раз");
        }
    }
    sendAll(s, response.wire(parser.request().method != "HEAD"));
}

Socket openPort(int port) {
    Socket s(::socket(AF_INET, SOCK_STREAM, 0));
    if (!s) throw std::runtime_error("не удалось создать сокет");
    int on = 1;
#ifdef _WIN32
    ::setsockopt(s.get(), SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&on), sizeof on);
#else
    ::setsockopt(s.get(), SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
#endif
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(static_cast<unsigned short>(port));
    if (::bind(s.get(), reinterpret_cast<sockaddr*>(&a), sizeof a) || ::listen(s.get(), 128))
        throw std::runtime_error("порт " + std::to_string(port) + " занят");
    return s;
}

}  // namespace

std::string Request::header(const std::string& name) const {
    const auto it = headers.find(name);
    return it == headers.end() ? "" : it->second;
}

std::string Request::cookie(const std::string& name) const {
    for (const auto& part : split(header("cookie"), ';')) {
        const std::string one = trim(part);
        if (one.compare(0, name.size() + 1, name + "=") == 0) return one.substr(name.size() + 1);
    }
    return "";
}

std::string Response::wire(bool withBody) const {
    std::string out = "HTTP/1.1 " + std::to_string(status) + " " + reason(status) + "\r\n";
    if (status != 304) out += "Content-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size()) + "\r\n";
    out += "Connection: close\r\n";
    for (const auto& [k, v] : headers) out += k + ": " + v + "\r\n";
    out += "\r\n";
    if (withBody) out += body;
    return out;
}

RequestParser::State RequestParser::feed(const char* data, std::size_t size) {
    if (state_ == State::Ready || state_ == State::Failed) return state_;
    buffer_.append(data, size);
    if (state_ == State::Head) {
        const auto end = buffer_.find("\r\n\r\n");
        if (end == std::string::npos) return buffer_.size() > kHeadLimit ? fail(431) : state_;
        if (end > kHeadLimit) return fail(431);
        if (readHead(end) == State::Failed) return state_;
    }
    if (buffer_.size() >= bodySize_) {
        request_.body = buffer_.substr(0, bodySize_);
        state_ = State::Ready;
    }
    return state_;
}

RequestParser::State RequestParser::readHead(std::size_t end) {
    const auto lines = split(buffer_.substr(0, end), '\n');
    buffer_.erase(0, end + 4);
    const auto first = split(lines[0].substr(0, lines[0].find('\r')), ' ');
    if (first.size() != 3 || first[0].empty() || first[1].empty() || first[1][0] != '/' || first[2].compare(0, 7, "HTTP/1.")) return fail(400);
    request_.method = first[0];
    request_.path = first[1].substr(0, first[1].find('?'));
    for (std::size_t i = 1; i < lines.size(); ++i) {
        std::string line = lines[i];
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto colon = line.find(':');
        if (colon == std::string::npos || colon == 0) return fail(400);
        const std::string name = lower(line.substr(0, colon));
        if (name == "content-length" && request_.headers.count(name)) return fail(400);
        request_.headers[name] = trim(line.substr(colon + 1));
    }
    if (request_.headers.count("transfer-encoding")) return fail(501);
    const std::string length = request_.header("content-length");
    if (!length.empty()) {
        if (!std::all_of(length.begin(), length.end(), [](unsigned char c) { return std::isdigit(c); })) return fail(400);
        if (length.size() > 9) return fail(413);
        bodySize_ = std::stoul(length);
        if (bodySize_ > kBodyLimit) return fail(413);
    }
    return state_ = State::Body;
}

void Router::on(std::string method, const std::string& pattern, Handler handler) {
    routes_.push_back({std::move(method), split(pattern, '/'), std::move(handler)});
}

std::optional<Response> Router::dispatch(Request& request) const {
    const auto parts = split(request.path, '/');
    bool pathKnown = false;
    for (const auto& route : routes_) {
        if (route.parts.size() != parts.size()) continue;
        std::map<std::string, std::string> params;
        const bool same = std::equal(parts.begin(), parts.end(), route.parts.begin(), [&](const auto& have, const auto& want) {
            if (want.empty() || want[0] != ':') return have == want;
            params[want.substr(1)] = have;
            return !have.empty();
        });
        if (!same) continue;
        pathKnown = true;
        if (route.method != request.method) continue;
        request.params = std::move(params);
        return route.handler(request);
    }
    if (pathKnown) return problem(405, "Так к этому адресу обратиться нельзя");
    return std::nullopt;
}

void serve(int port, unsigned workers, const Handler& handler, const std::atomic<bool>& stop) {
    const Network network;
    const Socket door = openPort(port);
    WorkQueue<Socket> queue(256);
    std::vector<std::thread> crew;
    for (unsigned i = 0; i < workers; ++i)
        crew.emplace_back([&] { while (auto s = queue.pop()) talk(*s, handler); });
    std::cout << "НЕ КЛЮЙ работает на порту " << port << std::endl;
    while (!stop) {
        if (waitRead(door.get(), 300) <= 0) continue;
        Socket guest(::accept(door.get(), nullptr, nullptr));
        if (!guest) continue;
#ifdef _WIN32
        const DWORD wait = 10000;
#else
        const timeval wait{10, 0};
#endif
        ::setsockopt(guest.get(), SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&wait), sizeof wait);
        queue.push(std::move(guest));  // если очередь полна, сокет закроется сам
    }
    queue.close();
    for (auto& t : crew) t.join();
}

}  // namespace nk::http
