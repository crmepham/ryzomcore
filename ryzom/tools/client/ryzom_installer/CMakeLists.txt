FILE(GLOB SRC src/*.cpp src/*.h res/*.rc)
FILE(GLOB CLIENT_INSTALL_HDR src/*.h)
FILE(GLOB CLIENT_INSTALL_UIS ui/*.ui)
FILE(GLOB CLIENT_INSTALL_BASE_TRANS translations/qtbase*.ts)
FILE(GLOB CLIENT_INSTALL_TRANS translations/ryzom_installer_*.ts)
FILE(GLOB CLIENT_INSTALL_RCS res/*.qrc)

CONFIGURE_FILE(translations/translations.qrc ${CMAKE_CURRENT_BINARY_DIR}/translations.qrc COPYONLY)
LIST(APPEND CLIENT_INSTALL_RCS ${CMAKE_CURRENT_BINARY_DIR}/translations.qrc)

#  uncomment this line if you want to update original translations
#  QT5_CREATE_TRANSLATION(CLIENT_INSTALL_Q ${CLIENT_INSTALL_UIS} ${SRC} ${CLIENT_INSTALL_TRANS} OPTIONS -I ${CMAKE_CURRENT_SOURCE_DIR})
# Qt 5 or Qt 6 (Qt 6 is needed for TLS in a static build: the static Qt 5 externals have no TLS backend)
IF(TARGET Qt6::Core)
  QT6_ADD_TRANSLATION(CLIENT_INSTALL_QM ${CLIENT_INSTALL_TRANS} ${CLIENT_INSTALL_BASE_TRANS})
ELSE()
  QT5_ADD_TRANSLATION(CLIENT_INSTALL_QM ${CLIENT_INSTALL_TRANS} ${CLIENT_INSTALL_BASE_TRANS})
ENDIF()
qt_add_resources(CLIENT_INSTALL_RC_SRCS ${CLIENT_INSTALL_RCS})
qt_wrap_cpp(CLIENT_INSTALL_MOC_SRC ${CLIENT_INSTALL_HDR})
qt_wrap_ui(CLIENT_INSTALL_UI_HDRS ${CLIENT_INSTALL_UIS})

SOURCE_GROUP("Source" FILES ${SRC})
SOURCE_GROUP("Resources" FILES ${CLIENT_INSTALL_RCS})
SOURCE_GROUP("Forms" FILES ${CLIENT_INSTALL_UIS})
SOURCE_GROUP("Generated Files" FILES ${CLIENT_INSTALL_UI_HDRS} ${CLIENT_INSTALL_MOC_SRC} ${CLIENT_INSTALL_RC_SRCS})
SOURCE_GROUP("Translation Files" FILES ${CLIENT_INSTALL_TRANS} ${CLIENT_INSTALL_BASE_TRANS})

# on Mac, create a .app Bundle
if(APPLE)
  SET(MACOSX_BUNDLE_INFO_STRING "Ryzom Installer")
  SET(MACOSX_BUNDLE_ICON_FILE "ryzom.icns")
  SET(MACOSX_BUNDLE_GUI_IDENTIFIER "com.winchgate.RyzomInstaller")
  SET(MACOSX_BUNDLE_LONG_VERSION_STRING ${RYZOM_VERSION})
  SET(MACOSX_BUNDLE_BUNDLE_NAME "Ryzom Installer")
  SET(MACOSX_BUNDLE_SHORT_VERSION_STRING ${RYZOM_VERSION})
  SET(MACOSX_BUNDLE_BUNDLE_VERSION "1.0")
  SET(MACOSX_BUNDLE_COPYRIGHT ${COPYRIGHT})
  SET(RYZOM_OUTPUT_DIR ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${MACOSX_BUNDLE_BUNDLE_NAME}.app)
  SET(RYZOM_CONTENTS_DIR ${RYZOM_OUTPUT_DIR}/Contents)
  SET(RYZOM_RESOURCES_DIR ${RYZOM_CONTENTS_DIR}/Resources)
  SET(MAC_RESOURCES_DIR ${CMAKE_SOURCE_DIR}/ryzom/client/macosx)
ENDIF()

ADD_EXECUTABLE(ryzom_installer_qt WIN32 MACOSX_BUNDLE ${SRC} ${CLIENT_INSTALL_MOC_SRC} ${CLIENT_INSTALL_UI_HDRS} ${CLIENT_INSTALL_RC_SRCS} ${CLIENT_INSTALL_TRANS} ${CLIENT_INSTALL_BASE_TRANS} ${CLIENT_INSTALL_QM})

# Each build of the installer can have its own version (RYZOM_VERSION with the last number replaced), which the installer needs
# to tell that a newer installer is published/installed. Empty: RYZOM_VERSION as it is.
SET(RYZOM_INSTALLER_BUILD_NUMBER "" CACHE STRING "Last number of the version of this installer, it has to grow with every build that is published")
IF(RYZOM_INSTALLER_BUILD_NUMBER)
  SET_SOURCE_FILES_PROPERTIES(${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp PROPERTIES COMPILE_DEFINITIONS RYZOM_INSTALLER_BUILD_NUMBER=${RYZOM_INSTALLER_BUILD_NUMBER})
ENDIF()

# moc, uic and rcc are run by the QT5_* macros above, CMAKE_AUTOMOC/AUTOUIC/AUTORCC (FindHelpers.cmake) would run them a second time
SET_TARGET_PROPERTIES(ryzom_installer_qt PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

TARGET_INCLUDE_DIRECTORIES(ryzom_installer_qt PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_CURRENT_BINARY_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR})
TARGET_INCLUDE_DIRECTORIES(ryzom_installer_qt PRIVATE ${CMAKE_SOURCE_DIR}/nel/3rdparty/seven_zip ${ZLIB_INCLUDE_DIR})

IF(APPLE)
  SET_TARGET_PROPERTIES(ryzom_installer_qt PROPERTIES OUTPUT_NAME ${MACOSX_BUNDLE_BUNDLE_NAME})
  SET_TARGET_PROPERTIES(ryzom_installer_qt PROPERTIES MACOSX_BUNDLE_INFO_PLIST ${MAC_RESOURCES_DIR}/Info.plist)
  ADD_CUSTOM_COMMAND(TARGET ryzom_installer_qt PRE_BUILD COMMAND mkdir -p ${RYZOM_RESOURCES_DIR})
  ADD_CUSTOM_COMMAND(TARGET ryzom_installer_qt POST_BUILD COMMAND cp ARGS -p ${MAC_RESOURCES_DIR}/PkgInfo ${RYZOM_CONTENTS_DIR})
  ADD_CUSTOM_COMMAND(TARGET ryzom_installer_qt POST_BUILD COMMAND cp ARGS -p ${MAC_RESOURCES_DIR}/ryzom.icns ${RYZOM_RESOURCES_DIR})

  IF(CODESIGN_ALLOCATE AND APPLE_CERTIFICATE)
    ADD_CUSTOM_COMMAND(TARGET ryzom_installer_qt POST_BUILD COMMAND CODESIGN_ALLOCATE=${CODESIGN_ALLOCATE} codesign -fs "${APPLE_CERTIFICATE}" "${RYZOM_OUTPUT_DIR}" COMMENT "Signing Ryzom Installer bundle...")
  ENDIF()
ENDIF()

NL_DEFAULT_PROPS(ryzom_installer_qt "Ryzom, Tools: Ryzom Installer" )
NL_ADD_RUNTIME_FLAGS(ryzom_installer_qt)
NL_ADD_LIB_SUFFIX(ryzom_installer_qt)
TARGET_LINK_LIBRARIES(ryzom_installer_qt
        PRIVATE
        NeL::misc
        NeL::sevenzip
        Qt::Core
        Qt::Gui
        Qt::Network
        Qt::Widgets
)

IF(WIN32)
  TARGET_LINK_LIBRARIES(ryzom_installer_qt
          PRIVATE
          NeL::misc
          ${WINSDK_LIBRARY_DIR}/Version.lib
  )
  IF(NOT TARGET Qt6::Core)
    FIND_PACKAGE(Qt5WinExtras)
    TARGET_LINK_LIBRARIES(ryzom_installer_qt PRIVATE Qt::WinExtras)
  ENDIF()
ENDIF()

IF(TARGET Qt6::Core)
  FIND_PACKAGE(Qt6 REQUIRED COMPONENTS Core5Compat Concurrent)
  TARGET_LINK_LIBRARIES(ryzom_installer_qt PRIVATE Qt6::Core5Compat Qt6::Concurrent)

  IF(QT_STATIC)
    # static Qt: the plugins are linked and imported here (Qt 6 generates the import code). Windows has no OpenSSL
    # in the installer: https goes through the native TLS backend (schannel), without it QNetworkAccessManager can't do https
    # NeL (nelmisc) links the external libpng and static Qt 6 brings its own copy: the same symbols twice,
    # one of the two serves both (the linker takes the import library of libpng16.dll, which is shipped with the installer)
    IF(MSVC)
      TARGET_LINK_OPTIONS(ryzom_installer_qt PRIVATE /FORCE:MULTIPLE)
    ENDIF()

    TARGET_LINK_LIBRARIES(ryzom_installer_qt PRIVATE Qt6::QWindowsIntegrationPlugin Qt6::QICOPlugin Qt6::QSchannelBackendPlugin Qt6::QTlsBackendCertOnlyPlugin)
  ENDIF()
ENDIF()

IF(WITH_PCH)
  target_precompile_headers(ryzom_installer_qt PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/stdpch.hp)
ENDIF()

INSTALL(TARGETS ryzom_installer_qt RUNTIME DESTINATION ${RYZOM_GAMES_PREFIX} COMPONENT client BUNDLE DESTINATION /Applications)
