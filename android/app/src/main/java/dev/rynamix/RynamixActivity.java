package dev.rynamix;

import org.libsdl.app.SDLActivity;

public final class RynamixActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[]{"rdnx"};
    }
}
