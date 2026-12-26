find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Network Concurrent Svg)
if(NOT ANDROID)
  find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
  find_package(LibArchive REQUIRED)
  find_package(SDL3 QUIET)
endif()
qt_standard_project_setup(REQUIRES 6.5)

qt_add_library(cartwright_app STATIC
  src/app.cpp src/app.h src/unpack.cpp src/unpack.h src/catalog.cpp src/catalog.h src/fetcher.cpp src/fetcher.h
  src/gamepad.cpp src/gamepad.h src/hackmodel.cpp src/hackmodel.h src/patcher.cpp src/patcher.h
  src/platform.cpp src/platform.h src/romlibrary.cpp src/romlibrary.h src/shots.cpp src/shots.h)
target_include_directories(cartwright_app PUBLIC src)
target_compile_options(cartwright_app PRIVATE -Wall -Wextra)
target_link_libraries(cartwright_app PUBLIC patchcore Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network Qt6::Concurrent Qt6::Svg
  PRIVATE LibArchive::LibArchive)
if(SDL3_FOUND)
  target_compile_definitions(cartwright_app PRIVATE HAVE_SDL3)
  target_link_libraries(cartwright_app PRIVATE SDL3::SDL3)
endif()
set_source_files_properties(src/qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

file(GLOB QML_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS src/qml/*.qml)
file(GLOB ICON_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS src/qml/icons/*.svg)
foreach(f ${QML_FILES} ${ICON_FILES})
  string(REPLACE "src/qml/" "" alias ${f})
  set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${alias})
endforeach()
qt_add_library(cartwright_ui STATIC)
qt_add_qml_module(cartwright_ui URI Cartwright VERSION 1.0 QML_FILES ${QML_FILES} RESOURCES ${ICON_FILES})
qt_add_resources(cartwright_ui assets PREFIX / BASE data FILES data/catalog.json.gz data/games.json)
qt_add_resources(cartwright_ui extras PREFIX / FILES src/fonts/Nunito.ttf share/cartwright.svg)
target_link_libraries(cartwright_ui PRIVATE Qt6::Quick Qt6::QuickControls2)

qt_add_executable(cartwright src/main.cpp)
target_link_libraries(cartwright PRIVATE cartwright_app cartwright_ui cartwright_uiplugin Qt6::QuickControls2)
target_compile_definitions(cartwright PRIVATE APP_VERSION="${PROJECT_VERSION}")

if(ANDROID)
  math(EXPR code "${PROJECT_VERSION_MAJOR} * 10000 + ${PROJECT_VERSION_MINOR} * 100 + ${PROJECT_VERSION_PATCH}")
  set_target_properties(cartwright PROPERTIES
    QT_ANDROID_PACKAGE_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/android
    QT_ANDROID_PACKAGE_NAME app.cartwright
    QT_ANDROID_MIN_SDK_VERSION 28
    QT_ANDROID_TARGET_SDK_VERSION 36
    QT_ANDROID_VERSION_CODE ${code}
    QT_ANDROID_VERSION_NAME ${PROJECT_VERSION}
    QT_ANDROID_EXTRA_LIBS "${openssl_android_SOURCE_DIR}/ssl_3/${ANDROID_ABI}/libcrypto_3.so;${openssl_android_SOURCE_DIR}/ssl_3/${ANDROID_ABI}/libssl_3.so")
  # Pull in the plugin that shows WebP screenshots.
  find_package(Qt6 COMPONENTS WebpPlugin QUIET)
  return()
endif()

enable_testing()
qt_add_executable(app_tests tests/app_tests.cpp)
target_link_libraries(app_tests PRIVATE cartwright_app Qt6::Test ZLIB::ZLIB)
add_test(NAME app COMMAND app_tests)
qt_add_executable(ui_tests tests/ui_tests.cpp)
target_link_libraries(ui_tests PRIVATE cartwright_app cartwright_ui cartwright_uiplugin Qt6::Test Qt6::QuickControls2)
add_test(NAME ui COMMAND ui_tests)
qt_add_executable(live_check EXCLUDE_FROM_ALL tests/live_check.cpp)
target_link_libraries(live_check PRIVATE cartwright_app)

include(GNUInstallDirs)
install(TARGETS cartwright RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/cartwright.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/cartwright.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
