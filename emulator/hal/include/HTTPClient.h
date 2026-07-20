#pragma once
#include <Arduino.h>

#define HTTP_CODE_OK 200
#define HTTP_CODE_NOT_FOUND 404

class WiFiClient {};
class WiFiClientSecure : public WiFiClient {
public:
    void setInsecure() {}
};

/**
 * Host HTTPClient that performs real requests via libcurl.
 * Matches the Arduino-ESP32 surface used by Weather/NowPlaying/PostHog clients.
 */
class HTTPClient {
public:
    HTTPClient();
    ~HTTPClient();

    void setTimeout(int ms);
    void setReuse(bool);
    bool begin(WiFiClientSecure&, const String& url);
    bool begin(const String& url);
    void addHeader(const String& name, const String& value);
    int GET();
    int POST(const String& body);
    String getString() const;
    int getSize() const;
    void end();

    /** Test helper: force next response without hitting the network. */
    void setSimResponse(int status, const String& body);

private:
    int perform(const char* method, const String* body);
    void clearHeaders();

    String _url;
    int _timeoutMs = 10000;
    int _status = 0;
    String _body;
    bool _simOverride = false;
    std::vector<std::pair<String, String>> _headers;
};
