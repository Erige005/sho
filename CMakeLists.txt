cmake_minimum_required(VERSION 3.21)
project(Sho VERSION 1.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.7 REQUIRED COMPONENTS Core Gui Widgets Multimedia)
qt_standard_project_setup()

file(GLOB_RECURSE SHO_SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM SHO_SOURCES ${CMAKE_SOURCE_DIR}/src/main.cpp)
file(GLOB SHO_FONTS resources/fonts/*.ttf)
file(GLOB SHO_LICENSES resources/licenses/*.txt)

set(SHO_ICON "")
if(EXISTS ${CMAKE_SOURCE_DIR}/packaging/macos/Sho.icns)
    set(SHO_ICON ${CMAKE_SOURCE_DIR}/packaging/macos/Sho.icns)
endif()

# Everything but main() lives in a library so the tests can use it.
add_library(sho_core STATIC ${SHO_SOURCES})
target_include_directories(sho_core PUBLIC src)
target_compile_definitions(sho_core PUBLIC SHO_VERSION="${PROJECT_VERSION}")
target_link_libraries(sho_core PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Multimedia)
if(MSVC)
    target_compile_options(sho_core PUBLIC /utf-8)
endif()
if(APPLE)
    target_sources(sho_core PRIVATE src/platform/MacWindow.mm)
    target_link_libraries(sho_core PUBLIC "-framework AppKit")
endif()

qt_add_executable(Sho MACOSX_BUNDLE WIN32
    src/main.cpp
    ${SHO_FONTS}
    ${SHO_LICENSES}
    ${SHO_ICON}
)

target_link_libraries(Sho PRIVATE sho_core)

if(APPLE)
    set_source_files_properties(${SHO_FONTS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/fonts)
    set_source_files_properties(${SHO_LICENSES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/licenses)
    set_source_files_properties(${SHO_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(Sho PROPERTIES
        OUTPUT_NAME Sho
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in
        MACOSX_BUNDLE_GUI_IDENTIFIER io.github.erige005.sho
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    )
else()
    add_custom_command(TARGET Sho POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:Sho>/fonts
        COMMAND ${CMAKE_COMMAND} -E copy ${SHO_FONTS} $<TARGET_FILE_DIR:Sho>/fonts
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:Sho>/licenses
        COMMAND ${CMAKE_COMMAND} -E copy ${SHO_LICENSES} $<TARGET_FILE_DIR:Sho>/licenses
    )
    install(TARGETS Sho RUNTIME DESTINATION bin)
    install(FILES ${SHO_FONTS} DESTINATION share/sho/fonts)
    install(FILES ${SHO_LICENSES} DESTINATION share/sho/licenses)
    install(FILES packaging/linux/sho.desktop DESTINATION share/applications)
    install(FILES packaging/linux/sho.png DESTINATION share/icons/hicolor/512x512/apps)
endif()

option(SHO_TESTS "Build the test suite" ON)
if(SHO_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    qt_add_executable(sho_tests tests/tst_sho.cpp)
    target_link_libraries(sho_tests PRIVATE sho_core Qt6::Test)
    add_test(NAME sho_tests COMMAND sho_tests -platform offscreen)
endif()
