cmake_minimum_required(VERSION 3.20)
project(Syrax VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Find Qt6 Packages
find_package(Qt6 REQUIRED COMPONENTS 
    Core 
    Gui 
    Widgets 
    Pdf 
    PdfWidgets 
    Network
    Svg
)

find_package(Qt6 OPTIONAL_COMPONENTS ZlibPrivate)
if(NOT TARGET Qt6::ZlibPrivate)
    find_package(ZLIB REQUIRED)
endif()

set(SOURCES
    src/main.cpp
    src/MainWindow.h
    src/MainWindow.cpp
    src/editor/LineNumberArea.h
    src/editor/CodeEditor.h
    src/editor/CodeEditor.cpp
    src/editor/SyraxHighlighter.h
    src/editor/SyraxHighlighter.cpp
    src/editor/LaTeXCompleter.h
    src/editor/LaTeXCompleter.cpp
    src/editor/ProjectTreeWidget.h
    src/editor/ProjectTreeWidget.cpp
    src/editor/EditorPane.h
    src/editor/EditorPane.cpp
    src/editor/ImageViewerWidget.h
    src/editor/ImageViewerWidget.cpp
    src/preview/PdfAnnotation.h
    src/preview/PdfOverlayWidget.h
    src/preview/PdfOverlayWidget.cpp
    src/preview/PdfPreviewWidget.h
    src/preview/PdfPreviewWidget.cpp
    src/compiler/LaTeXLogParser.h
    src/compiler/LaTeXLogParser.cpp
    src/compiler/SyncTeXEngine.h
    src/compiler/SyncTeXEngine.cpp
    src/compiler/TectonicProcess.h
    src/compiler/TectonicProcess.cpp
    src/widgets/TopToolbar.h
    src/widgets/TopToolbar.cpp
    src/widgets/BottomStatusBar.h
    src/widgets/BottomStatusBar.cpp
    src/widgets/DiagnosticsDrawer.h
    src/widgets/DiagnosticsDrawer.cpp
    src/dialogs/TemplatesDialog.h
    src/dialogs/TemplatesDialog.cpp
    resources/resources.qrc
)

add_executable(Syrax WIN32 ${SOURCES})

target_include_directories(Syrax PRIVATE 
    src
    src/compiler
    src/editor
    src/preview
    src/widgets
    src/dialogs
)

target_link_libraries(Syrax PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Pdf
    Qt6::PdfWidgets
    Qt6::Network
    Qt6::Svg
)

if(TARGET Qt6::ZlibPrivate)
    target_link_libraries(Syrax PRIVATE Qt6::ZlibPrivate)
    target_compile_definitions(Syrax PRIVATE SYRAX_QTZLIB)
else()
    target_link_libraries(Syrax PRIVATE ZLIB::ZLIB)
endif()

# ---------------------------------------------------------------------------
# Tectonic engine: built from source with cargo and shipped next to Syrax.
# Falls back to a prebuilt binary (bin/tectonic.exe) if cargo is unavailable.
# ---------------------------------------------------------------------------
option(SYRAX_BUILD_TECTONIC "Build the Tectonic TeX engine from source with cargo" ON)
set(SYRAX_TECTONIC_VERSION "" CACHE STRING "Tectonic crate version (empty = latest)")

set(_tectonic_name tectonic${CMAKE_EXECUTABLE_SUFFIX})
if(SYRAX_BUILD_TECTONIC)
    find_program(CARGO_EXECUTABLE cargo HINTS "$ENV{HOME}/.cargo/bin" "$ENV{USERPROFILE}/.cargo/bin")
    if(CARGO_EXECUTABLE)
        set(_tectonic_root "${CMAKE_BINARY_DIR}/tectonic-build")
        set(_tectonic_built "${_tectonic_root}/bin/${_tectonic_name}")
        set(_cargo_args install tectonic --locked --root "${_tectonic_root}")
        if(SYRAX_TECTONIC_VERSION)
            list(APPEND _cargo_args --version ${SYRAX_TECTONIC_VERSION})
        endif()
        if(UNIX AND NOT APPLE)
            # Use system HarfBuzz/ICU/etc. on Linux
            list(APPEND _cargo_args --features external-harfbuzz)
        endif()
        add_custom_command(
            OUTPUT "${_tectonic_built}"
            COMMAND "${CARGO_EXECUTABLE}" ${_cargo_args}
            COMMENT "Building Tectonic from source with cargo (first build takes several minutes)..."
            VERBATIM)
        add_custom_target(tectonic_engine DEPENDS "${_tectonic_built}")
        add_dependencies(Syrax tectonic_engine)
        add_custom_command(TARGET Syrax POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Syrax>/bin"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_tectonic_built}" "$<TARGET_FILE_DIR:Syrax>/bin/${_tectonic_name}")
    else()
        message(WARNING "cargo not found: Tectonic will not be built; falling back to a prebuilt binary if present")
    endif()
endif()

# Offline TeX bundle cache (optional)
if(EXISTS "${CMAKE_SOURCE_DIR}/bundle/cache")
    add_custom_command(TARGET Syrax POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/bundle" "$<TARGET_FILE_DIR:Syrax>/bundle")
endif()

if(WIN32)
    # Automatically deploy required Qt DLLs alongside the executable post-build
    get_target_property(_qmake_executable Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(_qt_bin_dir "${_qmake_executable}" DIRECTORY)
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_qt_bin_dir}")

    if(WINDEPLOYQT_EXECUTABLE)
        add_custom_command(TARGET Syrax POST_BUILD
            COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                    --no-compiler-runtime
                    --no-translations
                    "$<TARGET_FILE:Syrax>"
            COMMENT "Running windeployqt to copy required Qt runtime libraries..."
        )
    endif()
endif()
