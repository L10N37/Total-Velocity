QT += core gui widgets
TEMPLATE = app
CONFIG += console c++20
CONFIG -= app_bundle
TARGET = transfer-roundtrip
INCLUDEPATH += ../Velocity ../XboxInternals
HEADERS += ../Velocity/transferworker.h ../Velocity/transferqueuedialog.h
SOURCES += transfer-roundtrip.cpp ../Velocity/transferworker.cpp ../Velocity/transferqueuedialog.cpp
win32 {
    INCLUDEPATH += C:/msys64/ucrt64/include/botan-3
    LIBS += -L$$PWD/../XboxInternals/build/XboxInternals-Win/release -lXboxInternals
} else {
    INCLUDEPATH += /usr/include/botan-3
    LIBS += -L$$PWD/../XboxInternals/build/XboxInternals-Unix/release -lXboxInternals -lbotan-3
}
