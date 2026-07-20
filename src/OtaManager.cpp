#include "OtaManager.h"
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Update.h>
#include <WiFi.h>
#include "esp_ota_ops.h"

#if ARDUINOJSON_VERSION_MAJOR >= 6 && ARDUINOJSON_VERSION_MINOR >= 18
    #define OTAMANAGER_ARDUINOJSON_ENABLE_PSRAM ARDUINOJSON_ENABLE_PSRAM
#else
    #define OTAMANAGER_ARDUINOJSON_ENABLE_PSRAM 0
#endif

#ifndef BOARD_HAS_PSRAM
    #if CONFIG_ESP32_SPIRAM_SUPPORT || CONFIG_SPIRAM_SUPPORT
        #define BOARD_HAS_PSRAM 1
    #else
        #define BOARD_HAS_PSRAM 0
    #endif
#endif

#if OTAMANAGER_ARDUINOJSON_ENABLE_PSRAM && BOARD_HAS_PSRAM
struct PsramAllocator {
    static bool psramAvailable() {
        return heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0;
    }

    void* allocate(size_t size) {
        if (psramAvailable()) {
            return heap_caps_malloc(size, MALLOC_CAP_SPIRAM);
        }
        return malloc(size);
    }

    void deallocate(void* pointer) {
        if (!pointer) return;
        if (esp_ptr_external_ram(pointer)) {
            heap_caps_free(pointer);
        } else {
            free(pointer);
        }
    }

    void* reallocate(void* ptr, size_t new_size) {
        if (esp_ptr_external_ram(ptr)) {
            return heap_caps_realloc(ptr, new_size, MALLOC_CAP_SPIRAM);
        }
        return realloc(ptr, new_size);
    }
};
#endif

struct UpdateTaskParams {
    OtaManager* otaManagerInstance;
    char* downloadUrl;
};

static const char* kGithubUserAgent = "DeskHog-OTA/1.0";

OtaManager::OtaManager(const String& currentVersion, const String& repoOwner, const String& repoName,
                       TimeService* timeService)
    : _currentVersion(currentVersion),
      _repoOwner(repoOwner),
      _repoName(repoName),
      _checkTaskHandle(NULL),
      _updateTaskHandle(NULL),
      _timeService(timeService) {
    _currentStatus.status = UpdateStatus::State::IDLE;
    _currentStatus.message = "Idle";
    _currentStatus.progress = 0;
    _lastCheckResult.updateAvailable = false;
    _lastCheckResult.currentVersion = _currentVersion;

    _dataMutex = xSemaphoreCreateMutex();
    if (_dataMutex == NULL) {
        Serial.println("OtaManager: Failed to create data mutex!");
    }
}

bool OtaManager::_isBusy() const {
    return _currentStatus.status == UpdateStatus::State::CHECKING_VERSION ||
           _currentStatus.status == UpdateStatus::State::DOWNLOADING ||
           _currentStatus.status == UpdateStatus::State::WRITING;
}

void OtaManager::_clearCheckTaskHandle() {
    if (_dataMutex && xSemaphoreTake(_dataMutex, portMAX_DELAY) == pdTRUE) {
        _checkTaskHandle = NULL;
        xSemaphoreGive(_dataMutex);
    } else {
        _checkTaskHandle = NULL;
    }
}

void OtaManager::_clearUpdateTaskHandle() {
    if (_dataMutex && xSemaphoreTake(_dataMutex, portMAX_DELAY) == pdTRUE) {
        _updateTaskHandle = NULL;
        xSemaphoreGive(_dataMutex);
    } else {
        _updateTaskHandle = NULL;
    }
}

int OtaManager::_compareSemVer(String a, String b) {
    if (a.startsWith("v") || a.startsWith("V")) a.remove(0, 1);
    if (b.startsWith("v") || b.startsWith("V")) b.remove(0, 1);

    // Strip any -suffix / +build metadata
    int dashA = a.indexOf('-');
    int dashB = b.indexOf('-');
    if (dashA >= 0) a = a.substring(0, dashA);
    if (dashB >= 0) b = b.substring(0, dashB);
    int plusA = a.indexOf('+');
    int plusB = b.indexOf('+');
    if (plusA >= 0) a = a.substring(0, plusA);
    if (plusB >= 0) b = b.substring(0, plusB);

    auto nextPart = [](String& s) -> long {
        int dot = s.indexOf('.');
        String part = (dot >= 0) ? s.substring(0, dot) : s;
        s = (dot >= 0) ? s.substring(dot + 1) : "";
        return part.toInt();
    };

    for (int i = 0; i < 3; i++) {
        long av = nextPart(a);
        long bv = nextPart(b);
        if (av != bv) return (av > bv) ? 1 : -1;
    }
    return 0;
}

bool OtaManager::checkForUpdate() {
    if (!_dataMutex) {
        Serial.println("OtaManager: _dataMutex is NULL in checkForUpdate.");
        return false;
    }

    if (xSemaphoreTake(_dataMutex, pdMS_TO_TICKS(10)) != pdTRUE) {
        Serial.println("OtaManager: checkForUpdate could not acquire mutex.");
        return false;
    }

    if (_isBusy()) {
        Serial.println("OtaManager: Check or update already in progress.");
        xSemaphoreGive(_dataMutex);
        return false;
    }

    _currentStatus.status = UpdateStatus::State::CHECKING_VERSION;
    _currentStatus.message = "Initializing update check...";
    _currentStatus.progress = 0;
    _lastCheckResult.error = "";
    _lastCheckResult.updateAvailable = false;
    _lastCheckResult.availableVersion = "";
    _lastCheckResult.downloadUrl = "";
    _lastCheckResult.releaseNotes = "";
    xSemaphoreGive(_dataMutex);

    if (xTaskCreatePinnedToCore(
            _checkUpdateTaskRunner,
            "otaCheckTask",
            8192,
            this,
            1,
            &_checkTaskHandle,
            0) != pdPASS) {
        Serial.println("OtaManager: Failed to create check update task.");
        _setUpdateStatus(UpdateStatus::State::IDLE, "Failed to start check task.");
        if (_dataMutex && xSemaphoreTake(_dataMutex, portMAX_DELAY) == pdTRUE) {
            _lastCheckResult.error = "Failed to start check task.";
            xSemaphoreGive(_dataMutex);
        }
        return false;
    }
    return true;
}

bool OtaManager::beginUpdate(const String& downloadUrl) {
    Serial.printf("OtaManager: beginUpdate url=%s\n", downloadUrl.c_str());

    if (downloadUrl.isEmpty()) {
        _setUpdateStatus(UpdateStatus::State::ERROR_UPDATE_BEGIN, "Download URL is empty.");
        return false;
    }

    if (!_dataMutex) {
        _setUpdateStatus(UpdateStatus::State::ERROR_INTERNAL, "Mutex not initialized");
        return false;
    }

    if (xSemaphoreTake(_dataMutex, portMAX_DELAY) != pdTRUE) {
        _setUpdateStatus(UpdateStatus::State::ERROR_INTERNAL, "Failed to take mutex");
        return false;
    }

    if (_currentStatus.status == UpdateStatus::State::DOWNLOADING ||
        _currentStatus.status == UpdateStatus::State::WRITING) {
        xSemaphoreGive(_dataMutex);
        return false;
    }
    xSemaphoreGive(_dataMutex);

    _setUpdateStatus(UpdateStatus::State::DOWNLOADING, "Starting update...", 0);

    char* urlCopy = strdup(downloadUrl.c_str());
    if (!urlCopy) {
        _setUpdateStatus(UpdateStatus::State::ERROR_UPDATE_BEGIN, "Memory allocation failed for URL.");
        return false;
    }

    UpdateTaskParams* taskParams = (UpdateTaskParams*)malloc(sizeof(UpdateTaskParams));
    if (!taskParams) {
        free(urlCopy);
        _setUpdateStatus(UpdateStatus::State::ERROR_UPDATE_BEGIN, "Memory allocation failed for task params.");
        return false;
    }
    taskParams->otaManagerInstance = this;
    taskParams->downloadUrl = urlCopy;

    BaseType_t created = xTaskCreatePinnedToCore(
            _updateTaskRunner,
            "otaUpdateTask",
            12288,
            (void*)taskParams,
            2,
            &_updateTaskHandle,
            0);

    if (created != pdPASS) {
        free(taskParams->downloadUrl);
        free(taskParams);
        _setUpdateStatus(UpdateStatus::State::IDLE, "Failed to start update task");
        return false;
    }
    return true;
}

UpdateStatus OtaManager::getStatus() {
    UpdateStatus copy;
    if (_dataMutex) {
        if (xSemaphoreTake(_dataMutex, 0) == pdTRUE) {
            copy = _currentStatus;
            xSemaphoreGive(_dataMutex);
        } else {
            copy.status = UpdateStatus::State::MUTEX_BUSY;
            copy.message = "OTA manager busy, status temporarily unavailable.";
            copy.progress = 0;
        }
    } else {
        copy.status = UpdateStatus::State::ERROR_INTERNAL;
        copy.message = "OTA mutex error (not initialized).";
        copy.progress = 0;
    }
    return copy;
}

UpdateInfo OtaManager::getLastCheckResult() {
    UpdateInfo copy;
    if (_dataMutex) {
        if (xSemaphoreTake(_dataMutex, 0) == pdTRUE) {
            copy = _lastCheckResult;
            xSemaphoreGive(_dataMutex);
        } else {
            copy.updateAvailable = false;
            copy.currentVersion = _currentVersion;
            copy.error = "OTA manager busy, check result temporarily unavailable.";
        }
    } else {
        copy.currentVersion = _currentVersion;
        copy.error = "OTA mutex error (not initialized).";
    }
    return copy;
}

void OtaManager::process() {
    // Tasks handle themselves.
}

void OtaManager::_setUpdateStatus(UpdateStatus::State state, const String& message, int progress) {
    if (!_dataMutex) {
        Serial.printf("OtaManager: _dataMutex NULL while setting status [%d] %s\n",
                      static_cast<int>(state), message.c_str());
        return;
    }

    if (xSemaphoreTake(_dataMutex, portMAX_DELAY) == pdTRUE) {
        _currentStatus.status = state;
        _currentStatus.message = message;
        if (progress != -1) {
            _currentStatus.progress = progress;
        }
        int loggedProgress = _currentStatus.progress;
        xSemaphoreGive(_dataMutex);
        Serial.printf("OtaManager Status: [%d] %s (%d%%)\n",
                      static_cast<int>(state), message.c_str(), loggedProgress);
    }
}

String OtaManager::_performHttpsRequest(const char* url) {
    String payload = "";
    HTTPClient http;

    Serial.printf("OtaManager: HTTPS GET %s\n", url);

    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("OtaManager: WiFi not connected for HTTPS request.");
        if (_dataMutex && xSemaphoreTake(_dataMutex, portMAX_DELAY) == pdTRUE) {
            _lastCheckResult.error = "WiFi not connected.";
            xSemaphoreGive(_dataMutex);
        }
        _setUpdateStatus(UpdateStatus::State::ERROR_WIFI, "WiFi not connected");
        return "";
    }

    http.begin(url, _githubApiRootCa);
    http.setUserAgent(kGithubUserAgent);
    http.addHeader("Accept", "application/vnd.github+json");
    http.setConnectTimeout(15000);
    http.setTimeout(30000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

    int httpCode = http.GET();
    if (httpCode > 0) {
        Serial.printf("OtaManager: HTTPS response %d\n", httpCode);
        if (httpCode == HTTP_CODE_OK) {
            payload = http.getString();
        } else {
            if (_dataMutex && xSemaphoreTake(_dataMutex, portMAX_DELAY) == pdTRUE) {
                _lastCheckResult.error = "HTTP error: " + String(httpCode);
                xSemaphoreGive(_dataMutex);
            }
        }
    } else {
        Serial.printf("OtaManager: HTTPS failed: %s\n", http.errorToString(httpCode).c_str());
        if (_dataMutex && xSemaphoreTake(_dataMutex, portMAX_DELAY) == pdTRUE) {
            _lastCheckResult.error = "HTTP connection failed: " + http.errorToString(httpCode);
            xSemaphoreGive(_dataMutex);
        }
    }

    http.end();
    return payload;
}

UpdateInfo OtaManager::_parseGithubApiResponse(const String& jsonPayload) {
    UpdateInfo info;
    info.currentVersion = _currentVersion;

#if OTAMANAGER_ARDUINOJSON_ENABLE_PSRAM && BOARD_HAS_PSRAM
    BasicJsonDocument<PsramAllocator> doc(16384);
#else
    DynamicJsonDocument doc(4096);
#endif

    DeserializationError error = deserializeJson(doc, jsonPayload);
    if (error) {
        Serial.printf("OtaManager: deserializeJson failed: %s\n", error.c_str());
        info.error = "JSON parsing failed: " + String(error.c_str());
        return info;
    }

    // Prefer /releases/latest (object). Also accept /releases array and take [0].
    JsonObject latestRelease;
    if (doc.is<JsonObject>()) {
        latestRelease = doc.as<JsonObject>();
    } else if (doc.is<JsonArray>() && doc.as<JsonArray>().size() > 0) {
        latestRelease = doc.as<JsonArray>()[0];
    } else {
        info.error = "No release information found in API response.";
        return info;
    }

    const char* tagName = latestRelease["tag_name"];
    if (!tagName) {
        info.error = "Tag name not found in release info.";
        return info;
    }

    info.availableVersion = String(tagName);

    if (_compareSemVer(info.availableVersion, _currentVersion) > 0) {
        info.updateAvailable = true;
        Serial.printf("OtaManager: Update available. Current: %s, Available: %s\n",
                      _currentVersion.c_str(), info.availableVersion.c_str());

        JsonArray assets = latestRelease["assets"].as<JsonArray>();
        for (JsonObject asset : assets) {
            if (asset["name"].as<String>() == _firmwareAssetName) {
                info.downloadUrl = asset["browser_download_url"].as<String>();
                break;
            }
        }

        if (info.downloadUrl.isEmpty()) {
            Serial.printf("OtaManager: Firmware asset '%s' not found.\n", _firmwareAssetName.c_str());
            info.error = "Firmware asset not found.";
            info.updateAvailable = false;
        }

        const char* body = latestRelease["body"];
        if (body) {
            info.releaseNotes = String(body);
        }
    } else {
        Serial.printf("OtaManager: Up to date. Current: %s, Latest: %s\n",
                      _currentVersion.c_str(), info.availableVersion.c_str());
    }

    return info;
}

bool OtaManager::_ensureTimeSynced() {
    if (_timeService) {
        Serial.println("OtaManager: Waiting for TimeService NTP sync...");
        if (_timeService->ensureSynced(10000)) {
            time_t now = _timeService->now();
            struct tm timeinfo;
            gmtime_r(&now, &timeinfo);
            Serial.printf("OtaManager: NTP synced via TimeService: %s", asctime(&timeinfo));
            return true;
        }
        Serial.println("OtaManager: TimeService NTP sync failed.");
        return false;
    }

    Serial.println("OtaManager: No TimeService — local NTP sync...");
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");

    time_t now = time(nullptr);
    int retries = 0;
    while (now < 8 * 3600 * 2) {
        delay(500);
        now = time(nullptr);
        retries++;
        if (retries > 20) {
            Serial.println("OtaManager: NTP sync failed after retries.");
            return false;
        }
    }
    struct tm timeinfo;
    gmtime_r(&now, &timeinfo);
    Serial.printf("OtaManager: NTP synced: %s", asctime(&timeinfo));
    return true;
}

void OtaManager::_checkUpdateTaskRunner(void* pvParameters) {
    OtaManager* self = static_cast<OtaManager*>(pvParameters);

    if (!self->_ensureTimeSynced()) {
        String msg = "NTP time sync failed. Cannot check for updates.";
        if (self->_dataMutex && xSemaphoreTake(self->_dataMutex, portMAX_DELAY) == pdTRUE) {
            self->_currentStatus.status = UpdateStatus::State::ERROR_HTTP_CHECK;
            self->_currentStatus.message = msg;
            self->_lastCheckResult.error = msg;
            self->_checkTaskHandle = NULL;
            xSemaphoreGive(self->_dataMutex);
        } else {
            self->_checkTaskHandle = NULL;
        }
        vTaskDelete(NULL);
        return;
    }

    self->_setUpdateStatus(UpdateStatus::State::CHECKING_VERSION, "Checking for updates...", 0);

    String apiUrl = "https://api.github.com/repos/" + self->_repoOwner + "/" + self->_repoName + "/releases/latest";
    String jsonPayload = self->_performHttpsRequest(apiUrl.c_str());

    UpdateInfo localCheckResult;
    UpdateStatus::State newOtaState = UpdateStatus::State::IDLE;
    String newOtaMessage = "";
    int newOtaProgress = 0;

    if (!jsonPayload.isEmpty()) {
        localCheckResult = self->_parseGithubApiResponse(jsonPayload);
    } else {
        bool errorAlreadySet = false;
        if (self->_dataMutex && xSemaphoreTake(self->_dataMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
            if (!self->_lastCheckResult.error.isEmpty()) {
                localCheckResult.error = self->_lastCheckResult.error;
                errorAlreadySet = true;
            }
            if (self->_currentStatus.status == UpdateStatus::State::ERROR_HTTP_CHECK ||
                self->_currentStatus.status == UpdateStatus::State::ERROR_WIFI) {
                newOtaState = self->_currentStatus.status;
                newOtaMessage = self->_currentStatus.message;
                errorAlreadySet = true;
            }
            xSemaphoreGive(self->_dataMutex);
        }
        if (!errorAlreadySet) {
            localCheckResult.error = "Failed to fetch release info (empty payload).";
            newOtaState = UpdateStatus::State::ERROR_HTTP_CHECK;
            newOtaMessage = "Failed to fetch release info";
        }
    }

    if (newOtaState != UpdateStatus::State::ERROR_HTTP_CHECK &&
        newOtaState != UpdateStatus::State::ERROR_WIFI) {
        if (!localCheckResult.error.isEmpty() && !localCheckResult.updateAvailable) {
            newOtaState = UpdateStatus::State::ERROR_JSON;
            newOtaMessage = "Error processing release: " + localCheckResult.error;
        } else if (!localCheckResult.updateAvailable) {
            newOtaState = UpdateStatus::State::IDLE;
            newOtaMessage = "Firmware is up to date.";
        } else {
            newOtaState = UpdateStatus::State::IDLE;
            newOtaMessage = "Update available: " + localCheckResult.availableVersion;
            newOtaProgress = 100;
        }
    }

    if (self->_dataMutex && xSemaphoreTake(self->_dataMutex, portMAX_DELAY) == pdTRUE) {
        self->_lastCheckResult = localCheckResult;
        self->_lastCheckResult.currentVersion = self->_currentVersion;
        self->_currentStatus.status = newOtaState;
        self->_currentStatus.message = newOtaMessage;
        self->_currentStatus.progress = newOtaProgress;
        self->_checkTaskHandle = NULL;
        xSemaphoreGive(self->_dataMutex);
        Serial.printf("OtaManager check done: [%d] %s\n",
                      static_cast<int>(newOtaState), newOtaMessage.c_str());
    } else {
        self->_checkTaskHandle = NULL;
    }

    vTaskDelete(NULL);
}

void OtaManager::_updateTaskRunner(void* pvParameters) {
    Serial.println("OtaManager: update task started");

    UpdateTaskParams* params = static_cast<UpdateTaskParams*>(pvParameters);
    if (!params) {
        vTaskDelete(NULL);
        return;
    }

    OtaManager* self = params->otaManagerInstance;
    if (!self) {
        if (params->downloadUrl) free(params->downloadUrl);
        free(params);
        vTaskDelete(NULL);
        return;
    }

    if (!params->downloadUrl) {
        self->_setUpdateStatus(UpdateStatus::State::ERROR_INTERNAL, "Task started with NULL download URL");
        free(params);
        self->_clearUpdateTaskHandle();
        vTaskDelete(NULL);
        return;
    }

    String downloadUrl = String(params->downloadUrl);
    free(params->downloadUrl);
    free(params);

    self->_setUpdateStatus(UpdateStatus::State::DOWNLOADING, "Downloading firmware...", 0);

    if (WiFi.status() != WL_CONNECTED) {
        self->_setUpdateStatus(UpdateStatus::State::ERROR_WIFI, "WiFi not connected for download");
        self->_clearUpdateTaskHandle();
        vTaskDelete(NULL);
        return;
    }

    HTTPClient http;
    http.begin(downloadUrl, self->_githubApiRootCa);
    http.setUserAgent(kGithubUserAgent);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setConnectTimeout(15000);
    http.setTimeout(180000);

    int httpCode = http.GET();
    Serial.printf("OtaManager: download HTTP %d\n", httpCode);

    auto failAndExit = [&](UpdateStatus::State state, const String& msg) {
        self->_setUpdateStatus(state, msg);
        if (Update.isRunning()) {
            Update.abort();
        }
        http.end();
        self->_clearUpdateTaskHandle();
        vTaskDelete(NULL);
    };

    if (httpCode <= 0) {
        failAndExit(UpdateStatus::State::ERROR_HTTP_DOWNLOAD,
                    "HTTP connection failed: " + http.errorToString(httpCode));
        return;
    }

    if (httpCode != HTTP_CODE_OK) {
        failAndExit(UpdateStatus::State::ERROR_HTTP_DOWNLOAD,
                    "Firmware download HTTP error: " + String(httpCode));
        return;
    }

    int totalSize = http.getSize();
    Serial.printf("OtaManager: firmware size %d bytes\n", totalSize);
    if (totalSize <= 0) {
        failAndExit(UpdateStatus::State::ERROR_HTTP_DOWNLOAD, "Invalid content length from server.");
        return;
    }

    const esp_partition_t* running = esp_ota_get_running_partition();
    if (running) {
        Serial.printf("OtaManager: running partition %s\n", running->label);
    }

    // Update.begin picks the next free OTA slot (ota_0 <-> ota_1). Do not hardcode a label.
    if (!Update.begin(totalSize, U_FLASH)) {
        failAndExit(UpdateStatus::State::ERROR_NO_SPACE,
                    "Update.begin failed: " + String(Update.errorString()));
        return;
    }

    self->_setUpdateStatus(UpdateStatus::State::WRITING, "Writing firmware...", 0);

    WiFiClient* stream = http.getStreamPtr();
    size_t written = 0;
    uint8_t buff[1460] = {0};
    int lastReportedProgress = -1;
    unsigned long lastProgressMs = millis();
    unsigned long lastDataMs = millis();

    while (http.connected() && written < (size_t)totalSize) {
        size_t available = stream->available();
        if (available == 0) {
            if (millis() - lastDataMs > 30000) {
                failAndExit(UpdateStatus::State::ERROR_HTTP_DOWNLOAD, "Download stalled (no data).");
                return;
            }
            delay(1);
            continue;
        }

        lastDataMs = millis();
        int c = stream->readBytes(buff, (available > sizeof(buff)) ? sizeof(buff) : available);
        if (c < 0) {
            failAndExit(UpdateStatus::State::ERROR_HTTP_DOWNLOAD, "Stream read error during download");
            return;
        }
        if (c == 0) {
            delay(1);
            continue;
        }

        size_t wrote = Update.write(buff, c);
        if (wrote != (size_t)c) {
            failAndExit(UpdateStatus::State::ERROR_UPDATE_WRITE,
                        "Firmware write error: " + String(Update.errorString()));
            return;
        }
        written += wrote;

        int progress = (int)(((float)written / (float)totalSize) * 100.0f);
        if (progress != lastReportedProgress &&
            (millis() - lastProgressMs > 500 || progress == 100)) {
            self->_setUpdateStatus(UpdateStatus::State::WRITING, "Writing firmware...", progress);
            lastReportedProgress = progress;
            lastProgressMs = millis();
        }
    }

    if (written != (size_t)totalSize) {
        failAndExit(UpdateStatus::State::ERROR_HTTP_DOWNLOAD,
                    "Download incomplete: " + String(written) + "/" + String(totalSize));
        return;
    }

    if (!Update.end(true)) {
        failAndExit(UpdateStatus::State::ERROR_UPDATE_END,
                    "Finalizing update error: " + String(Update.errorString()));
        return;
    }

    http.end();
    self->_setUpdateStatus(UpdateStatus::State::SUCCESS, "Update successful! Rebooting...", 100);
    Serial.println("OtaManager: Update successful. Rebooting...");
    delay(1000);
    ESP.restart();

    // Unreachable if restart succeeds
    self->_clearUpdateTaskHandle();
    vTaskDelete(NULL);
}
