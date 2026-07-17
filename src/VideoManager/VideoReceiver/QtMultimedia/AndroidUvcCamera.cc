#include "AndroidUvcCamera.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <iterator>

#include <QtCore/QHash>
#include <QtCore/QMetaObject>
#include <QtCore/QMutex>
#include <QtCore/QMutexLocker>
#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>

#if defined(Q_OS_ANDROID)
#include <QtCore/QJniEnvironment>
#include <QtCore/QJniObject>
#endif

#include "QGCLoggingCategory.h"
#include "UVCReceiver.h"

QGC_LOGGING_CATEGORY(AndroidUvcCameraLog, "Video.AndroidUvcCamera")

namespace {

constexpr auto kJavaClassName = "org/mavlink/qgroundcontrol/QGCUvcCamera";
constexpr auto kSourcePrefix = "USB UVC: ";

#if defined(Q_OS_ANDROID)
QMutex s_callbackMutex;
QHash<quintptr, QPointer<AndroidUvcCamera>> s_callbacks;
std::atomic<quintptr> s_nextCallbackId = 1;

void startCamera(const QString &deviceId, quintptr callbackId)
{
    const QJniObject jDeviceId = QJniObject::fromString(deviceId);
    QJniObject::callStaticMethod<void>(
        kJavaClassName, "start", "(Ljava/lang/String;J)V", jDeviceId.object<jstring>(), static_cast<jlong>(callbackId));

    QJniEnvironment env;
    if (env.checkAndClearExceptions()) {
        qCWarning(AndroidUvcCameraLog) << "Failed to start USB UVC camera:" << deviceId;
    }
}

void stopCamera(quintptr callbackId)
{
    QJniObject::callStaticMethod<void>(kJavaClassName, "stop", "(J)V", static_cast<jlong>(callbackId));

    QJniEnvironment env;
    if (env.checkAndClearExceptions()) {
        qCWarning(AndroidUvcCameraLog) << "Failed to stop USB UVC camera";
    }
}

QPointer<AndroidUvcCamera> findCallback(quintptr callbackId)
{
    QMutexLocker locker(&s_callbackMutex);
    return s_callbacks.value(callbackId);
}

void removeCallback(quintptr callbackId)
{
    QMutexLocker locker(&s_callbackMutex);
    s_callbacks.remove(callbackId);
}

void nativeOnFrame(JNIEnv *env, jclass, jlong callbackId, jobject buffer, jint width, jint height, jint byteCount)
{
    if (!env || !buffer || (width <= 0) || (height <= 0) || (byteCount <= 0)) {
        return;
    }

    constexpr int bytesPerPixel = 4;
    const qint64 rowBytes = static_cast<qint64>(width) * bytesPerPixel;
    const qint64 requiredBytes = rowBytes * height;
    if ((rowBytes <= 0) || (requiredBytes > byteCount)) {
        qCWarning(AndroidUvcCameraLog) << "Discarding malformed USB UVC frame:" << width << "x" << height
                                      << "bytes:" << byteCount;
        return;
    }

    const auto *source = static_cast<const uchar *>(env->GetDirectBufferAddress(buffer));
    const jlong capacity = env->GetDirectBufferCapacity(buffer);
    if (!source || (capacity < requiredBytes)) {
        qCWarning(AndroidUvcCameraLog) << "USB UVC callback did not provide a complete direct buffer";
        return;
    }

    QPointer<AndroidUvcCamera> target = findCallback(static_cast<quintptr>(callbackId));
    if (!target) {
        return;
    }

    const QVideoFrameFormat format(QSize(width, height), QVideoFrameFormat::Format_RGBA8888);
    QVideoFrame frame(format);
    if (!frame.map(QVideoFrame::WriteOnly)) {
        qCWarning(AndroidUvcCameraLog) << "Unable to map USB UVC video frame";
        return;
    }

    const int destinationStride = frame.bytesPerLine(0);
    if (destinationStride < rowBytes) {
        frame.unmap();
        qCWarning(AndroidUvcCameraLog) << "Unexpected USB UVC destination stride:" << destinationStride;
        return;
    }

    uchar *destination = frame.bits(0);
    for (int row = 0; row < height; ++row) {
        std::memcpy(destination + (static_cast<qint64>(row) * destinationStride), source + (row * rowBytes), rowBytes);
    }
    frame.unmap();

    (void) QMetaObject::invokeMethod(
        target,
        [target, frame]() {
            if (target) {
                target->submitFrame(frame);
            }
        },
        Qt::QueuedConnection);
}

void nativeDeviceListChanged(JNIEnv *, jclass)
{
    UVCReceiver::notifyAndroidDeviceListChanged();
}

void nativeCameraError(JNIEnv *, jclass, jlong callbackId, jstring message)
{
    const QString error = message ? QJniObject(message).toString() : QStringLiteral("Unknown USB UVC error");
    qCWarning(AndroidUvcCameraLog) << "USB UVC camera error for callback" << callbackId << ":" << error;
}
#endif

} // namespace

AndroidUvcCamera::AndroidUvcCamera(QObject *parent)
    : QObject(parent)
{
#if defined(Q_OS_ANDROID)
    _callbackId = s_nextCallbackId.fetch_add(1, std::memory_order_relaxed);
#endif
}

AndroidUvcCamera::~AndroidUvcCamera()
{
    setActive(false);
}

bool AndroidUvcCamera::available()
{
#if defined(Q_OS_ANDROID)
    return !sourceList().isEmpty();
#else
    return false;
#endif
}

bool AndroidUvcCamera::isSource(const QString &source)
{
    return source.startsWith(QLatin1StringView(kSourcePrefix));
}

QString AndroidUvcCamera::sourceIdentity(const QString &source)
{
    static const QRegularExpression sourcePattern(
        QStringLiteral(R"(^USB UVC: (.+) \(([0-9a-fA-F]{4}):([0-9a-fA-F]{4}), .+\)$)"));

    const QRegularExpressionMatch match = sourcePattern.match(source);
    if (!match.hasMatch()) {
        return {};
    }

    return QStringLiteral("%1|%2:%3")
        .arg(match.captured(1).trimmed(), match.captured(2).toLower(), match.captured(3).toLower());
}

bool AndroidUvcCamera::sourceExists(const QString &source)
{
#if defined(Q_OS_ANDROID)
    if (!isSource(source)) {
        return false;
    }

    const QJniObject jSource = QJniObject::fromString(source);
    const jboolean result = QJniObject::callStaticMethod<jboolean>(
        kJavaClassName, "sourceExists", "(Ljava/lang/String;)Z", jSource.object<jstring>());

    QJniEnvironment env;
    if (env.checkAndClearExceptions()) {
        qCWarning(AndroidUvcCameraLog) << "Failed to enumerate USB UVC camera:" << source;
        return false;
    }

    return result;
#else
    Q_UNUSED(source)
    return false;
#endif
}

QStringList AndroidUvcCamera::sourceList()
{
#if defined(Q_OS_ANDROID)
    QStringList result;
    const QJniObject array = QJniObject::callStaticObjectMethod(kJavaClassName, "sources", "()[Ljava/lang/String;");

    QJniEnvironment env;
    if (env.checkAndClearExceptions() || !array.isValid()) {
        return result;
    }

    const auto sourceArray = static_cast<jobjectArray>(array.object<jobject>());
    const jsize size = env->GetArrayLength(sourceArray);
    for (jsize index = 0; index < size; ++index) {
        const auto source = static_cast<jstring>(env->GetObjectArrayElement(sourceArray, index));
        if (source) {
            result.append(QJniObject(source).toString());
            env->DeleteLocalRef(source);
        }
    }
    if (env.checkAndClearExceptions()) {
        result.clear();
    }
    return result;
#else
    return {};
#endif
}

void AndroidUvcCamera::setNativeMethods()
{
#if defined(Q_OS_ANDROID)
    const JNINativeMethod methods[] = {
        {"nativeOnFrame", "(JLjava/nio/ByteBuffer;III)V", reinterpret_cast<void *>(nativeOnFrame)},
        {"nativeDeviceListChanged", "()V", reinterpret_cast<void *>(nativeDeviceListChanged)},
        {"nativeCameraError", "(JLjava/lang/String;)V", reinterpret_cast<void *>(nativeCameraError)},
    };

    QJniEnvironment env;
    if (!env.registerNativeMethods(kJavaClassName, methods, std::size(methods))) {
        qCWarning(AndroidUvcCameraLog) << "Failed to register USB UVC JNI methods";
    }
#endif
}

void AndroidUvcCamera::setActive(bool active)
{
    if (_active == active) {
        return;
    }

    _active = active;
    _updateStreaming();
    emit activeChanged();
}

void AndroidUvcCamera::setDeviceId(const QString &deviceId)
{
    if (_deviceId == deviceId) {
        return;
    }

    const bool restart = _active;
    if (restart) {
        setActive(false);
    }
    _deviceId = deviceId;
    emit deviceIdChanged();
    if (restart) {
        setActive(true);
    }
}

void AndroidUvcCamera::setVideoSink(QVideoSink *videoSink)
{
    if (_videoSink == videoSink) {
        return;
    }

    _videoSink = videoSink;
    emit videoSinkChanged();
    _updateStreaming();
}

void AndroidUvcCamera::_updateStreaming()
{
#if defined(Q_OS_ANDROID)
    if (_active && _videoSink && sourceExists(_deviceId)) {
        {
            QMutexLocker locker(&s_callbackMutex);
            s_callbacks.insert(_callbackId, this);
        }
        startCamera(_deviceId, _callbackId);
    } else {
        removeCallback(_callbackId);
        stopCamera(_callbackId);
    }
#endif
}

void AndroidUvcCamera::submitFrame(const QVideoFrame &frame)
{
    if (!_active || !_videoSink || !frame.isValid()) {
        return;
    }

    const QSize size = frame.surfaceFormat().frameSize();
    if (_videoSize != size) {
        _videoSize = size;
        emit videoSizeChanged();
    }
    _videoSink->setVideoFrame(frame);
}
