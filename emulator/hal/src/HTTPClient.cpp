#include <HTTPClient.h>
#include <curl/curl.h>
#include <mutex>

namespace {

std::once_flag gCurlInitOnce;

void ensureCurlGlobalInit() {
    std::call_once(gCurlInitOnce, []() {
        curl_global_init(CURL_GLOBAL_DEFAULT);
    });
}

size_t writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* out = static_cast<std::string*>(userdata);
    out->append(ptr, size * nmemb);
    return size * nmemb;
}

}  // namespace

HTTPClient::HTTPClient() = default;

HTTPClient::~HTTPClient() {
    end();
}

void HTTPClient::setTimeout(int ms) {
    _timeoutMs = ms > 0 ? ms : 10000;
}

void HTTPClient::setReuse(bool) {}

bool HTTPClient::begin(WiFiClientSecure&, const String& url) {
    return begin(url);
}

bool HTTPClient::begin(const String& url) {
    _url = url;
    _status = 0;
    _body = "";
    _simOverride = false;
    clearHeaders();
    return _url.length() > 0;
}

void HTTPClient::addHeader(const String& name, const String& value) {
    _headers.emplace_back(name, value);
}

int HTTPClient::GET() {
    return perform("GET", nullptr);
}

int HTTPClient::POST(const String& body) {
    return perform("POST", &body);
}

String HTTPClient::getString() const {
    return _body;
}

int HTTPClient::getSize() const {
    return (int)_body.length();
}

void HTTPClient::end() {
    _url = "";
    clearHeaders();
}

void HTTPClient::setSimResponse(int status, const String& body) {
    _status = status;
    _body = body;
    _simOverride = true;
}

void HTTPClient::clearHeaders() {
    _headers.clear();
}

int HTTPClient::perform(const char* method, const String* body) {
    if (_simOverride) {
        _simOverride = false;
        return _status;
    }

    if (_url.length() == 0) {
        _status = -1;
        _body = "";
        return _status;
    }

    ensureCurlGlobalInit();

    CURL* curl = curl_easy_init();
    if (!curl) {
        _status = -1;
        _body = "";
        return _status;
    }

    std::string response;
    struct curl_slist* headerList = nullptr;
    for (const auto& h : _headers) {
        std::string line = std::string(h.first.c_str()) + ": " + h.second.c_str();
        headerList = curl_slist_append(headerList, line.c_str());
    }

    curl_easy_setopt(curl, CURLOPT_URL, _url.c_str());
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, (long)_timeoutMs);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, (long)_timeoutMs);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "DeskHog-Emu/1.0");
    if (headerList) {
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headerList);
    }
    if (body) {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body->c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)body->length());
    }

    CURLcode rc = curl_easy_perform(curl);
    long httpCode = 0;
    if (rc == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
        _status = (int)httpCode;
        _body = String(response.c_str());
    } else {
        Serial.printf("HTTPClient: curl error: %s (%s)\n", curl_easy_strerror(rc), _url.c_str());
        _status = -1;
        _body = "";
    }

    if (headerList) curl_slist_free_all(headerList);
    curl_easy_cleanup(curl);
    return _status;
}
