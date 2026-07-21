cmake_minimum_required(VERSION 3.20)
project(deskhog-emu LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_OSX_ARCHITECTURES)
  set(CMAKE_OSX_ARCHITECTURES "arm64")
endif()

set(DESKHOG_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

# The repo root is baked in as a runtime hint for finding fonts / fixtures /
# html when running from the source tree. For distributable packages, build
# with -DDESKHOG_RELOCATABLE=ON so no absolute build path is embedded and the
# binary resolves assets purely by walking up from the working directory.
option(DESKHOG_RELOCATABLE "Embed no absolute asset root (portable package build)" OFF)
if(DESKHOG_RELOCATABLE)
  set(DESKHOG_RUNTIME_ROOT "")
else()
  set(DESKHOG_RUNTIME_ROOT "${DESKHOG_ROOT}")
endif()

find_package(SDL2 REQUIRED)
find_package(SDL2_ttf REQUIRED)
find_package(Threads REQUIRED)
find_package(CURL REQUIRED)

include(FetchContent)

FetchContent_Declare(
  lvgl
  GIT_REPOSITORY https://github.com/lvgl/lvgl.git
  GIT_TAG        v9.2.2
  GIT_SHALLOW    TRUE
)
set(LV_CONF_PATH "${DESKHOG_ROOT}/include/lv_conf.h" CACHE PATH "" FORCE)
set(LV_CONF_BUILD_DISABLE_DEMOS ON CACHE BOOL "" FORCE)
set(LV_CONF_BUILD_DISABLE_EXAMPLES ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(lvgl)

FetchContent_Declare(
  ArduinoJson
  GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git
  GIT_TAG        v6.21.5
  GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(ArduinoJson)

# Shared firmware sources (real card / controller / parser path)
set(FIRMWARE_SOURCES
  ${DESKHOG_ROOT}/src/ConfigManager.cpp
  ${DESKHOG_ROOT}/src/EventQueue.cpp
  ${DESKHOG_ROOT}/src/SystemController.cpp
  ${DESKHOG_ROOT}/src/flappy_bird.cpp
  ${DESKHOG_ROOT}/src/game/PaddleGame.cpp
  ${DESKHOG_ROOT}/src/hardware/NeoPixelController.cpp
  ${DESKHOG_ROOT}/src/hardware/TimeService.cpp
  ${DESKHOG_ROOT}/src/posthog/PostHogClient.cpp
  ${DESKHOG_ROOT}/src/posthog/parsers/InsightParser.cpp
  ${DESKHOG_ROOT}/src/weather/WeatherClient.cpp
  ${DESKHOG_ROOT}/src/nowplaying/NowPlayingClient.cpp
  ${DESKHOG_ROOT}/src/ui/CardController.cpp
  ${DESKHOG_ROOT}/src/ui/CardNavigationStack.cpp
  ${DESKHOG_ROOT}/src/ui/Style.cpp
  ${DESKHOG_ROOT}/src/ui/ProvisioningCard.cpp
  ${DESKHOG_ROOT}/src/ui/InsightCard.cpp
  ${DESKHOG_ROOT}/src/ui/FriendCard.cpp
  ${DESKHOG_ROOT}/src/ui/FlappyHogCard.cpp
  ${DESKHOG_ROOT}/src/ui/QuestionCard.cpp
  ${DESKHOG_ROOT}/src/ui/PaddleCard.cpp
  ${DESKHOG_ROOT}/src/ui/ClockCard.cpp
  ${DESKHOG_ROOT}/src/ui/WeatherCard.cpp
  ${DESKHOG_ROOT}/src/ui/NowPlayingCard.cpp
  ${DESKHOG_ROOT}/src/ui/YearProgressCard.cpp
  ${DESKHOG_ROOT}/src/ui/TimerCard.cpp
  ${DESKHOG_ROOT}/src/ui/StopwatchCard.cpp
  ${DESKHOG_ROOT}/src/ui/renderers/NumericCardRenderer.cpp
  ${DESKHOG_ROOT}/src/ui/renderers/LineGraphRenderer.cpp
  ${DESKHOG_ROOT}/src/ui/renderers/FunnelRenderer.cpp
)

file(GLOB FONT_SOURCES CONFIGURE_DEPENDS "${DESKHOG_ROOT}/include/fonts/*.c")
file(GLOB SPRITE_SOURCES CONFIGURE_DEPENDS "${DESKHOG_ROOT}/include/sprites/*.c")

set(EMU_SOURCES
  src/main.cpp
  display/EmuFramebuffer.cpp
  display/DisplayInterface.cpp
  portal/EmuPortal.cpp
  ui/EmuChrome.cpp
  hal/src/freertos_compat.cpp
  hal/src/fastled_shim.cpp
  hal/src/WifiInterface.cpp
  hal/src/HTTPClient.cpp
)

add_executable(deskhog-emu
  ${EMU_SOURCES}
  ${FIRMWARE_SOURCES}
  ${FONT_SOURCES}
  ${SPRITE_SOURCES}
)

target_compile_definitions(deskhog-emu PRIVATE
  DESKHOG_SIM=1
  LV_CONF_INCLUDE_SIMPLE
  ARDUINOJSON_ENABLE_PROGMEM=0
  ARDUINOJSON_ENABLE_ARDUINO_STRING=1
  CURRENT_FIRMWARE_VERSION=\"0.1.5-emu\"
  DESKHOG_ROOT=\"${DESKHOG_RUNTIME_ROOT}\"
)

target_include_directories(deskhog-emu PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/hal/include
  ${CMAKE_CURRENT_SOURCE_DIR}/display
  ${CMAKE_CURRENT_SOURCE_DIR}/portal
  ${CMAKE_CURRENT_SOURCE_DIR}/ui
  ${DESKHOG_ROOT}/src
  ${DESKHOG_ROOT}/include
  ${DESKHOG_ROOT}/include/fonts
  ${DESKHOG_ROOT}/include/sprites
  ${SDL2_INCLUDE_DIRS}
  ${arduinojson_SOURCE_DIR}/src
  ${lvgl_SOURCE_DIR}
)

# HAL headers must win over any system Arduino leftovers
target_compile_options(deskhog-emu PRIVATE
  -Wall
  -Wno-unused-parameter
  -Wno-missing-field-initializers
)

# LVGL is compiled separately — must see DESKHOG_SIM for LV_MEM_SIZE bump in lv_conf.h
target_compile_definitions(lvgl PUBLIC DESKHOG_SIM=1)

target_link_libraries(deskhog-emu PRIVATE
  lvgl
  SDL2::SDL2
  SDL2_ttf::SDL2_ttf
  Threads::Threads
  CURL::libcurl
)

# macOS frameworks sometimes needed
if(APPLE)
  target_link_libraries(deskhog-emu PRIVATE "-framework Cocoa")
endif()

install(TARGETS deskhog-emu RUNTIME DESTINATION bin)
