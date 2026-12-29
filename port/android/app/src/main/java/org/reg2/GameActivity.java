package org.reg2;

import android.content.pm.ApplicationInfo;
import android.hardware.display.DisplayManager; // reG2-3D
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.os.Build;
import android.os.Bundle;
import android.system.ErrnoException;
import android.system.Os;
import android.util.Log;
import android.view.Display;
import android.view.WindowManager;
import org.libsdl.app.SDLActivity;

// The game: SDL's activity, running the setup and then the game (android/jni/start.cpp). The setup asks for the
// player's GTA2 on the first start, and again from the app's "Import GTA2 files" shortcut.
public class GameActivity extends SDLActivity {
    // SDL's thread runs libreg2start.so, the setup, which then loads the game's libmain.so: the game's global
    // constructors call SDL, whose Java side is only set up after the libraries listed here are loaded.
    @Override
    protected String[] getLibraries() {
        return new String[] {"SDL3"};
    }

    @Override
    protected String getMainSharedObject() {
        return getApplicationInfo().nativeLibraryDir + "/libreg2start.so";
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        if ("org.reg2.action.SETUP".equals(getIntent().getAction())) {
            setEnv("REG2_SETUP", "1");
        }
        // Debug builds: am start ... --es env.GTA2GL_STATS 120 sets the game's diagnostic variables (port/README.md).
        Bundle extras = getIntent().getExtras();
        if (extras != null && (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0) {
            for (String key : extras.keySet()) {
                if (key.startsWith("env.") && extras.getString(key) != null) {
                    setEnv(key.substring(4), extras.getString(key));
                }
            }
        }
        // reG2-3D: any build: NAME=VALUE lines of env.txt in the app's own storage (Android/data/<package>/files/env.txt,
        // written over adb) set the game's diagnostic variables, so a release build can be measured on a phone.
        readEnvFile();
        super.onCreate(savedInstanceState);
        // reG2-3D: the refresh rate follows FRAME LIMIT
        ((DisplayManager) getSystemService(DISPLAY_SERVICE)).registerDisplayListener(mDisplayListener, null);
        preferRefresh();
    }

    // reG2-3D: see onCreate.
    private void readEnvFile() {
        java.io.File dir = getExternalFilesDir(null);
        java.io.File file = dir == null ? null : new java.io.File(dir, "env.txt");
        if (file == null || !file.isFile()) {
            return;
        }
        try (java.io.BufferedReader reader = new java.io.BufferedReader(new java.io.FileReader(file))) {
            String line;
            while ((line = reader.readLine()) != null) {
                line = line.trim();
                int eq = line.indexOf('=');
                if (eq > 0 && !line.startsWith("#")) {
                    setEnv(line.substring(0, eq).trim(), line.substring(eq + 1).trim());
                    Log.i("reG2", "env.txt: " + line);
                }
            }
        } catch (java.io.IOException e) {
            Log.e("reG2", "env.txt: " + e);
        }
    }

    private static void setEnv(String name, String value) {
        try {
            Os.setenv(name, value, true);
        } catch (ErrnoException e) {
            Log.e("reG2", name + ": " + e);
        }
    }

    // reG2-3D: the display mode that suits FRAME LIMIT (RefreshPick), at the display's current size. A phone's default until
    // the game says its own.
    private int mFrameLimit = 60;
    private int mAskedMode;

    private Display gameDisplay() {
        return Build.VERSION.SDK_INT >= 30 ? getDisplay() : getWindowManager().getDefaultDisplay();
    }

    // reG2-3D: called by the game (compat/src/main.cpp) from its own thread, at its start and with each change of the
    // setting. 0: the screen's own rate.
    public void setFrameLimit(int limit) {
        runOnUiThread(() -> {
            mFrameLimit = limit;
            mGameAsked = true;
            mAskedMode = 0; // ask, and log, for each limit
            preferRefresh();
            reportRefresh();
        });
    }

    private void preferRefresh() {
        Display display = gameDisplay();
        if (display == null) {
            return;
        }
        Display.Mode current = display.getMode();
        java.util.ArrayList<Display.Mode> modes = new java.util.ArrayList<>();
        for (Display.Mode m : display.getSupportedModes()) {
            if (m.getPhysicalWidth() == current.getPhysicalWidth() && m.getPhysicalHeight() == current.getPhysicalHeight()) {
                modes.add(m);
            }
        }
        float[] rates = new float[modes.size()];
        for (int i = 0; i < rates.length; i++) {
            rates[i] = modes.get(i).getRefreshRate();
        }
        int pick = RefreshPick.pick(rates, mFrameLimit);
        if (pick < 0 || modes.get(pick).getModeId() == mAskedMode) {
            return;
        }
        mAskedMode = modes.get(pick).getModeId();
        Log.i("reG2", "display mode: frame limit " + (mFrameLimit == 0 ? "SCREEN" : mFrameLimit) + ", rates "
                + java.util.Arrays.toString(rates) + " -> " + rates[pick] + " Hz (now " + current.getRefreshRate() + ")");
        WindowManager.LayoutParams params = getWindow().getAttributes();
        params.preferredDisplayModeId = mAskedMode;
        getWindow().setAttributes(params);
    }

    // reG2-3D: the rate the screen really runs at: the mode asked for comes a moment later, or never (battery saver). SDL
    // reads the rate only when the surface changes its size, which a change of the rate alone does not bring. The mode's
    // rate, not getRefreshRate(): from Android 14 on that one follows what the app draws, 45 on a 90 Hz screen.
    private float mReportedRate;
    private boolean mGameAsked; // the game runs, so nativeRefreshRate is there

    private void reportRefresh() {
        Display display = gameDisplay();
        if (display == null || !mGameAsked) {
            return;
        }
        float rate = display.getMode().getRefreshRate();
        if (rate == mReportedRate) {
            return;
        }
        mReportedRate = rate;
        Log.i("reG2", "display mode: the screen runs at " + rate + " Hz");
        try {
            nativeRefreshRate(rate);
        } catch (UnsatisfiedLinkError e) {
            Log.e("reG2", "nativeRefreshRate: " + e); // SDL's rate is used
        }
    }

    // Registered by the game (compat/src/main.cpp).
    private static native void nativeRefreshRate(float hz);

    private final DisplayManager.DisplayListener mDisplayListener = new DisplayManager.DisplayListener() {
        @Override
        public void onDisplayAdded(int id) {
        }

        @Override
        public void onDisplayRemoved(int id) {
        }

        @Override
        public void onDisplayChanged(int id) {
            Display display = gameDisplay();
            if (display != null && display.getDisplayId() == id) {
                preferRefresh(); // another size has modes of its own
                reportRefresh();
            }
        }
    };

    // The sound's focus while in front: a call or another app's audio takes it, and the game's sound waits
    // (compat/src/window.cpp, which also pauses a solo game). Ducking for a notification is left to the system.
    private AudioFocusRequest mAudioFocus;

    @Override
    protected void onResume() {
        super.onResume();
        requestAudioFocus();
    }

    // Also back from the shade, where another app's audio may have been started for good (AUDIOFOCUS_LOSS).
    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            requestAudioFocus();
        }
    }

    private void requestAudioFocus() {
        if (mAudioFocus == null) {
            AudioAttributes attributes = new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME)
                    .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build();
            mAudioFocus = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN).setAudioAttributes(attributes)
                    .setOnAudioFocusChangeListener(change -> {
                        if (change == AudioManager.AUDIOFOCUS_GAIN) {
                            audioFocus(true);
                        } else if (change == AudioManager.AUDIOFOCUS_LOSS || change == AudioManager.AUDIOFOCUS_LOSS_TRANSIENT) {
                            audioFocus(false);
                        }
                    }).build();
        }
        AudioManager audio = (AudioManager) getSystemService(AUDIO_SERVICE);
        audioFocus(audio.requestAudioFocus(mAudioFocus) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED);
    }

    @Override
    protected void onPause() {
        super.onPause();
        if (mAudioFocus != null) {
            ((AudioManager) getSystemService(AUDIO_SERVICE)).abandonAudioFocusRequest(mAudioFocus);
        }
    }

    // Registered by the game (compat/src/main.cpp): before it runs, the setup has no sound to pause.
    private static native void nativeAudioFocus(boolean has);

    private static void audioFocus(boolean has) {
        try {
            nativeAudioFocus(has);
        } catch (UnsatisfiedLinkError e) {
            // the game isn't loaded yet
        }
    }

    // The game quit, the player closed the app, or the system took the activity away in the background: the process ends
    // with it, so the next start loads the game afresh. reG2-3D (docs-3d/UPSTREAM-3D.md): in every case, as SDL ends a
    // process it finds with a game already run, and that next start closed at once; and by a kill, since System.exit
    // runs the game's destructors under its thread. The game has written its files by then (main.cpp).
    @Override
    protected void onDestroy() {
        super.onDestroy();
        ((DisplayManager) getSystemService(DISPLAY_SERVICE)).unregisterDisplayListener(mDisplayListener); // reG2-3D
        int pid = android.os.Process.myPid();
        if (isChangingConfigurations()) {
            // The system is about to make the activity again, in front of the player: the game opens anew by itself.
            startActivity(new android.content.Intent(this, RestartActivity.class)
                    .putExtra(RestartActivity.EXTRA_PID, pid).addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK));
        }
        android.os.Process.killProcess(pid);
    }
}
