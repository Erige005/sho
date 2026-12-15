cmake_minimum_required(VERSION 3.21)
project(Wriink VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.7 REQUIRED COMPONENTS Core Gui Widgets Multimedia)
qt_standard_project_setup()

file(GLOB_RECURSE WRIINK_SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM WRIINK_SOURCES ${CMAKE_SOURCE_DIR}/src/main.cpp)
file(GLOB WRIINK_FONTS resources/fonts/*.ttf)
file(GLOB WRIINK_LICENSES resources/licenses/*.txt)

set(WRIINK_ICON "")
if(EXISTS ${CMAKE_SOURCE_DIR}/packaging/macos/Wriink.icns)
    set(WRIINK_ICON ${CMAKE_SOURCE_DIR}/packaging/macos/Wriink.icns)
endif()

# Everything but main() lives in a library so the tests can use it.
add_library(wriink_core STATIC ${WRIINK_SOURCES})
target_include_directories(wriink_core PUBLIC src)
target_compile_definitions(wriink_core PUBLIC WRIINK_VERSION="${PROJECT_VERSION}")
target_link_libraries(wriink_core PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Multimedia)
if(MSVC)
    target_compile_options(wriink_core PUBLIC /utf-8)
endif()
if(APPLE)
    target_sources(wriink_core PRIVATE src/platform/MacWindow.mm)
    target_link_libraries(wriink_core PUBLIC "-framework AppKit")
endif()

qt_add_executable(Wriink MACOSX_BUNDLE WIN32
    src/main.cpp
    ${WRIINK_FONTS}
    ${WRIINK_LICENSES}
    ${WRIINK_ICON}
)

target_link_libraries(Wriink PRIVATE wriink_core)

if(APPLE)
    set_source_files_properties(${WRIINK_FONTS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/fonts)
    set_source_files_properties(${WRIINK_LICENSES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/licenses)
    set_source_files_properties(${WRIINK_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(Wriink PROPERTIES
        OUTPUT_NAME Wriink
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in
        MACOSX_BUNDLE_GUI_IDENTIFIER io.github.erige005.wriink
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    )
else()
    add_custom_command(TARGET Wriink POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:Wriink>/fonts
        COMMAND ${CMAKE_COMMAND} -E copy ${WRIINK_FONTS} $<TARGET_FILE_DIR:Wriink>/fonts
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:Wriink>/licenses
        COMMAND ${CMAKE_COMMAND} -E copy ${WRIINK_LICENSES} $<TARGET_FILE_DIR:Wriink>/licenses
    )
    install(TARGETS Wriink RUNTIME DESTINATION bin)
    install(FILES ${WRIINK_FONTS} DESTINATION share/wriink/fonts)
    install(FILES ${WRIINK_LICENSES} DESTINATION share/wriink/licenses)
    install(FILES packaging/linux/wriink.desktop DESTINATION share/applications)
    install(FILES packaging/linux/wriink.png DESTINATION share/icons/hicolor/512x512/apps)
endif()

option(WRIINK_TESTS "Build the test suite" ON)
if(WRIINK_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    qt_add_executable(wriink_tests tests/tst_wriink.cpp)
    target_link_libraries(wriink_tests PRIVATE wriink_core Qt6::Test)
    add_test(NAME wriink_tests COMMAND wriink_tests -platform offscreen)
endif()
