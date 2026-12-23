// Запуск: читает настройки, открывает базу, загружает страницы и включает сервер.
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>

#include "app.hpp"
#include "hash.hpp"

namespace fs = std::filesystem;
using namespace nk;

namespace {

std::atomic<bool> stopping{false};
extern "C" void onSignal(int) { stopping = true; }

struct Page { std::string body, type, tag; };

const char* typeOf(const std::string& ext) {
    if (ext == ".html") return "text/html; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".js") return "text/javascript; charset=utf-8";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".woff2") return "font/woff2";
    if (ext == ".png") return "image/png";
    return "application/octet-stream";
}

// Файлы читаются один раз при запуске. Чужой файл запросить нельзя: в списке его нет.
std::map<std::string, Page> loadPages(const fs::path& root) {
    std::map<std::string, Page> pages;
    for (const auto& entry : fs::recursive_directory_iterator(root)) {
        if (!entry.is_regular_file()) continue;
        std::ifstream in(entry.path(), std::ios::binary);
        Page page{std::string(std::istreambuf_iterator<char>(in), {}), typeOf(entry.path().extension().string()), ""};
        const auto d = hash::sha256(page.body);
        page.tag = "\"" + hash::hex(d.data(), 8) + "\"";
        pages["/" + entry.path().lexically_relative(root).generic_string()] = std::move(page);
    }
    if (!pages.count("/index.html")) throw std::runtime_error("не найдена папка public со страницами");
    pages["/"] = pages["/index.html"];
    return pages;
}

std::string setting(const char* name, const std::string& fallback) {
    const char* v = std::getenv(name);
    return v && *v ? v : fallback;
}

http::Response sendPage(const std::map<std::string, Page>& pages, const http::Request& r) {
    http::Response out;
    if (r.method != "GET" && r.method != "HEAD") { out.status = 405; out.type = "text/plain; charset=utf-8"; out.body = "Метод не поддерживается"; return out; }
    const auto it = pages.find(r.path);
    if (it == pages.end()) { out.status = 404; out.type = "text/plain; charset=utf-8"; out.body = "Страница не найдена"; return out; }
    const Page& page = it->second;
    out.type = page.type;
    out.headers.emplace_back("ETag", page.tag);
    out.headers.emplace_back("Cache-Control", page.type == "font/woff2" ? "public, max-age=604800" : "no-cache");
    // Прокси может добавить к метке W/, поэтому ищем её внутри заголовка.
    if (r.header("if-none-match").find(page.tag) != std::string::npos) out.status = 304;
    else out.body = page.body;
    return out;
}

}  // namespace

int main() {
    try {
        std::signal(SIGINT, onSignal);
        std::signal(SIGTERM, onSignal);
        const auto pages = loadPages(setting("PUBLIC_DIR", "public"));
        const std::string url = setting("DATABASE_URL", "");
        const auto store = url.empty() ? memoryStore() : postgresStore(url);
        std::cout << (url.empty() ? "База: память, данные исчезнут после остановки" : "База: PostgreSQL") << std::endl;
        App app(*store, {[] { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); },
                         std::random_device{}()});
        http::serve(std::stoi(setting("PORT", "8080")), 12, [&](const http::Request& original) {
            http::Request r = original;
            auto answer = app.handle(r);
            http::Response out = answer ? std::move(*answer) : sendPage(pages, r);
            out.headers.emplace_back("X-Content-Type-Options", "nosniff");
            out.headers.emplace_back("Referrer-Policy", "no-referrer");
            out.headers.emplace_back("Content-Security-Policy", "default-src 'self'; img-src 'self' data:; style-src 'self' 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'");
            return out;
        }, stopping);
    } catch (const std::exception& e) {
        std::cerr << "Сервер не запущен: " << e.what() << std::endl;
        return 1;
    }
}
