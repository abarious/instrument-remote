QT       += core gui network serialport

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    communication/gpib_interface.cpp \
    communication/instrument_interface.cpp \
    communication/network_interface.cpp \
    communication/serialport.cpp \
    devices/instrument_driver.cpp \
    main.cpp \
    mainwindow.cpp

HEADERS += \
    common/common.h \
    communication/gpib_interface.h \
    communication/instrument_interface.h \
    communication/io_result.h \
    communication/network_interface.h \
    communication/serialport.h \
    devices/instrument_driver.h \
    mainwindow.h

FORMS += \
    mainwindow.ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
