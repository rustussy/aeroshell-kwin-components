#######################################
# Effect

set(jumplistslide_SOURCES
    jumplist.cpp
    main.cpp
)

add_library(jumplistslide MODULE ${jumplistslide_SOURCES})

target_link_libraries(jumplistslide PRIVATE
    KWin::kwin
)

install(TARGETS jumplistslide DESTINATION ${KDE_INSTALL_PLUGINDIR}/kwin/effects/plugins)
