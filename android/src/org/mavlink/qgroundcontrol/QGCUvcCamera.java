package org.mavlink.qgroundcontrol;

import android.content.Context;
import android.hardware.usb.UsbDevice;
import android.util.Log;

import com.herohan.uvcapp.CameraException;
import com.herohan.uvcapp.CameraHelper;
import com.herohan.uvcapp.ICameraHelper;
import com.serenegiant.usb.IFrameCallback;
import com.serenegiant.usb.Size;
import com.serenegiant.usb.UVCCamera;
import com.serenegiant.utils.UVCUtils;

import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;
import java.util.Locale;

/**
 * Owns the Android USB permission and libuvc lifecycle for QGC's one active Fly View UVC stream.
 * libuvc converts MJPEG/YUY2 into RGBX before the direct buffer is passed to Qt through JNI.
 */
public final class QGCUvcCamera {
    private static final String TAG = QGCUvcCamera.class.getSimpleName();
    private static final String SOURCE_PREFIX = "USB UVC: ";
    private static final int PREFERRED_WIDTH = 1280;
    private static final int PREFERRED_HEIGHT = 720;

    private static CameraHelper s_cameraHelper;
    private static Session s_activeSession;

    private QGCUvcCamera() {
    }

    public static synchronized void initialize(final Context context) {
        if (s_cameraHelper != null) {
            return;
        }

        UVCUtils.init(context.getApplicationContext());
        s_cameraHelper = new CameraHelper();
        s_cameraHelper.setStateCallback(new ICameraHelper.StateCallback() {
            @Override
            public void onAttach(final UsbDevice device) {
                notifyDeviceListChanged();
            }

            @Override
            public void onDeviceOpen(final UsbDevice device, final boolean isFirstOpen) {
                final Session session = activeSessionFor(device);
                if (session == null || s_cameraHelper == null) {
                    return;
                }
                s_cameraHelper.openCamera();
            }

            @Override
            public void onCameraOpen(final UsbDevice device) {
                final Session session = activeSessionFor(device);
                if (session == null || s_cameraHelper == null) {
                    return;
                }

                Size previewSize = selectPreviewSize(s_cameraHelper.getSupportedSizeList());
                if (previewSize != null) {
                    s_cameraHelper.setPreviewSize(previewSize);
                } else {
                    previewSize = s_cameraHelper.getPreviewSize();
                }
                if (previewSize == null || previewSize.width <= 0 || previewSize.height <= 0) {
                    reportCameraError(session.callbackId, "UVC camera opened without a preview size");
                    return;
                }

                session.setFrameSize(previewSize.width, previewSize.height);
                s_cameraHelper.setFrameCallback(session, UVCCamera.PIXEL_FORMAT_RGBX);
                s_cameraHelper.startPreview();
            }

            @Override
            public void onCameraClose(final UsbDevice device) {
                final Session session = activeSessionFor(device);
                if (session != null) {
                    reportCameraError(session.callbackId, "USB UVC camera closed");
                }
            }

            @Override
            public void onDeviceClose(final UsbDevice device) {
                notifyDeviceListChanged();
            }

            @Override
            public void onDetach(final UsbDevice device) {
                final Session session = activeSessionFor(device);
                if (session != null) {
                    reportCameraError(session.callbackId, "USB UVC camera disconnected");
                    s_activeSession = null;
                }
                notifyDeviceListChanged();
            }

            @Override
            public void onCancel(final UsbDevice device) {
                final Session session = activeSessionFor(device);
                if (session != null) {
                    reportCameraError(session.callbackId, "USB UVC permission was denied");
                }
            }

            @Override
            public void onError(final UsbDevice device, final CameraException error) {
                final Session session = activeSessionFor(device);
                if (session != null) {
                    reportCameraError(session.callbackId, error.getMessage());
                }
            }
        });
    }

    public static synchronized String[] sources() {
        final List<UsbDevice> devices = getDevices();
        final String[] sources = new String[devices.size()];
        for (int index = 0; index < devices.size(); ++index) {
            sources[index] = sourceFor(devices.get(index));
        }
        return sources;
    }

    public static synchronized boolean sourceExists(final String source) {
        return findDevice(source) != null;
    }

    public static synchronized void start(final String source, final long callbackId) {
        final UsbDevice device = findDevice(source);
        if (device == null) {
            reportCameraError(callbackId, "Selected USB UVC camera is no longer connected");
            return;
        }
        if (s_cameraHelper == null) {
            reportCameraError(callbackId, "USB UVC camera manager is not initialized");
            return;
        }

        stopActiveSession();
        s_activeSession = new Session(device, callbackId);
        s_cameraHelper.selectDevice(device); // This triggers Android's USB permission dialog when needed.
    }

    public static synchronized void stop(final long callbackId) {
        if (s_activeSession == null || s_activeSession.callbackId != callbackId) {
            return;
        }
        stopActiveSession();
    }

    public static synchronized void release() {
        stopActiveSession();
        if (s_cameraHelper != null) {
            s_cameraHelper.releaseAll();
            s_cameraHelper = null;
        }
    }

    private static void stopActiveSession() {
        if (s_activeSession == null || s_cameraHelper == null) {
            s_activeSession = null;
            return;
        }

        s_cameraHelper.setFrameCallback(null, UVCCamera.PIXEL_FORMAT_RGBX);
        s_cameraHelper.stopPreview();
        s_cameraHelper.closeCamera();
        s_activeSession = null;
    }

    private static Session activeSessionFor(final UsbDevice device) {
        if (s_activeSession == null || device == null || !device.equals(s_activeSession.device)) {
            return null;
        }
        return s_activeSession;
    }

    private static List<UsbDevice> getDevices() {
        if (s_cameraHelper == null) {
            return Collections.emptyList();
        }

        final List<UsbDevice> devices = s_cameraHelper.getDeviceList();
        return devices != null ? new ArrayList<>(devices) : Collections.emptyList();
    }

    private static UsbDevice findDevice(final String source) {
        if (source == null || !source.startsWith(SOURCE_PREFIX)) {
            return null;
        }
        for (final UsbDevice device : getDevices()) {
            if (source.equals(sourceFor(device))) {
                return device;
            }
        }
        return null;
    }

    private static String sourceFor(final UsbDevice device) {
        final String name = device.getProductName() != null ? device.getProductName() : "UVC Camera";
        return String.format(Locale.US, "%s%s (%04x:%04x, %s)", SOURCE_PREFIX, name,
                device.getVendorId(), device.getProductId(), device.getDeviceName());
    }

    private static Size selectPreviewSize(final List<Size> sizes) {
        if (sizes == null || sizes.isEmpty()) {
            return null;
        }

        final List<Size> sortedSizes = new ArrayList<>(sizes);
        Collections.sort(sortedSizes, new Comparator<Size>() {
            @Override
            public int compare(final Size first, final Size second) {
                final long firstPixels = (long) first.width * first.height;
                final long secondPixels = (long) second.width * second.height;
                return Long.compare(secondPixels, firstPixels);
            }
        });

        for (final Size size : sortedSizes) {
            if (size.width <= PREFERRED_WIDTH && size.height <= PREFERRED_HEIGHT) {
                return size;
            }
        }
        return sortedSizes.get(sortedSizes.size() - 1);
    }

    private static void notifyDeviceListChanged() {
        nativeDeviceListChanged();
    }

    private static void reportCameraError(final long callbackId, final String message) {
        Log.w(TAG, message);
        nativeCameraError(callbackId, message != null ? message : "Unknown USB UVC camera error");
    }

    private static native void nativeOnFrame(long callbackId, ByteBuffer frame, int width, int height, int byteCount);
    private static native void nativeDeviceListChanged();
    private static native void nativeCameraError(long callbackId, String message);

    private static final class Session implements IFrameCallback {
        private final UsbDevice device;
        private final long callbackId;
        private volatile int width;
        private volatile int height;

        Session(final UsbDevice device, final long callbackId) {
            this.device = device;
            this.callbackId = callbackId;
        }

        void setFrameSize(final int width, final int height) {
            this.width = width;
            this.height = height;
        }

        @Override
        public void onFrame(final ByteBuffer frame) {
            final int frameWidth = width;
            final int frameHeight = height;
            if (frame == null || frameWidth <= 0 || frameHeight <= 0) {
                return;
            }
            nativeOnFrame(callbackId, frame, frameWidth, frameHeight, frame.remaining());
        }
    }
}
