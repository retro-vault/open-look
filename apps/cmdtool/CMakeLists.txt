find_package(PkgConfig REQUIRED)
pkg_check_modules(VTERM REQUIRED IMPORTED_TARGET vterm>=0.1.4)
pkg_check_modules(PANGO REQUIRED IMPORTED_TARGET pangocairo fontconfig)
pkg_check_modules(IMAGES REQUIRED IMPORTED_TARGET libsixel libpng zlib)
add_library(cmdtool_terminal_model STATIC terminal-model.c terminal-escape.c terminal-images.c)
target_link_libraries(cmdtool_terminal_model PUBLIC PkgConfig::VTERM PkgConfig::IMAGES)
target_compile_options(cmdtool_terminal_model PRIVATE -Wall -Wextra -Werror)
add_executable(cmdtool cmdtool.c terminal.c terminal-draw.c terminal-input.c)
set_source_files_properties(terminal.c terminal-draw.c terminal-input.c PROPERTIES
    COMPILE_OPTIONS "-Wall;-Wextra;-Werror")

target_link_libraries(cmdtool
    PRIVATE
        app_icons
        cmdtool_terminal_model PkgConfig::PANGO util
)

file(MAKE_DIRECTORY "${OPENWINHOME_STAGE_SHARE_DIR}/fonts/openlook/terminal")
configure_file("${PROJECT_SOURCE_DIR}/resources/fonts/terminal/SymbolsNerdFontMono-Regular.ttf"
    "${OPENWINHOME_STAGE_SHARE_DIR}/fonts/openlook/terminal/SymbolsNerdFontMono-Regular.ttf" COPYONLY)
install(FILES "${PROJECT_SOURCE_DIR}/resources/fonts/terminal/SymbolsNerdFontMono-Regular.ttf"
    "${PROJECT_SOURCE_DIR}/resources/fonts/terminal/LICENSE"
    DESTINATION share/fonts/openlook/terminal)

# cmdtool selects terminal mode from argv[0], so shelltool shares its binary.
add_custom_target(shelltool ALL
    COMMAND ${CMAKE_COMMAND} -E create_symlink
            cmdtool "${OPENWINHOME_STAGE_BIN_DIR}/shelltool"
    DEPENDS cmdtool
    COMMENT "Staging the shelltool symlink"
    VERBATIM
)

# Installing the relative link preserves relocation and DESTDIR support.
install(PROGRAMS "${OPENWINHOME_STAGE_BIN_DIR}/shelltool"
    DESTINATION bin
)
