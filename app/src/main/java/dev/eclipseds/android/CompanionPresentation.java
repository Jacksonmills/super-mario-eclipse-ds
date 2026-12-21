package dev.eclipseds.android;

import android.app.Presentation;
import android.content.Context;
import android.graphics.Color;
import android.graphics.drawable.ColorDrawable;
import android.os.Build;
import android.os.Bundle;
import android.view.Display;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

/**
 * Non-focusable Android Presentation hosting the GLES 3.1 companion SurfaceView
 * on the secondary display (e.g. AYN Thor 3.92" bottom OLED).
 *
 * Uses FLAG_NOT_FOCUSABLE | FLAG_NOT_TOUCH_MODAL so bottom-screen taps, drags,
 * and pinch-zooms never steal physical gamepad focus from SDLActivity on the
 * primary game display.
 */
public final class CompanionPresentation extends Presentation {
    private static final int MAX_POINTERS = 10;

    private final int targetDisplayId;
    private CompanionSurfaceView surfaceView;

    public CompanionPresentation(Context outerContext, Display display) {
        super(outerContext, display);
        this.targetDisplayId = display.getDisplayId();
    }

    public int getTargetDisplayId() {
        return targetDisplayId;
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setCancelable(false);
        setCanceledOnTouchOutside(false);

        Window window = getWindow();
        if (window != null) {
            window.addFlags(
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                    | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL
                    | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
            );
            window.clearFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND);
            window.setLayout(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
            window.setBackgroundDrawable(new ColorDrawable(Color.BLACK));
        }

        surfaceView = new CompanionSurfaceView(getContext());
        setContentView(surfaceView, new ViewGroup.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        if (window != null && Build.VERSION.SDK_INT >= 30) {
            window.setDecorFitsSystemWindows(false);
            WindowInsetsController insets = window.getInsetsController();
            if (insets != null) {
                insets.hide(WindowInsets.Type.systemBars());
                insets.setSystemBarsBehavior(
                    WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        }
    }

    /**
     * Synchronously releases the native EGL surface before dismissing the
     * Presentation, handling display hot-unplug races safely.
     */
    public void detachAndDismiss() {
        if (CompanionNative.isLoaded()) {
            CompanionNative.nativeSurfaceDestroyed();
        }
        try {
            if (isShowing()) {
                dismiss();
            }
        } catch (RuntimeException ignored) {
            // Display may already have been torn down by WindowManager on hot-unplug.
        }
    }

    private static final class CompanionSurfaceView extends SurfaceView implements SurfaceHolder.Callback {
        private final int[] pointerIds = new int[MAX_POINTERS];
        private final float[] pointerXs = new float[MAX_POINTERS];
        private final float[] pointerYs = new float[MAX_POINTERS];
        private int surfaceWidth;
        private int surfaceHeight;

        CompanionSurfaceView(Context context) {
            super(context);
            setFocusable(false);
            setFocusableInTouchMode(false);
            getHolder().addCallback(this);
        }

        @Override
        public void surfaceCreated(SurfaceHolder holder) {
            if (CompanionNative.isLoaded()) {
                CompanionNative.nativeSurfaceCreated(holder.getSurface());
            }
        }

        @Override
        public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
            surfaceWidth = width;
            surfaceHeight = height;
            if (CompanionNative.isLoaded()) {
                CompanionNative.nativeSurfaceChanged(width, height);
            }
        }

        @Override
        public void surfaceDestroyed(SurfaceHolder holder) {
            // Blocks until the companion EGL thread destroys EGLSurface and releases
            // its ANativeWindow reference before returning control to Android.
            if (CompanionNative.isLoaded()) {
                CompanionNative.nativeSurfaceDestroyed();
            }
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            if (!CompanionNative.isLoaded() || event == null) {
                return true;
            }
            int actionMasked = event.getActionMasked();
            switch (actionMasked) {
                case MotionEvent.ACTION_DOWN:
                case MotionEvent.ACTION_POINTER_DOWN:
                case MotionEvent.ACTION_MOVE:
                case MotionEvent.ACTION_POINTER_UP:
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    break;
                default:
                    return true;
            }
            int count = Math.min(event.getPointerCount(), MAX_POINTERS);
            int actionIndex = Math.min(event.getActionIndex(), Math.max(0, count - 1));
            for (int i = 0; i < count; i++) {
                pointerIds[i] = event.getPointerId(i);
                pointerXs[i] = event.getX(i);
                pointerYs[i] = event.getY(i);
            }
            int w = surfaceWidth > 0 ? surfaceWidth : getWidth();
            int h = surfaceHeight > 0 ? surfaceHeight : getHeight();
            CompanionNative.nativeTouchEvent(
                actionMasked, actionIndex, count, pointerIds, pointerXs, pointerYs, w, h);
            return true;
        }
    }
}
