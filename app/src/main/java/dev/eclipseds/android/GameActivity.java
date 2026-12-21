package dev.eclipseds.android;

import android.app.GameManager;
import android.app.GameState;
import android.content.Context;
import android.content.SharedPreferences;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.PowerManager;
import android.util.Log;
import android.view.Display;
import android.view.Surface;
import android.view.SurfaceHolder;
import java.io.File;
import java.util.ArrayList;
import java.util.List;
import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLSurface;

public class GameActivity extends SDLActivity implements DisplayManager.DisplayListener {
    private static final String TAG = "EclipseDS";

    private final java.util.Set<Integer> assignedBackPresses = new java.util.HashSet<>();
    private final Handler mainHandler = new Handler(Looper.getMainLooper());
    private volatile String displayRequest = "not requested";
    private volatile String gamePolicy = "not queried";
    private TouchControlsView touchControls;
    private DisplayManager displayManager;
    private ScreenSetupStore.Config screenSetup = ScreenSetupStore.Config.defaults();
    private CompanionPresentation companionPresentation;
    private boolean displayListenerRegistered;
    private boolean activityResumed;

    private SharedPreferences settings() { return getSharedPreferences("settings", MODE_PRIVATE); }

    @Override protected SDLSurface createSDLSurface(Context context) {
        return new SDLSurface(context) {
            @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
                // Set before SDL starts its native thread, and again when the
                // surface is recreated. This is a display hint, not a CPU lock.
                if (Build.VERSION.SDK_INT >= 30 && settings().getBoolean("match_display_rate", false)) {
                    float rate = "30".equals(settings().getString("frame_rate", "60")) ? 30f : 60f;
                    try {
                        holder.getSurface().setFrameRate(rate, Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE);
                        displayRequest = "requested " + rate + " FPS";
                    } catch (RuntimeException e) { displayRequest = "rejected: " + e.getClass().getSimpleName(); }
                } else displayRequest = Build.VERSION.SDK_INT < 30 ? "unavailable" : "disabled";
                super.surfaceChanged(holder, format, width, height);
            }
        };
    }

    private void reportGamePolicy(boolean playing) {
        if (Build.VERSION.SDK_INT < 31) { gamePolicy = "GameManager unavailable"; return; }
        try {
            GameManager manager = getSystemService(GameManager.class);
            if (manager == null) { gamePolicy = "GameManager unavailable"; return; }
            int mode = manager.getGameMode();
            String name = mode == GameManager.GAME_MODE_PERFORMANCE ? "performance"
                : mode == GameManager.GAME_MODE_BATTERY ? "battery"
                : mode == GameManager.GAME_MODE_STANDARD ? "standard" : "unsupported";
            String state = "unavailable";
            if (Build.VERSION.SDK_INT >= 33) {
                // Sunshine is pausable; do not claim uninterruptible network
                // play or permanent loading to obtain an inappropriate boost.
                manager.setGameState(new GameState(false,
                    playing ? GameState.MODE_GAMEPLAY_INTERRUPTIBLE : GameState.MODE_NONE));
                state = playing ? "gameplay interruptible" : "none";
            }
            gamePolicy = "game mode " + name + ", reported state " + state;
        } catch (RuntimeException e) { gamePolicy = "GameManager rejected: " + e.getClass().getSimpleName(); }
        Log.i(TAG, gamePolicy);
    }

    @Override protected void onResume() {
        activityResumed = true;
        reportGamePolicy(true);
        super.onResume();
        syncCompanionPresentation();
    }

    @Override protected void onPause() {
        activityResumed = false;
        super.onPause();
        reportGamePolicy(false);
        if (touchControls != null) touchControls.releaseAll();
    }

    @Override protected void onStop() {
        // Synchronously detach the secondary Presentation surface when leaving
        // the foreground (app switch / screen sleep / lid close) so EGL tears
        // down cleanly before WindowManager reclaims buffers.
        dismissCompanionPresentation(false);
        super.onStop();
    }

    @Override protected String[] getLibraries() {
        // Load libeclipse_ds_companion.so before smsbootstrap so both
        // android_companion_egl.cpp (JNI) and libsms.so (dlopen'd by
        // smsbootstrap) bind to the exact same CompanionBridge singleton.
        return new String[]{"SDL2", "eclipse_ds_companion", "smsbootstrap"};
    }

    @Override protected String[] getArguments() {
        AppStorage storage = new AppStorage(getFilesDir(), getExternalFilesDir("custom_maps"));
        storage.ensureDirectories();
        ArrayList<String> args = new ArrayList<>();
        args.add("--data"); args.add(storage.gameDir().getAbsolutePath());
        args.add("--libraries"); args.add(getApplicationInfo().nativeLibraryDir);
        args.add("--disc"); args.add(storage.eclipseDisc().getAbsolutePath());
        args.add("--env"); args.add("SMS_SAVE_DIR=" + storage.cardDir().getAbsolutePath());
        args.add("--env"); args.add("SMS_SETTINGS=" + storage.settingsFile().getAbsolutePath());
        args.add("--env"); args.add("SMS_ECLIPSE_DS_CONFIG=" + storage.companionConfigFile().getAbsolutePath());
        args.add("--env"); args.add("SMS_CUSTOM_MAPS_DIR=" + storage.customMapsDir().getAbsolutePath());
        args.add("--env"); args.add("SMS_MAP_CACHE_DIR=" + storage.bakedMapsDir().getAbsolutePath());
        args.add("--env"); args.add("SMS_ANDROID_CONTROLLER_MAPPINGS=" + new File(getFilesDir(), "controller-mappings.txt").getAbsolutePath());
        args.add("--env"); args.add("SMS_BINDINGS=" + new File(getFilesDir(), "controller-bindings.txt").getAbsolutePath());
        PowerManager power = getSystemService(PowerManager.class);
        Display display = getWindow().getDecorView().getDisplay();
        args.add("--env"); args.add("SMS_ANDROID_STARTUP_POLICY=" + gamePolicy
            + "; " + BuildInfo.summary().replace('\n', ';')
            + ", battery saver " + (power != null && power.isPowerSaveMode())
            + ", display " + (display == null ? "unknown" : display.getRefreshRate() + " Hz")
            + ", " + displayRequest);
        if (BuildConfig.DEBUG) {
            if (getIntent().getBooleanExtra("gxSelftest", false)) { args.add("--gx-selftest"); args.add("1"); }
            String[] testEnvironment = getIntent().getStringArrayExtra("testEnvironment");
            if (testEnvironment != null) for (String value : testEnvironment) {
                if (value.startsWith("SMS_")) { args.add("--env"); args.add(value); }
            }
        }
        return args.toArray(new String[0]);
    }

    @Override protected void onCreate(Bundle state) {
        getWindow().addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        super.onCreate(state);
        if (!mBrokenLibraries) {
            CompanionNative.markLoaded();
            AppStorage storage = new AppStorage(getFilesDir(), getExternalFilesDir("custom_maps"));
            storage.ensureDirectories();
            screenSetup = ScreenSetupStore.load(new File(getFilesDir(), ScreenSetupStore.FILE_NAME));
            CompanionNative.nativeSetMapDirectories(
                storage.customMapsDir().getAbsolutePath(),
                storage.bakedMapsDir().getAbsolutePath());
            CompanionNative.nativeInitHudConfig(
                storage.companionConfigFile().getAbsolutePath(),
                screenSetup.cleanTopHud ? CompanionNative.TOP_HUD_CLEAN : CompanionNative.TOP_HUD_CLASSIC);
            displayManager = getSystemService(DisplayManager.class);
            if (displayManager != null) {
                displayManager.registerDisplayListener(this, mainHandler);
                displayListenerRegistered = true;
            }
            if (settings().getBoolean("touch_controls", false)) {
                org.libsdl.app.TouchController.install();
                touchControls = new TouchControlsView(this, new TouchControlsView.Output() {
                    @Override public void button(int keycode, boolean down) { org.libsdl.app.TouchController.button(keycode, down); }
                    @Override public void axis(int axis, float value) { org.libsdl.app.TouchController.axis(axis, value); }
                });
                mLayout.addView(touchControls, new android.widget.RelativeLayout.LayoutParams(
                    android.view.ViewGroup.LayoutParams.MATCH_PARENT, android.view.ViewGroup.LayoutParams.MATCH_PARENT));
            }
        }
        if (android.os.Build.VERSION.SDK_INT >= 33)
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT, this::finish);
    }

    @Override public void onDisplayAdded(int displayId) {
        Log.i(TAG, "Display added: #" + displayId);
        syncCompanionPresentation();
    }

    @Override public void onDisplayRemoved(int displayId) {
        Log.i(TAG, "Display removed: #" + displayId);
        if (companionPresentation != null && companionPresentation.getTargetDisplayId() == displayId) {
            dismissCompanionPresentation(true);
        }
        syncCompanionPresentation();
    }

    @Override public void onDisplayChanged(int displayId) {
        syncCompanionPresentation();
    }

    private void syncCompanionPresentation() {
        if (mBrokenLibraries || !CompanionNative.isLoaded() || displayManager == null || isFinishing() || isDestroyed()) {
            return;
        }
        if (!activityResumed) {
            return;
        }
        List<DisplayResolver.DisplayInfo> displays = ScreenSetupActivity.queryDisplays(displayManager);
        int hostDisplayId = ScreenSetupActivity.currentDisplayId(this);
        DisplayResolver.Resolution resolved = DisplayResolver.resolveForRunningHost(
            displays, screenSetup, hostDisplayId);

        if (!resolved.dualScreenActive || resolved.companionDisplayId < 0) {
            dismissCompanionPresentation(true);
            return;
        }

        Display target = displayManager.getDisplay(resolved.companionDisplayId);
        if (target == null || !target.isValid() || target.getState() == Display.STATE_OFF) {
            dismissCompanionPresentation(true);
            return;
        }

        if (companionPresentation != null) {
            if (companionPresentation.isShowing()
                    && companionPresentation.getTargetDisplayId() == resolved.companionDisplayId) {
                CompanionNative.nativeSetSecondaryDisplayActive(true);
                return;
            }
            dismissCompanionPresentation(false);
        }

        try {
            CompanionPresentation presentation = new CompanionPresentation(this, target);
            presentation.setOnDismissListener(dialog -> {
                if (companionPresentation == presentation) {
                    companionPresentation = null;
                    if (CompanionNative.isLoaded()) {
                        CompanionNative.nativeSetSecondaryDisplayActive(false);
                    }
                }
            });
            presentation.show();
            companionPresentation = presentation;
            CompanionNative.nativeSetSecondaryDisplayActive(true);
            Log.i(TAG, "Companion Presentation active on display #" + resolved.companionDisplayId
                + " (game host #" + hostDisplayId + ", mode=" + screenSetup.mode.key + ")");
        } catch (RuntimeException e) {
            Log.w(TAG, "Failed to open Companion Presentation on display #" + resolved.companionDisplayId
                + ": " + e.getMessage());
            companionPresentation = null;
            CompanionNative.nativeSetSecondaryDisplayActive(false);
        }
    }

    private void dismissCompanionPresentation(boolean signalSingleScreenFallback) {
        CompanionPresentation active = companionPresentation;
        companionPresentation = null;
        if (active != null) {
            active.detachAndDismiss();
        }
        if (signalSingleScreenFallback && CompanionNative.isLoaded()) {
            CompanionNative.nativeSetSecondaryDisplayActive(false);
        }
    }

    // A real controller's buttons, or its left stick or hat pushed well off
    // centre (some controllers' other axes rest away from it).
    private static boolean controllerInput(android.view.InputEvent event) {
        if (event.getDevice() == null || event.getDevice().isVirtual()) return false;
        int pad = android.view.InputDevice.SOURCE_GAMEPAD | android.view.InputDevice.SOURCE_JOYSTICK;
        if (event instanceof android.view.KeyEvent)
            return (event.getSource() & pad) != 0 && ((android.view.KeyEvent)event).getAction() == android.view.KeyEvent.ACTION_DOWN;
        if ((event.getSource() & android.view.InputDevice.SOURCE_JOYSTICK) != android.view.InputDevice.SOURCE_JOYSTICK) return false;
        android.view.MotionEvent motion = (android.view.MotionEvent)event;
        for (int axis : new int[]{android.view.MotionEvent.AXIS_X, android.view.MotionEvent.AXIS_Y,
                android.view.MotionEvent.AXIS_HAT_X, android.view.MotionEvent.AXIS_HAT_Y})
            if (Math.abs(motion.getAxisValue(axis)) > 0.5f) return true;
        return false;
    }

    @Override public boolean dispatchGenericMotionEvent(android.view.MotionEvent event) {
        if (touchControls != null && controllerInput(event)) touchControls.controllerUsed();
        return super.dispatchGenericMotionEvent(event);
    }

    @Override public boolean dispatchKeyEvent(android.view.KeyEvent event) {
        if (touchControls != null && controllerInput(event)) touchControls.controllerUsed();
        if (event.getKeyCode() == android.view.KeyEvent.KEYCODE_BACK) {
            if (event.getAction() == android.view.KeyEvent.ACTION_DOWN && ControllerProfiles.backAssigned(this, event.getDevice()))
                assignedBackPresses.add(event.getDeviceId());
            if (assignedBackPresses.contains(event.getDeviceId())) {
                if (event.getAction() == android.view.KeyEvent.ACTION_UP) assignedBackPresses.remove(event.getDeviceId());
                SDLActivity.handleKeyEvent(mSurface, event.getKeyCode(), event, null);
                return true;
            }
            if (event.getAction() == android.view.KeyEvent.ACTION_UP) finish();
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    @Override protected void onDestroy() {
        if (displayListenerRegistered && displayManager != null) {
            displayManager.unregisterDisplayListener(this);
            displayListenerRegistered = false;
        }
        dismissCompanionPresentation(true);
        if (CompanionNative.isLoaded()) {
            CompanionNative.nativeShutdown();
        }
        super.onDestroy();
        // The game owns global heaps, SDK threads, and caches. A fresh process
        // on each Play avoids carrying that state into the next session.
        android.os.Process.killProcess(android.os.Process.myPid());
    }
}
