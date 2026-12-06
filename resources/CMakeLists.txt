# resources/CMakeLists.txt

cmake_minimum_required(VERSION 3.16)

set(OPENWINHOME_RESOURCE_INCLUDE_DIR "${OPENWINHOME_STAGE_INCLUDE_DIR}")
set(OPENWINHOME_RESOURCE_LIB_DIR "${OPENWINHOME_STAGE_LIB_DIR}")
set(OPENWINHOME_RESOURCE_SHARE_DIR "${OPENWINHOME_STAGE_SHARE_DIR}")
set(OPENWINHOME_MAN1_DIR "${OPENWINHOME_STAGE_SHARE_DIR}/man/man1")
set(OPENWINHOME_FONT_DIR "${OPENWINHOME_STAGE_SHARE_DIR}/fonts/openlook")

find_program(OPENLOOK_MKFONTDIR_EXECUTABLE NAMES mkfontdir)
if(NOT OPENLOOK_MKFONTDIR_EXECUTABLE)
    message(FATAL_ERROR "mkfontdir is required (install X11 font utilities).")
endif()
set(OPENLOOK_FONT_INDEX_COMMANDS)
foreach(leaf misc 75dpi 100dpi)
    list(APPEND OPENLOOK_FONT_INDEX_COMMANDS
        COMMAND "${OPENLOOK_MKFONTDIR_EXECUTABLE}" "${OPENWINHOME_FONT_DIR}/bdf/${leaf}")
endforeach()

# Compile a self-contained entry: minimal host databases often omit sun-cmd.
find_program(OPENLOOK_TIC_EXECUTABLE NAMES tic)
if(NOT OPENLOOK_TIC_EXECUTABLE)
    message(FATAL_ERROR "The terminfo compiler tic is required (install ncurses-bin or ncurses).")
endif()
set(OPENLOOK_TERMINFO_DIR "${OPENWINHOME_RESOURCE_SHARE_DIR}/terminfo")
add_custom_target(openlook_terminfo ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "${OPENLOOK_TERMINFO_DIR}"
    COMMAND "${OPENLOOK_TIC_EXECUTABLE}" -o "${OPENLOOK_TERMINFO_DIR}"
            "${CMAKE_CURRENT_SOURCE_DIR}/terminfo/sun-cmd.ti"
    COMMENT "Compiling the sun-cmd terminal description"
    VERBATIM
)
install(DIRECTORY "${OPENLOOK_TERMINFO_DIR}/" DESTINATION share/terminfo)

set(OPENLOOK_MAN_PAGES
    openlook-regional
    filemgr
    clock
    cmdtool
    olwm
    olwmslave
    props
    textedit
    xtoolplaces
    vwm
    xcalc
)

set(OPENLOOK_MAN_STAGE_COMMANDS)
foreach(man_page IN LISTS OPENLOOK_MAN_PAGES)
    list(APPEND OPENLOOK_MAN_STAGE_COMMANDS
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${PROJECT_SOURCE_DIR}/docs/man/${man_page}.man"
                "${OPENWINHOME_MAN1_DIR}/${man_page}.1"
    )
endforeach()

# Stage runtime resources into the OPENWINHOME tree.
add_custom_target(openlook_resources ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "${OPENWINHOME_RESOURCE_INCLUDE_DIR}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${OPENWINHOME_RESOURCE_LIB_DIR}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${OPENWINHOME_MAN1_DIR}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${OPENWINHOME_FONT_DIR}"

    # Runtime include assets expected by legacy XView/OpenWindows code.
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/images"
            "${OPENWINHOME_RESOURCE_INCLUDE_DIR}/images"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/bitmaps"
            "${OPENWINHOME_RESOURCE_INCLUDE_DIR}/bitmaps"
    # Compatibility path used by olwm bitmap lookup.
    COMMAND ${CMAKE_COMMAND} -E make_directory
            "${OPENWINHOME_RESOURCE_INCLUDE_DIR}/X11"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/bitmaps"
            "${OPENWINHOME_RESOURCE_INCLUDE_DIR}/X11/bitmaps"

    # Development configuration uses the same files as /etc/openlook.
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${PROJECT_SOURCE_DIR}/config/openwin-menu"
            "${OPENLOOK_RUNTIME_CONFIG_DIR}/openwin-menu"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${PROJECT_SOURCE_DIR}/config/openwin-menu-programs"
            "${OPENLOOK_RUNTIME_CONFIG_DIR}/openwin-menu-programs"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${PROJECT_SOURCE_DIR}/config/openwin-menu-demo"
            "${OPENLOOK_RUNTIME_CONFIG_DIR}/openwin-menu-demo"
    COMMAND ${CMAKE_COMMAND} -E make_directory
            "${OPENLOOK_RUNTIME_CONFIG_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${PROJECT_SOURCE_DIR}/config/Xdefaults"
            "${OPENLOOK_RUNTIME_CONFIG_DIR}/Olwm"

    # File Manager's original context-help text.
    COMMAND ${CMAKE_COMMAND} -E make_directory
            "${OPENWINHOME_RESOURCE_SHARE_DIR}/openlook/help"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${PROJECT_SOURCE_DIR}/apps/filemgr/filemgr.info"
            "${OPENWINHOME_RESOURCE_SHARE_DIR}/openlook/help/filemgr.info"

    # Manual pages in standard share/man hierarchy.
    ${OPENLOOK_MAN_STAGE_COMMANDS}

    # Fonts are staged under share; on a real install they should be added
    # to the system X font path.
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/fonts"
            "${OPENWINHOME_FONT_DIR}"
    ${OPENLOOK_FONT_INDEX_COMMANDS}
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/locale"
            "${OPENWINHOME_RESOURCE_SHARE_DIR}/locale"
    COMMENT "Staging OpenLook resources into ${OPENWINHOME_STAGE_DIR}"
)

# Runtime installation follows the Linux hierarchy; no source or SDK files.
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/bitmaps"
                  "${CMAKE_CURRENT_SOURCE_DIR}/images"
    DESTINATION share/openlook)
install(DIRECTORY "${OPENWINHOME_FONT_DIR}/" DESTINATION share/fonts/openlook)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/locale/" DESTINATION share/locale)
install(FILES "${PROJECT_SOURCE_DIR}/config/openwin-menu"
              "${PROJECT_SOURCE_DIR}/config/openwin-menu-programs"
              "${PROJECT_SOURCE_DIR}/config/openwin-menu-demo"
    DESTINATION "${OPENLOOK_SYSCONFDIR}")
install(FILES "${PROJECT_SOURCE_DIR}/config/Xdefaults"
    DESTINATION "${OPENLOOK_SYSCONFDIR}" RENAME Olwm)
foreach(man_page IN LISTS OPENLOOK_MAN_PAGES)
    install(FILES "${PROJECT_SOURCE_DIR}/docs/man/${man_page}.man"
        DESTINATION share/man/man1 RENAME "${man_page}.1")
endforeach()
install(FILES "${PROJECT_SOURCE_DIR}/apps/filemgr/filemgr.info"
    DESTINATION share/openlook/help)
