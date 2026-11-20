package dev.rynamix;

import android.content.Context;
import android.media.AudioManager;
import android.os.SystemClock;
import android.view.MotionEvent;
import android.view.View;
import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

public final class RynamixActivity extends SDLActivity {
    private static native void setTouchEventAge(long ageMillis);
    private static native void configureAudio(String sampleRate, String framesPerBurst);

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
