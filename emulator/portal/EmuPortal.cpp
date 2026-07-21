#include "EmuPortal.h"
#include "ConfigManager.h"
#include "ui/CardController.h"
#include "config/CardConfig.h"
#include <ArduinoJson.h>
#include <SDL.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <sstream>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <vector>

#ifndef DESKHOG_ROOT
#define DESKHOG_ROOT ""
#endif

EmuPortal::EmuPortal(ConfigManager& config, CardController& cards, int port)
    : _config(config), _cards(cards), _port(port) {}

EmuPortal::~EmuPortal() { stop(); }

void EmuPortal::start() {
    if (_running) return;
    _running = true;
    _thread = std::thread([this]() { serve(); });
}

void EmuPortal::stop() {
    _running = false;
    int fd = _serverFd.exchange(-1);
    if (fd >= 0) {
        ::shutdown(fd, SHUT_RDWR);
        ::close(fd);
    }
    if (_thread.joinable()) _thread.join();
}

static std::string httpResponse(int code, const std::string& body, const char* contentType = "application/json") {
    const char* status = "OK";
    if (code == 404) status = "Not Found";
    else if (code == 400) status = "Bad Request";
    else if (code == 500) status = "Internal Server Error";

    std::ostringstream out;
    out << "HTTP/1.1 " << code << " " << status << "\r\n"
        << "Content-Type: " << contentType << "\r\n"
        << "Access-Control-Allow-Origin: *\r\n"
        << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
        << "Access-Control-Allow-Headers: Content-Type\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Connection: close\r\n\r\n"
        << body;
    return out.str();
}

static std::filesystem::path findHtmlFile(const char* name) {
    namespace fs = std::filesystem;
    std::vector<fs::path> roots;

    if (DESKHOG_ROOT[0] != '\0')
        roots.emplace_back(DESKHOG_ROOT);
    if (char* base = SDL_GetBasePath()) {
        roots.emplace_back(base);
        SDL_free(base);
    }
    roots.push_back(fs::current_path());
    fs::path walk = fs::current_path();
    for (int i = 0; i < 5; ++i) {
        roots.push_back(walk);
        if (!walk.has_parent_path() || walk == walk.parent_path()) break;
        walk = walk.parent_path();
    }

    for (const auto& root : roots) {
        fs::path p = root / "html" / name;
        std::error_code ec;
        if (fs::exists(p, ec)) return p;
    }
    return {};
}

static std::string loadFile(const std::filesystem::path& p) {
    if (p.empty()) return {};
    std::ifstream in(p);
    if (!in) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static std::filesystem::path findAssetFile(const char* relative) {
    namespace fs = std::filesystem;
    std::vector<fs::path> roots;
    if (DESKHOG_ROOT[0] != '\0')
        roots.emplace_back(DESKHOG_ROOT);
    if (char* base = SDL_GetBasePath()) {
        roots.emplace_back(base);
        SDL_free(base);
    }
    roots.push_back(fs::current_path());
    fs::path walk = fs::current_path();
    for (int i = 0; i < 5; ++i) {
        roots.push_back(walk);
        if (!walk.has_parent_path() || walk == walk.parent_path()) break;
        walk = walk.parent_path();
    }
    for (const auto& root : roots) {
        fs::path p = root / relative;
        std::error_code ec;
        if (fs::exists(p, ec)) return p;
        p = root / "emulator" / relative;
        if (fs::exists(p, ec)) return p;
    }
    return {};
}

static const char* contentTypeFor(const char* fileName) {
    std::string n = fileName;
    if (n.size() >= 5 && n.compare(n.size() - 5, 5, ".html") == 0)
        return "text/html; charset=utf-8";
    if (n.size() >= 4 && n.compare(n.size() - 4, 4, ".css") == 0)
        return "text/css; charset=utf-8";
    if (n.size() >= 3 && n.compare(n.size() - 3, 3, ".js") == 0)
        return "application/javascript; charset=utf-8";
    if (n.size() >= 4 && n.compare(n.size() - 4, 4, ".otf") == 0)
        return "font/otf";
    return "application/octet-stream";
}

std::string EmuPortal::handleRequest(const std::string& method, const std::string& path, const std::string& body) {
    if (method == "OPTIONS")
        return httpResponse(200, "");

    if (path == "/api/cards/definitions" && method == "GET") {
        auto defs = _cards.getCardDefinitions();
        DynamicJsonDocument doc(4096);
        JsonArray arr = doc.to<JsonArray>();
        for (const auto& d : defs) {
            JsonObject o = arr.createNestedObject();
            o["id"] = cardTypeToString(d.type);
            o["name"] = d.name;
            o["allowMultiple"] = d.allowMultiple;
            o["needsConfigInput"] = d.needsConfigInput;
            o["configInputLabel"] = d.configInputLabel;
            o["description"] = d.uiDescription;
        }
        String out;
        serializeJson(doc, out);
        return httpResponse(200, out.str());
    }

    if (path == "/api/cards/configured" && method == "GET") {
        auto configs = _config.getCardConfigs();
        DynamicJsonDocument doc(4096);
        JsonArray arr = doc.to<JsonArray>();
        for (const auto& c : configs) {
            JsonObject o = arr.createNestedObject();
            o["type"] = cardTypeToString(c.type);
            o["config"] = c.config;
            o["order"] = c.order;
            o["name"] = c.name;
        }
        String out;
        serializeJson(doc, out);
        return httpResponse(200, out.str());
    }

    if (path == "/api/cards/configured" && method == "POST") {
        DynamicJsonDocument doc(8192);
        if (deserializeJson(doc, body.c_str()) != DeserializationError::Ok)
            return httpResponse(400, "{\"success\":false,\"error\":\"bad json\"}");

        std::vector<CardConfig> configs;
        JsonArray arr = doc.as<JsonArray>();
        int order = 0;
        for (JsonObject o : arr) {
            CardConfig c;
            c.type = stringToCardType(o["type"] | "");
            c.config = String(o["config"] | "");
            c.order = o["order"] | order;
            c.name = String(o["name"] | "");
            configs.push_back(c);
            order++;
        }
        bool ok = _config.saveCardConfigs(configs);
        return httpResponse(ok ? 200 : 500, ok ? "{\"success\":true}" : "{\"success\":false}");
    }

    if (method == "GET") {
        const char* fileName = nullptr;
        if (path == "/" || path == "/index.html" || path == "/portal.html")
            fileName = "portal.html";
        else if (path == "/portal.css")
            fileName = "portal.css";
        else if (path == "/portal.js")
            fileName = "portal.js";

        if (fileName) {
            auto content = loadFile(findHtmlFile(fileName));
            if (!content.empty())
                return httpResponse(200, content, contentTypeFor(fileName));

            if (std::string(fileName) == "portal.html") {
                return httpResponse(200,
                    "<html><body style='font-family:system-ui;padding:2rem'>"
                    "<h1>DeskHog Emulator</h1>"
                    "<p>Portal HTML not found. Rebuild so DESKHOG_ROOT is set, or run from the repo.</p>"
                    "</body></html>",
                    "text/html; charset=utf-8");
            }
            return httpResponse(404, "not found", "text/plain");
        }

        // Pretendard for portal when opened via emulator
        if (path == "/fonts/Pretendard-Regular.otf" || path == "/fonts/Pretendard-Medium.otf") {
            const char* name = path.c_str() + 7; // skip "/fonts/"
            auto content = loadFile(findAssetFile((std::string("assets/fonts/") + name).c_str()));
            if (!content.empty())
                return httpResponse(200, content, "font/otf");
            return httpResponse(404, "not found", "text/plain");
        }
    }

    return httpResponse(404, "{\"error\":\"not found\"}");
}

void EmuPortal::serve() {
    int serverFd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (serverFd < 0) {
        std::cerr << "[portal] socket failed\n";
        return;
    }
    int yes = 1;
    setsockopt(serverFd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(_port);
    if (bind(serverFd, (sockaddr*)&addr, sizeof(addr)) < 0) {
        std::cerr << "[portal] bind failed on " << _port << "\n";
        close(serverFd);
        return;
    }
    listen(serverFd, 8);
    _serverFd = serverFd;
    std::cout << "[portal] http://127.0.0.1:" << _port << "\n";
    auto html = findHtmlFile("portal.html");
    if (!html.empty())
        std::cout << "[portal] serving " << html << "\n";
    else
        std::cerr << "[portal] warning: html/portal.html not found\n";

    while (_running) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(serverFd, &fds);
        timeval tv{0, 200000};
        int sel = select(serverFd + 1, &fds, nullptr, nullptr, &tv);
        if (sel <= 0) continue;

        int client = accept(serverFd, nullptr, nullptr);
        if (client < 0) continue;

        char buf[65536];
        ssize_t n = recv(client, buf, sizeof(buf) - 1, 0);
        if (n <= 0) { close(client); continue; }
        buf[n] = 0;
        std::string req(buf);

        std::string method, path;
        {
            std::istringstream iss(req);
            iss >> method >> path;
        }
        auto q = path.find('?');
        if (q != std::string::npos) path = path.substr(0, q);

        std::string reqBody;
        auto pos = req.find("\r\n\r\n");
        if (pos != std::string::npos) reqBody = req.substr(pos + 4);

        std::string resp = handleRequest(method, path, reqBody);
        send(client, resp.data(), resp.size(), 0);
        close(client);
    }
    int fd = _serverFd.exchange(-1);
    if (fd >= 0) close(fd);
}
