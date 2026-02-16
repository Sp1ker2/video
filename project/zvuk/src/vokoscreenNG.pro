#-------------------------------------------------
#
# Minimal Recorder based on vokoscreenNG
# Screen + System Audio + Mic, hourly segments, S3 upload
#
#-------------------------------------------------

equals(QT_MAJOR_VERSION, 6):!lessThan(QT_MINOR_VERSION, 6) {
   # OK
} else {
    message("Cannot use Qt $${QT_VERSION}")
    error( "Need minimum Qt 6.6" )
}

QT += core gui widgets network

TARGET = Recorder
TEMPLATE = app

CONFIG += c++17

SOURCES += main.cpp \
           mainwindow.cpp \
           global.cpp \
           ConfigManager.cpp \
           AuthManager.cpp \
           RecorderEngine.cpp \
           S3Uploader.cpp

HEADERS += mainwindow.h \
           global.h \
           ConfigManager.h \
           AuthManager.h \
           RecorderEngine.h \
           S3Uploader.h

RESOURCES += screencast.qrc

# GStreamer Windows
# RC_ICONS disabled - windres breaks on non-ASCII paths
# win32:RC_ICONS = vokoscreenNG.ico
win32:GStreamerDir = "C:/Program Files/gstreamer/1.0/mingw_x86_64"
win32:INCLUDEPATH += $${GStreamerDir}/include/gstreamer-1.0
win32:INCLUDEPATH += $${GStreamerDir}/include/glib-2.0
win32:INCLUDEPATH += $${GStreamerDir}/lib/glib-2.0/include
win32:INCLUDEPATH += $${GStreamerDir}/include
win32:LIBS += -L"$${GStreamerDir}/lib"
win32:LIBS += -lgstreamer-1.0 -lgstvideo-1.0 -lgstpbutils-1.0 -lglib-2.0 -lgobject-2.0

# GStreamer Linux (if needed later)
unix:CONFIG += link_pkgconfig
unix:PKGCONFIG += gstreamer-1.0
unix:PKGCONFIG += gstreamer-video-1.0
unix:PKGCONFIG += gstreamer-pbutils-1.0
unix:PKGCONFIG += glib-2.0

# Clean target
QMAKE_CLEAN += $$TARGET */*~
