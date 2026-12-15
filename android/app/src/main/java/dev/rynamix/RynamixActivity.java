package dev.rynamix;

import android.content.Context;
import android.media.AudioManager;
import android.media.MediaCodecInfo;
import android.media.MediaCodecList;
import android.media.MediaFormat;
import android.os.Build;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;
import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

public final class RynamixActivity extends SDLActivity {
    private static native void setTouchEventAge(long ageMillis);
    private static native void configureAudio(String sampleRate, String framesPerBurst);

    public static String bgaHardwareDecoder(String mime, int profile, int allowP010) {
        if (Build.VERSION.SDK_INT < 29) {
            return null;
        }
        for (MediaCodecInfo info : new MediaCodecList(MediaCodecList.REGULAR_CODECS).getCodecInfos()) {
            if (info.isEncoder() || !info.isHardwareAccelerated()) {
                continue;
            }
            for (String type : info.getSupportedTypes()) {
                if (!mime.equalsIgnoreCase(type)) {
                    continue;
                }
                MediaCodecInfo.CodecCapabilities capabilities = info.getCapabilitiesForType(type);
                boolean highBitDepth = MediaFormat.MIMETYPE_VIDEO_HEVC.equalsIgnoreCase(type) &&
                    (profile == 0 || profile == MediaCodecInfo.CodecProfileLevel.HEVCProfileMain10 ||
                     profile == MediaCodecInfo.CodecProfileLevel.HEVCProfileMain10HDR10 ||
                     profile == MediaCodecInfo.CodecProfileLevel.HEVCProfileMain10HDR10Plus);
                int p010 = 0, nv12 = 0;
                for (int color : capabilities.colorFormats) {
                    if (color == MediaCodecInfo.CodecCapabilities.COLOR_FormatYUVP010) {
                        p010 = color;
                    } else if (color == MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420SemiPlanar) {
                        nv12 = color;
                    }
                }
                int selected = allowP010 == 0
                    ? nv12
                    : (p010 != 0 && (highBitDepth || nv12 == 0) ? p010 : nv12);
                if (selected != 0) {
                    return info.getName() + "\t" + selected;
                }
            }
        }
        return null;
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }

    @Override
    protected String[] getLibraries() {
        return new String[]{"rdnx"};
    }

    @Override
    public void loadLibraries() {
        super.loadLibraries();
        AudioManager audio = getSystemService(AudioManager.class);
        if (audio != null) {
            configureAudio(audio.getProperty(AudioManager.PROPERTY_OUTPUT_SAMPLE_RATE),
                           audio.getProperty(AudioManager.PROPERTY_OUTPUT_FRAMES_PER_BUFFER));
        }
    }

    @Override
    protected SDLSurface createSDLSurface(Context context) {
        return new SDLSurface(context) {
            @Override
            public boolean onTouch(View view, MotionEvent event) {
                setTouchEventAge(Math.max(0, SystemClock.uptimeMillis() - event.getEventTime()));
                try {
                    return super.onTouch(view, event);
                } finally {
                    setTouchEventAge(-1);
                }
            }
        };
    }
}
