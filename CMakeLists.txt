# SPDX-License-Identifier: MIT
# Syrax - a LaTeX editor for Linux: native Wayland window, Vulkan renderer, C++23 modules, the Tectonic TeX engine built with it.
#
#   cmake -S . -B build -G Ninja && cmake --build build && ./build/Syrax
cmake_minimum_required(VERSION 4.3)

# C++ modules with `import std;` need an experimental gate in CMake 4.3 (before the first project() call).
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "451f2fe2-a8a2-47c3-bc32-94786d8fc91b")
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_MODULE_STD ON)

project(Syrax VERSION 2.4.0 DESCRIPTION "LaTeX editor on darksister" LANGUAGES C CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "Syrax is Linux-only (Wayland / X11 + Vulkan).")
endif()
if(NOT CMAKE_GENERATOR MATCHES "Ninja")
  message(FATAL_ERROR "C++ modules need a Ninja generator: cmake -G Ninja ...")
endif()
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# The window / renderer / widget framework is its own project, darksister. Where it comes from, in this order:
#   -DSYRAX_DARKSISTER_DIR=/path        a checkout to build instead of downloading
#   third_party/darksister              a source tarball of Syrax carries the version it was built with
#   ../darksister                       a checkout next to this one
#   https://github.com/fus0g/darksister the tag below
include(FetchContent)
set(SYRAX_DARKSISTER_DIR "" CACHE PATH "A checkout of darksister to build instead of downloading it")
if(SYRAX_DARKSISTER_DIR)
  set(FETCHCONTENT_SOURCE_DIR_DARKSISTER ${SYRAX_DARKSISTER_DIR})
elseif(EXISTS ${CMAKE_SOURCE_DIR}/third_party/darksister/CMakeLists.txt)   # a source tarball carries the version it was built with
  set(FETCHCONTENT_SOURCE_DIR_DARKSISTER ${CMAKE_SOURCE_DIR}/third_party/darksister)
elseif(EXISTS ${CMAKE_SOURCE_DIR}/../darksister/CMakeLists.txt)
  set(FETCHCONTENT_SOURCE_DIR_DARKSISTER ${CMAKE_SOURCE_DIR}/../darksister)
endif()
set(DARKSISTER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(DARKSISTER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(darksister GIT_REPOSITORY https://github.com/fus0g/darksister.git GIT_TAG v0.32.0)
FetchContent_MakeAvailable(darksister)

add_executable(Syrax src/main.cpp src/app/compat.c)
set_target_properties(Syrax PROPERTIES OUTPUT_NAME syrax)
# glibc 2.43 moved sqrtf/acosf/atan2f to a new symbol version; compat.c forwards them so the program still starts on glibc >= 2.38.
set_source_files_properties(src/app/compat.c PROPERTIES COMPILE_OPTIONS "-fno-builtin-sqrt;-fno-builtin-acos;-fno-builtin-atan2;-O1")
target_sources(Syrax PRIVATE FILE_SET CXX_MODULES BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/src FILES
  src/app/theme.cppm
  src/app/tex.cppm
  src/app/analysis.cppm
  src/app/latexhelp.cppm
  src/app/compiler.cppm
  src/app/app.cppm)
target_sources(Syrax PRIVATE
  src/app/tex.cpp
  src/app/analysis.cpp
  src/app/compiler.cpp
  src/app/impl/core.cpp
  src/app/impl/files.cpp
  src/app/impl/layout.cpp
  src/app/impl/render.cpp
  src/app/impl/input.cpp
  src/app/impl/overlays.cpp
  src/app/impl/sidebar_views.cpp
  src/app/impl/tools.cpp
  src/app/impl/grammar.cpp
  src/app/impl/icon.cpp
  src/app/impl/updates.cpp
  src/app/impl/projects.cpp
  src/app/impl/pdftools.cpp)
target_link_libraries(Syrax PRIVATE darksister::darksister)
target_compile_options(Syrax PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
# Version: project(VERSION) above is the only place it is written. Builds of commits that are not tagged vX.Y.Z carry the git
# revision ("2.1.0+3f2a1bc", ".dirty" with uncommitted changes), so a development build is never taken for the release.
set(SYRAX_VERSION_FULL "${PROJECT_VERSION}")
find_package(Git QUIET)
if(GIT_FOUND AND EXISTS "${PROJECT_SOURCE_DIR}/.git")
  execute_process(COMMAND ${GIT_EXECUTABLE} describe --tags --exact-match --match "v${PROJECT_VERSION}"
                  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR} OUTPUT_VARIABLE _exact ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE)
  execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
                  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR} OUTPUT_VARIABLE _rev ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE)
  execute_process(COMMAND ${GIT_EXECUTABLE} status --porcelain --untracked-files=no
                  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR} OUTPUT_VARIABLE _dirty ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(_rev AND NOT _exact)
    set(SYRAX_VERSION_FULL "${PROJECT_VERSION}+${_rev}")
  endif()
  if(_dirty)
    set(SYRAX_VERSION_FULL "${SYRAX_VERSION_FULL}.dirty")
  endif()
endif()
target_compile_definitions(Syrax PRIVATE SYRAX_VERSION="${PROJECT_VERSION}" SYRAX_VERSION_FULL="${SYRAX_VERSION_FULL}" SYRAX_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

# Packages (tools/package.sh) link the GCC runtime into the program, so it also runs where libstdc++ is older, and carry the small
# Wayland/xkbcommon libraries in <prefix>/lib/syrax (RUNPATH).
option(SYRAX_STATIC_RUNTIME "Link libstdc++ and libgcc into the executable (for distributable packages)" OFF)
if(SYRAX_STATIC_RUNTIME)
  target_link_options(Syrax PRIVATE -static-libstdc++ -static-libgcc)
endif()
target_link_options(Syrax PRIVATE "LINKER:-rpath,$ORIGIN/../lib/syrax" -Wl,--wrap=sqrtf -Wl,--wrap=acosf -Wl,--wrap=atan2f)

# ---------------------------------------------------------------------------
# Tectonic engine: built from source with cargo and shipped next to Syrax (bin/tectonic).
# ---------------------------------------------------------------------------
option(SYRAX_BUILD_TECTONIC "Build the Tectonic TeX engine from source with cargo" ON)
set(SYRAX_TECTONIC_VERSION "" CACHE STRING "Tectonic crate version (empty = latest)")
if(SYRAX_BUILD_TECTONIC)
  find_program(CARGO_EXECUTABLE cargo HINTS "$ENV{HOME}/.cargo/bin")
  if(CARGO_EXECUTABLE)
    set(_tectonic_root "${CMAKE_BINARY_DIR}/tectonic-build")
    set(_tectonic_built "${_tectonic_root}/bin/tectonic")
    set(_cargo_args install tectonic --locked --root "${_tectonic_root}" --features external-harfbuzz)
    if(SYRAX_TECTONIC_VERSION)
      list(APPEND _cargo_args --version ${SYRAX_TECTONIC_VERSION})
    endif()
    add_custom_command(
      OUTPUT "${_tectonic_built}"
      COMMAND "${CARGO_EXECUTABLE}" ${_cargo_args}
      COMMENT "Building Tectonic from source with cargo (the first build takes several minutes)..."
      VERBATIM)
    add_custom_target(tectonic_engine DEPENDS "${_tectonic_built}")
    add_dependencies(Syrax tectonic_engine)
    add_custom_command(TARGET Syrax POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Syrax>/bin"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_tectonic_built}" "$<TARGET_FILE_DIR:Syrax>/bin/tectonic")
  else()
    message(WARNING "cargo not found: Tectonic will not be built; Syrax then uses a tectonic found on PATH")
  endif()
endif()

# Offline TeX bundle cache (optional)
if(EXISTS "${CMAKE_SOURCE_DIR}/bundle/cache")
  add_custom_command(TARGET Syrax POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/bundle" "$<TARGET_FILE_DIR:Syrax>/bundle")
endif()

install(TARGETS Syrax RUNTIME DESTINATION bin)
install(DIRECTORY third_party/fonts/ DESTINATION share/syrax/fonts)
install(DIRECTORY templates/ DESTINATION share/syrax/templates)
install(FILES ${darksister_SOURCE_DIR}/third_party/fonts/LICENSE-materialdesignicons.txt DESTINATION share/doc/syrax)
install(FILES ${darksister_SOURCE_DIR}/third_party/fonts/materialdesignicons.ttf DESTINATION share/darksister)
install(FILES assets/syrax.desktop DESTINATION share/applications)
install(FILES assets/syrax.png DESTINATION share/icons/hicolor/256x256/apps)

