add_executable(props
    props.c
    color.c
    color_props.c
    regional_props.c
)

target_link_libraries(props
    PRIVATE
        app_icons
        openlook_regional
)

add_executable(openlook-regional regional_cli.c)
target_link_libraries(openlook-regional PRIVATE openlook_regional)
target_compile_options(openlook-regional PRIVATE -Wall -Wextra -Werror)
set_source_files_properties(regional_props.c PROPERTIES
    COMPILE_OPTIONS "-Wall;-Wextra;-Werror")
install(TARGETS openlook-regional RUNTIME DESTINATION bin)
