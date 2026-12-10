cmake_minimum_required(VERSION 3.22)

project(live-studio VERSION 0.2.3 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# ---------------------------------------------------------------------------
# OAuth client IDs for "sign in with ..." buttons.
# They are NOT written in the source code. Pass them at configure time
# (locally with -D..., in CI from GitHub Secrets). Empty = button explains
# that the developer keys are missing.
# ---------------------------------------------------------------------------
set(LS_GOOGLE_CLIENT_ID "" CACHE STRING "Google OAuth client ID (Desktop app) for YouTube")
set(LS_GOOGLE_CLIENT_SECRET "" CACHE STRING "Google OAuth client secret (Desktop app; not confidential per Google)")
set(LS_TWITCH_CLIENT_ID "" CACHE STRING "Twitch application client ID (public client, device flow)")
set(LS_FACEBOOK_APP_ID "" CACHE STRING "Meta app ID (Login for Devices)")
set(LS_FACEBOOK_CLIENT_TOKEN "" CACHE STRING "Meta app client token (Login for Devices)")
set(LS_TIKTOK_CLIENT_KEY "" CACHE STRING "TikTok for Developers client key (Login Kit, desktop)")
set(LS_TIKTOK_CLIENT_SECRET "" CACHE STRING "TikTok for Developers client secret (Login Kit, desktop)")

configure_file(src/app/BuildConfig.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/app/BuildConfig.h @ONLY)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
find_package(libobs REQUIRED)

set(LS_SOURCES
  src/main.cpp
  src/app/Settings.cpp
  src/app/Settings.h
  src/obs/ObsCore.cpp
  src/obs/ObsCore.h
  src/obs/ObsRefs.h
  src/obs/OutputManager.cpp
  src/obs/OutputManager.h
  src/auth/OAuth.cpp
  src/auth/OAuth.h
  src/auth/TokenStore.cpp
  src/auth/TokenStore.h
  src/platforms/Platform.cpp
  src/platforms/Platform.h
  src/platforms/YouTube.cpp
  src/platforms/YouTube.h
  src/platforms/Twitch.cpp
  src/platforms/Twitch.h
  src/platforms/Facebook.cpp
  src/platforms/Facebook.h
  src/platforms/KeyPlatform.cpp
  src/platforms/TikTok.cpp
  src/platforms/TikTok.h
  src/platforms/KeyPlatform.h
  src/platforms/PlatformRegistry.cpp
  src/platforms/PlatformRegistry.h
  src/ui/MainWindow.cpp
  src/ui/MainWindow.h
  src/ui/PreviewWidget.cpp
  src/ui/PreviewWidget.h
  src/ui/ScenesPanel.cpp
  src/ui/ScenesPanel.h
  src/ui/SourcesPanel.cpp
  src/ui/SourcesPanel.h
  src/ui/MixerPanel.cpp
  src/ui/MixerPanel.h
  src/ui/TransitionsPanel.cpp
  src/ui/TransitionsPanel.h
  src/ui/ChatPanel.cpp
  src/ui/ChatPanel.h
  src/ui/ControlsPanel.cpp
  src/ui/ControlsPanel.h
  src/ui/PropertiesView.cpp
  src/ui/PropertiesView.h
  src/ui/PropertiesDialog.cpp
  src/ui/PropertiesDialog.h
  src/ui/FiltersDialog.cpp
  src/ui/FiltersDialog.h
  src/ui/AddSourceDialog.cpp
  src/ui/AddSourceDialog.h
  src/ui/SettingsDialog.cpp
  src/ui/SettingsDialog.h
  src/ui/GripSplitter.h
  src/app/CloudSync.cpp
  src/app/CloudSync.h
  src/ui/LivelyWindow.cpp
  src/ui/LivelyWindow.h
  src/ui/Theme.cpp
  src/ui/Theme.h
  src/ui/UiSounds.cpp
  src/ui/UiSounds.h
  resources/resources.qrc
)

if(WIN32)
  list(APPEND LS_SOURCES resources/live-studio.rc)
endif()

add_executable(live-studio ${LS_SOURCES})

target_include_directories(live-studio PRIVATE src ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(live-studio PRIVATE Qt6::Widgets Qt6::Network OBS::libobs)
target_compile_definitions(live-studio PRIVATE LS_VERSION="${PROJECT_VERSION}")

if(WIN32)
  set_target_properties(live-studio PROPERTIES WIN32_EXECUTABLE ON OUTPUT_NAME "live.studio")
  target_link_libraries(live-studio PRIVATE Advapi32 Winmm)
  target_compile_definitions(live-studio PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_compile_options(live-studio PRIVATE /utf-8)
elseif(UNIX AND NOT APPLE)
  find_package(X11 REQUIRED)
  target_link_libraries(live-studio PRIVATE X11::X11)
endif()

if(NOT MSVC)
  target_compile_options(live-studio PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
