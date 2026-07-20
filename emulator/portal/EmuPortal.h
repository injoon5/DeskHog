#pragma once

#include <string>
#include <functional>
#include <thread>
#include <atomic>

class ConfigManager;
class CardController;

class EmuPortal {
public:
    EmuPortal(ConfigManager& config, CardController& cards, int port = 8080);
    ~EmuPortal();
    void start();
    void stop();
    int port() const { return _port; }

private:
    ConfigManager& _config;
    CardController& _cards;
    int _port;
    std::atomic<bool> _running{false};
    std::atomic<int> _serverFd{-1};
    std::thread _thread;
    void serve();
    std::string handleRequest(const std::string& method, const std::string& path, const std::string& body);
};
