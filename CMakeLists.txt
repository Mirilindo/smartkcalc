cmake_minimum_required(VERSION 3.16)

# SmartKCalc's own version, independent of upstream KCalc's release train
set (RELEASE_SERVICE_VERSION_MAJOR "0")
set (RELEASE_SERVICE_VERSION_MINOR "1")
set (RELEASE_SERVICE_VERSION_MICRO "0")
set (RELEASE_SERVICE_VERSION "${RELEASE_SERVICE_VERSION_MAJOR}.${RELEASE_SERVICE_VERSION_MINOR}.${RELEASE_SERVICE_VERSION_MICRO}")
project(smartkcalc VERSION ${RELEASE_SERVICE_VERSION})

set(QT_MIN_VERSION "6.5.0")
set(KF_MIN_VERSION "6.0.0")

find_package (ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
set (CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(KDECMakeSettings)
include(ECMMarkAsTest)
include(FeatureSummary)
include(ECMAddAppIcon)
include(ECMQtDeclareLoggingCategory)
include(ECMSetupVersion)
include(KDEGitCommitHooks)
include(KDEClangFormat)
include(ECMDeprecationSettings)
include(ECMAddTests)

file(GLOB_RECURSE ALL_CLANG_FORMAT_SOURCE_FILES *.cpp *.h *.c)
kde_clang_format(${ALL_CLANG_FORMAT_SOURCE_FILES})

## Generate header with version number
ecm_setup_version(${RELEASE_SERVICE_VERSION} VARIABLE_PREFIX SMARTKCALC
                  VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/kcalc_version.h"
)

find_package (Qt6 ${QT_MIN_VERSION} CONFIG REQUIRED COMPONENTS
    Core
    Widgets
)

find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS
    CoreAddons
    Crash
    ColorScheme
    Config
    ConfigWidgets
    GuiAddons
    I18n
    IconThemes
    Notifications
    XmlGui
)

find_package(KF6DocTools ${KF_MIN_VERSION})
set_package_properties(KF6DocTools PROPERTIES DESCRIPTION
    "Tools to generate documentation"
    TYPE OPTIONAL
)

set (CMAKE_MODULE_PATH "${CMAKE_MODULE_PATH}" ${CMAKE_SOURCE_DIR}/cmake/modules)

ecm_set_disabled_deprecation_versions(QT 6.9.0  KF 6.27.0)
add_definitions(-DQT_NO_CONTEXTLESS_CONNECT)
add_subdirectory(knumber)
add_executable(smartkcalc)

target_sources(smartkcalc PRIVATE
   kcalc.cpp 
   kcalc_bitbutton.cpp
   kcalc_bitset.cpp
   kcalc_button.cpp 
   kcalc_const_button.cpp 
   kcalc_const_menu.cpp 
   kcalc_core.cpp
   kcalc_core_p.cpp
   kcalc_input_display.cpp
   kcalc_number_format.cpp
   kcalc_display_frame.cpp
   kcalc_parser.cpp
   kcalc_token.cpp
   kcalc_display.cpp
   kcalc_statusbar.cpp
   kcalc_stats.cpp
   kcalc_history.cpp
   kcalc_numeralsystem_view.cpp
   kcalc_const_menu.h
   kcalc_core.h
   kcalc_core_p.h
   kcalc_bitset.h
   kcalc_bitbutton.h
   kcalc.h
   kcalc_button.h
   kcalc_stats.h
   kcalc_const_button.h
   kcalc_statusbar.h
   kcalc_input_display.h
   kcalc_number_format.h
   kcalc_display_frame.h
   kcalc_parser.h
   kcalc_token.h
   kcalc_priority_levels_p.h
   kcalc_display.h
   kcalc_history.h
   kcalc_numeralsystem_view.h
   kcalc.qrc )

if(CMAKE_BUILD_TYPE MATCHES "Release")
   add_definitions(-DQT_NO_DEBUG_OUTPUT)
endif()
ecm_qt_declare_logging_category(smartkcalc HEADER kcalc_debug.h IDENTIFIER KCALC_LOG CATEGORY_NAME io.github.mirilindo.smartkcalc)

ki18n_wrap_ui(smartkcalc
   kcalc.ui
   constants.ui
   colors.ui
   fonts.ui
   general.ui)

kconfig_add_kcfg_files(smartkcalc kcalc_settings.kcfgc )

# Sets the icon on Windows and OSX
file(GLOB ICONS_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/icons/*.png")
ecm_add_app_icon(smartkcalc ICONS ${ICONS_SRCS})

# Installed unconditionally, unlike upstream, and the reason is the rename: upstream could
# leave this optional because it asked the theme for "accessories-calculator", a generic name
# every icon theme provides. This fork ships its own icon under its own application id, which
# no theme will ever carry -- not installing it means no icon at all. It is also what keeps
# SmartKCalc distinguishable from KCalc in a launcher, the two being meant to coexist.
include(ECMInstallIcons)
ecm_install_icons( ICONS ${ICONS_SRCS} ${CMAKE_CURRENT_SOURCE_DIR}/icons/sc-apps-io.github.mirilindo.smartkcalc.svg
                   DESTINATION ${KDE_INSTALL_ICONDIR} )


target_link_libraries(smartkcalc
    Qt6::Core
    Qt6::Widgets
    KF6::ColorScheme
    KF6::CoreAddons
    KF6::ConfigWidgets
    KF6::GuiAddons
    KF6::I18n
    KF6::IconThemes
    KF6::Notifications
    KF6::XmlGui
    KF6::Crash
    knumber
)

set_target_properties(smartkcalc PROPERTIES MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/MacOSXBundleInfo.plist.in)

install(TARGETS smartkcalc  ${KDE_INSTALL_TARGETS_DEFAULT_ARGS} )

########### install files ###############

install( PROGRAMS io.github.mirilindo.smartkcalc.desktop  DESTINATION ${KDE_INSTALL_APPDIR})
install( FILES io.github.mirilindo.smartkcalc.appdata.xml   DESTINATION ${KDE_INSTALL_METAINFODIR})
# Installé sous le nom du fork : /usr/share/config.kcfg/kcalc.kcfg appartient au paquet
# KCalc officiel, que l'on veut pouvoir garder installé à côté (cf. README).
install( FILES kcalc.kcfg  DESTINATION ${KDE_INSTALL_KCFGDIR} RENAME smartkcalc.kcfg)
install( DIRECTORY DESTINATION "${KDE_INSTALL_FULL_DATAROOTDIR}/kglobalaccel" )
install(
    CODE "execute_process(COMMAND \"${CMAKE_COMMAND}\" -E create_symlink \"${KDE_INSTALL_FULL_APPDIR}/io.github.mirilindo.smartkcalc.desktop\" \"\$ENV{DESTDIR}${KDE_INSTALL_FULL_DATAROOTDIR}/kglobalaccel/io.github.mirilindo.smartkcalc.desktop\")"
)

if(BUILD_TESTING)
   add_subdirectory( autotests )
   add_subdirectory( appiumtests )
endif()

# Les catalogues de traduction ne sont PAS installés, et c'est sans perte : le domaine
# i18n reste volontairement "kcalc" (cf. CLAUDE.md), donc l'appli charge tout simplement
# /usr/share/locale/<lang>/LC_MESSAGES/kcalc.mo fourni par le paquet KCalc officiel quand
# il est présent, et retombe sur l'anglais sinon. Les installer ici produirait 78 conflits
# de fichiers pacman avec ce même paquet, pour des fichiers rigoureusement identiques.
# Pour rendre le paquet autonome un jour : renommer le domaine en "smartkcalc"
# (KLocalizedString::setApplicationDomain dans kcalc.cpp) + renommer po/*/kcalc.po,
# puis réactiver la ligne ci-dessous.
# ki18n_install(po)

# Le manuel n'est PAS installé. C'est celui de KCalc amont : il décrit l'ancienne
# disposition du pavé numérique, donc précisément ce que ce fork change — le livrer
# tel quel serait trompeur (même raisonnement que pour les traductions périmées du
# fichier .desktop). Il s'installait en prime dans /usr/share/doc/HTML/*/kcalc/, qui
# appartient au paquet KCalc officiel, ce qui provoquait des conflits de fichiers
# pacman. Pour le réactiver un jour, il faudra d'abord réécrire doc/index.docbook et
# le réinstaller sous un chemin « smartkcalc ».
# if (KF6DocTools_FOUND)
#     kdoctools_install(po)
#     add_subdirectory(doc)
# endif()
kde_configure_git_pre_commit_hook(CHECKS CLANG_FORMAT)

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)
