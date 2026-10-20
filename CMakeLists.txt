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
    src/widgets/DockTitleBarWidget.h
    src/widgets/DockTitleBarWidget.cpp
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
