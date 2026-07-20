#include "hardware/WifiInterface.h"
#include "ui/ProvisioningCard.h"

WiFiInterface* WiFiInterface::_instance = nullptr;
WiFiStateCallback WiFiInterface::_stateCallback = nullptr;

WiFiInterface::WiFiInterface(ConfigManager& configManager, EventQueue& eventQueue)
    : _configManager(configManager),
      _eventQueue(&eventQueue),
      _state(WiFiState::DISCONNECTED),
      _apSSID("DeskHog_Emu"),
      _apPassword(""),
      _apIP(192, 168, 4, 1),
      _dnsServer(nullptr),
      _ui(nullptr),
      _lastStatusCheck(0),
      _connectionStartTime(0),
      _connectionTimeout(30000) {
    _instance = this;
}

void WiFiInterface::begin() {
    // Touch shared members so emu stub keeps header fields live (device uses them)
    (void)_configManager.getTeamId();
    (void)_dnsServer;
    _lastStatusCheck = millis();
    _connectionStartTime = _lastStatusCheck;
    (void)_connectionTimeout;
    _attemptingNewConnectionAfterPortal = false;

    startAccessPoint();
    // Emulator: pretend STA is connected so clock/weather/insight paths work
    _ssid = "DeskHog-Emu";
    WiFi.setSSID(_ssid);
    WiFi.setConnected(true);
    updateState(WiFiState::CONNECTED);
    if (_eventQueue) {
        _eventQueue->publishEvent(EventType::WIFI_CONNECTED, "127.0.0.1");
    }
}

bool WiFiInterface::connectToStoredNetwork(unsigned long) {
    WiFi.setConnected(true);
    updateState(WiFiState::CONNECTED);
    if (_eventQueue) _eventQueue->publishEvent(EventType::WIFI_CONNECTED, getIPAddress());
    return true;
}

void WiFiInterface::startAccessPoint() {
    // Keep AP info for provisioning card QR / status
    if (_eventQueue) _eventQueue->publishEvent(EventType::WIFI_AP_STARTED, getAPIPAddress());
}

void WiFiInterface::stopAccessPoint() {}

void WiFiInterface::process() {
    // Keep link up
    if (_state != WiFiState::CONNECTED) {
        updateState(WiFiState::CONNECTED);
    }
}

WiFiState WiFiInterface::getState() const { return _state; }
String WiFiInterface::getIPAddress() const { return String("127.0.0.1"); }
String WiFiInterface::getCurrentSsid() const { return _ssid.length() ? _ssid : String("DeskHog-Emu"); }
bool WiFiInterface::isConnected() const { return true; }
int WiFiInterface::getSignalStrength() const { return 85; }
String WiFiInterface::getAPIPAddress() const { return String("192.168.4.1"); }
String WiFiInterface::getSSID() const { return _apSSID; }

void WiFiInterface::setUI(ProvisioningCard* ui) { _ui = ui; }
void WiFiInterface::onStateChange(WiFiStateCallback cb) { _stateCallback = cb; }
void WiFiInterface::setEventQueue(EventQueue* queue) { _eventQueue = queue; }

void WiFiInterface::handleWiFiCredentialEvent(const Event&) {
    connectToStoredNetwork();
}

void WiFiInterface::scanNetworks() { _lastScanResultCount = 0; }
std::vector<WiFiInterface::NetworkInfo> WiFiInterface::getScannedNetworks() const { return {}; }

void WiFiInterface::updateState(WiFiState newState) {
    _state = newState;
    if (_stateCallback) _stateCallback(newState);
}

void WiFiInterface::onWiFiEvent(WiFiEvent_t) {}
