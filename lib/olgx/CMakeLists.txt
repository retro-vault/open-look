# lib/olgx/CMakeLists.txt

cmake_minimum_required(VERSION 3.16)

# Source files
set(SOURCES
    ol_utf8.c
    ol_button.c
    ol_button_align.c
    ol_color.c
    ol_draw.c
    ol_init.c
    ol_misc.c
    ol_sb.c
    ol_slider.c
)

# Private headers (not installed)
set(HEADERS_PRIVATE
    busy.h
    grey.h
    olgx_impl.h
    ol_button_.h
    ol_color_.h
    ol_draw_.h
    ol_init_.h
    ol_misc_.h
    ol_sb_.h
    ol_slider_.h
)

# Build both shared and static variants.
add_library(olgx SHARED ${SOURCES})
add_library(olgx_static STATIC ${SOURCES})

# Public header is now in <root>/include/olgx/
set(HEADERS_PUBLIC
    ${PROJECT_SOURCE_DIR}/include/olgx/olgx.h
)

# Link against X11
find_package(X11 REQUIRED)

foreach(target olgx olgx_static)
    target_link_libraries(${target}
        PRIVATE
            ${X11_LIBRARIES}
    )

    target_include_directories(${target}
        PUBLIC
            ${PROJECT_SOURCE_DIR}/include
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}
    )
endforeach()

# Set version and output name
set_target_properties(olgx PROPERTIES
    VERSION 1.0.0
    SOVERSION 1
    OUTPUT_NAME olgx
)

set_target_properties(olgx_static PROPERTIES
    OUTPUT_NAME olgx
)

# Install the library
install(TARGETS olgx
    EXPORT olgxTargets
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
)

# Install public headers
install(FILES ${HEADERS_PUBLIC}
    DESTINATION include/olgx COMPONENT Development EXCLUDE_FROM_ALL
)

install(TARGETS olgx_static ARCHIVE DESTINATION lib
    COMPONENT Development EXCLUDE_FROM_ALL)

set_source_files_properties(ol_utf8.c ol_button_align.c PROPERTIES
    COMPILE_OPTIONS "-Wall;-Wextra;-Werror")
