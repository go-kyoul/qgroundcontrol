#pragma once

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QSize>
#include <QtMultimedia/QVideoFrame>
#include <QtMultimedia/QVideoSink>
#include <QtQmlIntegration/QtQmlIntegration>

class AndroidUvcCamera : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QString deviceId READ deviceId WRITE setDeviceId NOTIFY deviceIdChanged)
    Q_PROPERTY(QVideoSink *videoSink READ videoSink WRITE setVideoSink NOTIFY videoSinkChanged)
    Q_PROPERTY(QSize videoSize READ videoSize NOTIFY videoSizeChanged)

public:
    explicit AndroidUvcCamera(QObject *parent = nullptr);
    ~AndroidUvcCamera() override;

    static bool available();
    static bool isSource(const QString &source);
    static QString sourceIdentity(const QString &source);
    static bool sourceExists(const QString &source);
    static QStringList sourceList();
    static void setNativeMethods();

    bool active() const { return _active; }
    void setActive(bool active);

    QString deviceId() const { return _deviceId; }
    void setDeviceId(const QString &deviceId);

    QVideoSink *videoSink() const { return _videoSink.data(); }
    void setVideoSink(QVideoSink *videoSink);

    QSize videoSize() const { return _videoSize; }
    void submitFrame(const QVideoFrame &frame);

signals:
    void activeChanged();
    void deviceIdChanged();
    void videoSinkChanged();
    void videoSizeChanged();

private:
    void _updateStreaming();

    bool _active = false;
    QString _deviceId;
    QPointer<QVideoSink> _videoSink;
    QSize _videoSize;
    quintptr _callbackId = 0;
};
