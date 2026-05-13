QT       += core network
QT       -= gui

CONFIG   += c++17 console
CONFIG   -= app_bundle

TARGET   = QtMCPBuildServer
TEMPLATE = app

INCLUDEPATH += \
    include

SOURCES += \
    src/main.cpp \
    src/QMCPServer.cpp \
    src/ServerConfig.cpp \
    src/ProcessRunner.cpp \
    src/BuildToolHandler.cpp \
    src/DeployToolHandler.cpp \
    src/BuildMCPServer.cpp

HEADERS += \
    include/ServerConfig.h \
    include/ProcessRunner.h \
    include/BuildToolHandler.h \
    include/DeployToolHandler.h \
    include/BuildMCPServer.h \
    include/QMCPServer.h
