package dev.eclipseds.android;

import android.app.Activity;
import android.app.Presentation;
import android.graphics.Color;
import android.graphics.drawable.ColorDrawable;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.DisplayMetrics;
import android.view.Display;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;

/**
 * Dual-screen display configuration UI accessible from Launcher Settings.
 * Lets AYN Thor, Retroid Dual Screen, and AYANEO Pocket DS players inspect
 * connected displays, identify panels, swap top/bottom screens, or assign
 * explicit display IDs. Persists settings via ScreenSetupStore.
 */
public final class ScreenSetupActivity extends Activity implements DisplayManager.DisplayListener {
    private static final long IDENTIFY_DURATION_MS = 3000L;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private final List<Presentation> identifyOverlays = new ArrayList<>();
    private final Runnable clearIdentify = this::dismissIdentifyOverlays;

    private Ui ui;
    private DisplayManager displayManager;
    private AppStorage storage;
    private File configFile;
    private ScreenSetupStore.Config config = ScreenSetupStore.Config.defaults();

    private LinearLayout displayListContainer;
    private LinearLayout customContainer;
    private LinearLayout modeRowHost;
    private TextView previewText;
    private TextView statusBanner;
    private TextView localIdentifyBanner;
    private Switch cleanTopSwitch;
    private Switch exactStatesSwitch;
    private boolean experimentalExactStates;

    /** Queries all displays plus DISPLAY_CATEGORY_PRESENTATION flags. */
    static List<DisplayResolver.DisplayInfo> queryDisplays(DisplayManager dm) {
        List<DisplayResolver.DisplayInfo> out = new ArrayList<>();
        if (dm == null) return out;
        Set<Integer> presentationIds = new HashSet<>();
        Display[] pres = dm.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION);
        if (pres != null) {
            for (Display d : pres) {
                if (d != null) presentationIds.add(d.getDisplayId());
            }
        }
        Display[] all = dm.getDisplays();
        if (all == null) return out;
        for (Display d : all) {
            if (d == null) continue;
            int id = d.getDisplayId();
            int w = 0;
            int h = 0;
            Display.Mode mode = d.getMode();
            if (mode != null) {
                w = mode.getPhysicalWidth();
                h = mode.getPhysicalHeight();
            }
            if (w <= 0 || h <= 0) {
                DisplayMetrics metrics = new DisplayMetrics();
                @SuppressWarnings("deprecation")
                Runnable fill = () -> d.getRealMetrics(metrics);
                fill.run();
                w = metrics.widthPixels;
                h = metrics.heightPixels;
            }
            boolean isDefault = id == Display.DEFAULT_DISPLAY;
            boolean isPresentation = presentationIds.contains(id);
            boolean valid = d.isValid() && d.getState() != Display.STATE_OFF;
            out.add(new DisplayResolver.DisplayInfo(id, d.getName(), w, h, isDefault, isPresentation, valid));
        }
        return out;
    }

    static int currentDisplayId(Activity activity) {
        if (activity == null) return Display.DEFAULT_DISPLAY;
        if (Build.VERSION.SDK_INT >= 30) {
            Display d = activity.getDisplay();
            if (d != null) return d.getDisplayId();
        }
        WindowManager wm = activity.getWindowManager();
        if (wm != null) {
            @SuppressWarnings("deprecation")
            Display d = wm.getDefaultDisplay();
            if (d != null) return d.getDisplayId();
        }
        return Display.DEFAULT_DISPLAY;
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        ui = new Ui(this);
        displayManager = getSystemService(DisplayManager.class);
        storage = new AppStorage(getFilesDir(), getExternalFilesDir("custom_maps"));
        storage.ensureDirectories();
        configFile = new File(getFilesDir(), ScreenSetupStore.FILE_NAME);
        config = ScreenSetupStore.load(configFile);
        Boolean liveHudClean = ScreenSetupStore.readCompanionTopHudClean(storage.companionConfigFile());
        if (liveHudClean != null && liveHudClean.booleanValue() != config.cleanTopHud) {
            config = new ScreenSetupStore.Config(
                config.mode, config.explicitGameDisplayId, config.explicitCompanionDisplayId,
                liveHudClean.booleanValue());
        }
        Boolean liveExact = ScreenSetupStore.readCompanionExperimentalExactStates(storage.companionConfigFile());
        experimentalExactStates = Boolean.TRUE.equals(liveExact);

        FrameLayout outer = new FrameLayout(this);
        outer.setBackgroundColor(Ui.PAGE);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setPadding(ui.dp(24), ui.dp(18), ui.dp(24), ui.dp(18));

        LinearLayout header = new LinearLayout(this);
        header.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout titleCol = new LinearLayout(this);
        titleCol.setOrientation(LinearLayout.VERTICAL);
        titleCol.addView(ui.eyebrow("Dual-screen handhelds", Ui.TEAL));
        titleCol.addView(ui.text("Screen setup", 24, Ui.INK, 800), ui.margins(Ui.wrap(), 0, 2, 0, 0));
        header.addView(titleCol, Ui.share(1));

        TextView identifyBtn = ui.solid("Identify displays");
        identifyBtn.setOnClickListener(v -> showIdentifyOverlays());
        header.addView(identifyBtn, ui.margins(Ui.wrap(), 12, 0, 8, 0));

        TextView doneBtn = ui.subtle("Done");
        doneBtn.setOnClickListener(v -> finish());
        header.addView(doneBtn, Ui.wrap());
        root.addView(header, ui.margins(Ui.fill(), 0, 0, 0, 12));

        statusBanner = ui.text("", 12, Ui.TEAL_DARK, 650);
        statusBanner.setVisibility(View.GONE);
        root.addView(statusBanner, ui.margins(Ui.fill(), 0, 0, 0, 8));

        ScrollView scroll = new ScrollView(this);
        LinearLayout body = new LinearLayout(this);
        body.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(body);
        root.addView(scroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));

        // 1. Live resolution preview card
        LinearLayout previewCard = card(body, "Active routing preview");
        previewText = ui.text("", 14, Ui.BODY, 650);
        previewText.setLineSpacing(0, 1.25f);
        previewCard.addView(previewText, ui.margins(Ui.fill(), 10, 4, 10, 10));

        // 2. Display routing mode & HUD preference card
        LinearLayout routingCard = card(body, "Display assignment");
        modeRowHost = new LinearLayout(this);
        modeRowHost.setOrientation(LinearLayout.VERTICAL);
        routingCard.addView(modeRowHost, Ui.fill());

        customContainer = new LinearLayout(this);
        customContainer.setOrientation(LinearLayout.VERTICAL);
        routingCard.addView(customContainer, Ui.fill());

        routingCard.addView(ui.divider(Ui.DIVIDER),
            ui.margins(new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 1), 10, 4, 10, 4));
        cleanTopSwitch = ui.toggle();
        cleanTopSwitch.setChecked(config.cleanTopHud);
        LinearLayout cleanRow = new LinearLayout(this);
        cleanRow.setGravity(Gravity.CENTER_VERTICAL);
        cleanRow.setPadding(ui.dp(10), ui.dp(10), ui.dp(10), ui.dp(10));
        cleanRow.setBackground(ui.row());
        cleanRow.setFocusable(true);
        cleanRow.setClickable(true);
        LinearLayout cleanWords = new LinearLayout(this);
        cleanWords.setOrientation(LinearLayout.VERTICAL);
        cleanWords.addView(ui.text("Clean Top HUD (Wii U style)", 14, Ui.BODY, 650));
        TextView cleanDetail = ui.text(
            "Hides top-screen HUD counters while a secondary display is active. Automatically restores Classic Top HUD on single-screen play.",
            12, Ui.FAINT, 500);
        cleanDetail.setLineSpacing(0, 1.2f);
        cleanWords.addView(cleanDetail, ui.margins(Ui.fill(), 0, 4, 0, 0));
        cleanRow.addView(cleanWords, Ui.share(1));
        cleanRow.addView(cleanTopSwitch, ui.margins(Ui.wrap(), 16, 0, 0, 0));
        cleanRow.setOnClickListener(v -> {
            cleanTopSwitch.toggle();
            updateConfig(new ScreenSetupStore.Config(
                config.mode, config.explicitGameDisplayId, config.explicitCompanionDisplayId,
                cleanTopSwitch.isChecked()));
        });
        routingCard.addView(cleanRow, Ui.fill());

        // 2b. Experimental Companion Save-State Opt-In Card (hidden from Quick Deck unless enabled here or in-game Settings)
        LinearLayout expCard = card(body, "Experimental companion options");
        exactStatesSwitch = ui.toggle();
        exactStatesSwitch.setChecked(experimentalExactStates);
        LinearLayout exactRow = new LinearLayout(this);
        exactRow.setGravity(Gravity.CENTER_VERTICAL);
        exactRow.setPadding(ui.dp(10), ui.dp(10), ui.dp(10), ui.dp(10));
        exactRow.setBackground(ui.row());
        exactRow.setFocusable(true);
        exactRow.setClickable(true);
        LinearLayout exactWords = new LinearLayout(this);
        exactWords.setOrientation(LinearLayout.VERTICAL);
        exactWords.addView(ui.text("Experimental Exact Save States (Full RAM)", 14, Ui.BODY, 650));
        TextView exactDetail = ui.text(
            "Warning: Full-RAM exact save states are experimental on Super Mario Eclipse and may cause audio glitches or mod-heap crashes. Portable save states remain recommended. Disabled and hidden on Quick Deck by default.",
            12, 0xff9a3412, 500);
        exactDetail.setLineSpacing(0, 1.2f);
        exactWords.addView(exactDetail, ui.margins(Ui.fill(), 0, 4, 0, 0));
        exactRow.addView(exactWords, Ui.share(1));
        exactRow.addView(exactStatesSwitch, ui.margins(Ui.wrap(), 16, 0, 0, 0));
        exactRow.setOnClickListener(v -> {
            exactStatesSwitch.toggle();
            experimentalExactStates = exactStatesSwitch.isChecked();
            try {
                ScreenSetupStore.writeCompanionExperimentalExactStates(
                    storage.companionConfigFile(), experimentalExactStates);
                statusBanner.setText(experimentalExactStates
                    ? "Experimental Exact Save States enabled (use with caution)"
                    : "Experimental Exact Save States disabled (Portable states only)");
                statusBanner.setTextColor(experimentalExactStates ? 0xff9a3412 : Ui.TEAL_DARK);
                statusBanner.setVisibility(View.VISIBLE);
            } catch (IOException e) {
                statusBanner.setText("Could not save companion preference: " + e.getMessage());
                statusBanner.setTextColor(0xffb42318);
                statusBanner.setVisibility(View.VISIBLE);
            }
        });
        expCard.addView(exactRow, Ui.fill());

        // 3. Connected displays card
        LinearLayout displaysCard = card(body, "Connected displays");
        displayListContainer = new LinearLayout(this);
        displayListContainer.setOrientation(LinearLayout.VERTICAL);
        displaysCard.addView(displayListContainer, Ui.fill());

        outer.addView(root, new FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        localIdentifyBanner = ui.text("", 26, Color.WHITE, 800);
        localIdentifyBanner.setGravity(Gravity.CENTER);
        localIdentifyBanner.setBackground(ui.round(0xe60f2a3f, 16, Ui.SUN, 3));
        localIdentifyBanner.setPadding(ui.dp(28), ui.dp(22), ui.dp(28), ui.dp(22));
        localIdentifyBanner.setVisibility(View.GONE);
        FrameLayout.LayoutParams bannerPos = new FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.CENTER);
        outer.addView(localIdentifyBanner, bannerPos);

        outer.setOnApplyWindowInsetsListener((view, insets) -> {
            android.graphics.Insets safe = Build.VERSION.SDK_INT >= 30
                ? insets.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout())
                : android.graphics.Insets.of(
                    insets.getSystemWindowInsetLeft(), insets.getSystemWindowInsetTop(),
                    insets.getSystemWindowInsetRight(), insets.getSystemWindowInsetBottom());
            view.setPadding(safe.left, safe.top, safe.right, safe.bottom);
            return insets;
        });

        setContentView(outer);
        if (Build.VERSION.SDK_INT >= 33) {
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(
                android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT, this::finish);
        }

        rebuildUi();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (displayManager != null) {
            displayManager.registerDisplayListener(this, handler);
        }
        rebuildUi();
    }

    @Override
    protected void onPause() {
        dismissIdentifyOverlays();
        if (displayManager != null) {
            displayManager.unregisterDisplayListener(this);
        }
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        dismissIdentifyOverlays();
        super.onDestroy();
    }

    @Override
    public void onDisplayAdded(int displayId) {
        rebuildUi();
    }

    @Override
    public void onDisplayRemoved(int displayId) {
        rebuildUi();
    }

    @Override
    public void onDisplayChanged(int displayId) {
        rebuildUi();
    }

    private LinearLayout card(LinearLayout parent, String title) {
        LinearLayout section = new LinearLayout(this);
        section.setOrientation(LinearLayout.VERTICAL);
        section.setBackground(ui.round(Ui.CARD, 12, Ui.BORDER, 1));
        section.setPadding(ui.dp(10), ui.dp(12), ui.dp(10), ui.dp(8));
        section.addView(ui.text(title, 15, Ui.INK, 750), ui.margins(Ui.wrap(), 10, 0, 0, 6));
        parent.addView(section, ui.margins(Ui.fill(), 0, 0, 0, 12));
        return section;
    }

    private void updateConfig(ScreenSetupStore.Config next) {
        config = next;
        try {
            ScreenSetupStore.save(configFile, config);
            ScreenSetupStore.writeCompanionTopHudClean(storage.companionConfigFile(), config.cleanTopHud);
            statusBanner.setText("Saved · " + config.summary());
            statusBanner.setTextColor(Ui.TEAL_DARK);
            statusBanner.setVisibility(View.VISIBLE);
        } catch (IOException e) {
            statusBanner.setText("Could not save screen setup: " + e.getMessage());
            statusBanner.setTextColor(0xffb42318);
            statusBanner.setVisibility(View.VISIBLE);
        }
        rebuildUi();
    }

    private void rebuildUi() {
        List<DisplayResolver.DisplayInfo> displays = queryDisplays(displayManager);
        int localId = currentDisplayId(this);

        // Mode segmented selector
        modeRowHost.removeAllViews();
        LinearLayout modeRow = new LinearLayout(this);
        modeRow.setGravity(Gravity.CENTER_VERTICAL);
        modeRow.setPadding(ui.dp(10), ui.dp(8), ui.dp(10), ui.dp(8));
        LinearLayout modeWords = new LinearLayout(this);
        modeWords.setOrientation(LinearLayout.VERTICAL);
        modeWords.addView(ui.text("Screen mode", 14, Ui.BODY, 650));
        TextView modeHint = ui.text(
            "Auto works out of the box on AYN Thor. Use Swap screens or Custom for Retroid Dual Screen or AYANEO Pocket DS.",
            12, Ui.FAINT, 500);
        modeHint.setLineSpacing(0, 1.2f);
        modeWords.addView(modeHint, ui.margins(Ui.fill(), 0, 4, 0, 0));
        modeRow.addView(modeWords, Ui.share(1));

        int selectedMode = config.mode == ScreenSetupStore.Mode.SWAP ? 1
            : config.mode == ScreenSetupStore.Mode.EXPLICIT ? 2 : 0;
        modeRow.addView(
            ui.segmented(new String[]{"Auto", "Swap screens", "Custom"}, selectedMode, idx -> {
                ScreenSetupStore.Mode m = idx == 1 ? ScreenSetupStore.Mode.SWAP
                    : idx == 2 ? ScreenSetupStore.Mode.EXPLICIT : ScreenSetupStore.Mode.AUTO;
                int expGame = config.explicitGameDisplayId;
                int expComp = config.explicitCompanionDisplayId;
                if (m == ScreenSetupStore.Mode.EXPLICIT && expGame < 0 && !displays.isEmpty()) {
                    DisplayResolver.Resolution autoRes = DisplayResolver.resolveForLaunch(
                        displays, ScreenSetupStore.Config.defaults());
                    expGame = autoRes.gameDisplayId;
                    expComp = autoRes.companionDisplayId;
                }
                updateConfig(new ScreenSetupStore.Config(m, expGame, expComp, config.cleanTopHud));
            }),
            ui.margins(Ui.wrap(), 16, 0, 0, 0));
        modeRowHost.addView(modeRow, Ui.fill());

        // Custom explicit dropdowns
        customContainer.removeAllViews();
        if (config.mode == ScreenSetupStore.Mode.EXPLICIT) {
            List<Integer> gameIds = new ArrayList<>();
            List<String> gameLabels = new ArrayList<>();
            gameIds.add(DisplayResolver.NO_DISPLAY);
            gameLabels.add("Auto (Default)");

            List<Integer> compIds = new ArrayList<>();
            List<String> compLabels = new ArrayList<>();
            compIds.add(DisplayResolver.NO_DISPLAY);
            compLabels.add("Off (Single-screen)");

            for (DisplayResolver.DisplayInfo d : displays) {
                String label = formatDisplayShort(d);
                gameIds.add(d.displayId);
                gameLabels.add(label);
                compIds.add(d.displayId);
                compLabels.add(label);
            }

            int gameSel = Math.max(0, gameIds.indexOf(config.explicitGameDisplayId));
            int compSel = Math.max(0, compIds.indexOf(config.explicitCompanionDisplayId));

            customContainer.addView(dropdownRow(
                "Game display", "Primary screen where Super Mario Eclipse renders.",
                gameLabels.toArray(new String[0]), gameSel,
                pos -> updateConfig(new ScreenSetupStore.Config(
                    ScreenSetupStore.Mode.EXPLICIT, gameIds.get(pos),
                    config.explicitCompanionDisplayId, config.cleanTopHud))), Ui.fill());

            customContainer.addView(dropdownRow(
                "Companion display", "Secondary screen for the interactive Map, Tracker & Quick Deck.",
                compLabels.toArray(new String[0]), compSel,
                pos -> updateConfig(new ScreenSetupStore.Config(
                    ScreenSetupStore.Mode.EXPLICIT, config.explicitGameDisplayId,
                    compIds.get(pos), config.cleanTopHud))), Ui.fill());
        }

        // Live preview text
        DisplayResolver.Resolution resolved = DisplayResolver.resolveForLaunch(displays, config);
        if (resolved.dualScreenActive) {
            previewText.setText(String.format(Locale.ROOT,
                "Dual-screen active · Game on %s · Companion on %s%s",
                describeDisplayId(displays, resolved.gameDisplayId),
                describeDisplayId(displays, resolved.companionDisplayId),
                config.cleanTopHud ? " · Clean Top HUD" : " · Classic Top HUD"));
            previewText.setTextColor(Ui.TEAL_DARK);
        } else {
            previewText.setText(String.format(Locale.ROOT,
                "Single-screen mode (%s) · Game on %s · Classic Top HUD auto-fallback active",
                resolved.reason, describeDisplayId(displays, resolved.gameDisplayId)));
            previewText.setTextColor(Ui.BODY);
        }

        // Connected display inventory
        displayListContainer.removeAllViews();
        if (displays.isEmpty()) {
            displayListContainer.addView(ui.text("No active displays reported.", 13, Ui.MUTED, 500),
                ui.margins(Ui.fill(), 10, 6, 10, 10));
            return;
        }
        for (int i = 0; i < displays.size(); i++) {
            DisplayResolver.DisplayInfo d = displays.get(i);
            if (i > 0) {
                displayListContainer.addView(ui.divider(Ui.DIVIDER),
                    ui.margins(new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 1), 10, 0, 10, 0));
            }
            LinearLayout row = new LinearLayout(this);
            row.setGravity(Gravity.CENTER_VERTICAL);
            row.setPadding(ui.dp(10), ui.dp(9), ui.dp(10), ui.dp(9));

            LinearLayout words = new LinearLayout(this);
            words.setOrientation(LinearLayout.VERTICAL);
            LinearLayout topLine = new LinearLayout(this);
            topLine.setGravity(Gravity.CENTER_VERTICAL);
            topLine.addView(ui.text("Display #" + d.displayId + " · " + (d.name.isEmpty() ? "Unnamed" : d.name),
                14, Ui.BODY, 650));
            if (d.isDefault) {
                topLine.addView(ui.badge("Default", 0xffeef1f0, 0xff496066), ui.margins(Ui.wrap(), 8, 0, 0, 0));
            }
            if (d.isPresentation) {
                topLine.addView(ui.badge("Presentation", 0xffe0f2eb, 0xff187657), ui.margins(Ui.wrap(), 6, 0, 0, 0));
            }
            if (d.displayId == localId) {
                topLine.addView(ui.badge("This screen", 0xfffff0d7, 0xff95671a), ui.margins(Ui.wrap(), 6, 0, 0, 0));
            }
            words.addView(topLine);
            String aspect = d.height > 0
                ? String.format(Locale.ROOT, "%.2f:1", (float) d.width / (float) d.height) : "unknown";
            words.addView(ui.text(d.width + "×" + d.height + " (" + aspect + ")" + (d.valid ? "" : " · OFF"),
                12, Ui.FAINT, 500), ui.margins(Ui.wrap(), 0, 3, 0, 0));
            row.addView(words, Ui.share(1));

            if (d.displayId == resolved.gameDisplayId) {
                row.addView(ui.badge("GAME", Ui.TEAL_SOFT, Ui.TEAL_DARK), ui.margins(Ui.wrap(), 8, 0, 0, 0));
            } else if (resolved.dualScreenActive && d.displayId == resolved.companionDisplayId) {
                row.addView(ui.badge("COMPANION", 0xffe0f2eb, 0xff187657), ui.margins(Ui.wrap(), 8, 0, 0, 0));
            }
            displayListContainer.addView(row, Ui.fill());
        }
    }

    private LinearLayout dropdownRow(String title, String detail, String[] labels,
                                     int selected, java.util.function.IntConsumer chosen) {
        LinearLayout row = new LinearLayout(this);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(ui.dp(10), ui.dp(8), ui.dp(10), ui.dp(8));
        LinearLayout words = new LinearLayout(this);
        words.setOrientation(LinearLayout.VERTICAL);
        words.addView(ui.text(title, 14, Ui.BODY, 650));
        words.addView(ui.text(detail, 12, Ui.FAINT, 500), ui.margins(Ui.fill(), 0, 3, 0, 0));
        row.addView(words, Ui.share(1));
        row.addView(ui.dropdown(labels, selected, chosen), ui.margins(Ui.wrap(), 16, 0, 0, 0));
        return row;
    }

    private void showIdentifyOverlays() {
        dismissIdentifyOverlays();
        int localId = currentDisplayId(this);
        Display[] all = displayManager == null ? null : displayManager.getDisplays();
        if (all == null) return;
        for (Display d : all) {
            if (d == null || !d.isValid() || d.getState() == Display.STATE_OFF) continue;
            Display.Mode m = d.getMode();
            String res = m != null ? (m.getPhysicalWidth() + "×" + m.getPhysicalHeight()) : "";
            String label = "Display #" + d.getDisplayId()
                + (d.getDisplayId() == Display.DEFAULT_DISPLAY ? " (Default)" : " (Secondary)")
                + (res.isEmpty() ? "" : "\n" + res);
            if (d.getDisplayId() == localId) {
                localIdentifyBanner.setText(label);
                localIdentifyBanner.setVisibility(View.VISIBLE);
                continue;
            }
            try {
                IdentifyPresentation overlay = new IdentifyPresentation(this, d, label);
                overlay.show();
                identifyOverlays.add(overlay);
            } catch (RuntimeException ignored) {
                // Ignore displays that cannot host a Presentation.
            }
        }
        handler.postDelayed(clearIdentify, IDENTIFY_DURATION_MS);
    }

    private void dismissIdentifyOverlays() {
        handler.removeCallbacks(clearIdentify);
        if (localIdentifyBanner != null) {
            localIdentifyBanner.setVisibility(View.GONE);
        }
        for (Presentation p : identifyOverlays) {
            try {
                if (p.isShowing()) p.dismiss();
            } catch (RuntimeException ignored) {}
        }
        identifyOverlays.clear();
    }

    private static String formatDisplayShort(DisplayResolver.DisplayInfo d) {
        String name = d.name.isEmpty() ? "Display" : d.name;
        return "#" + d.displayId + " · " + name + " (" + d.width + "×" + d.height + ")";
    }

    private static String describeDisplayId(List<DisplayResolver.DisplayInfo> displays, int id) {
        for (DisplayResolver.DisplayInfo d : displays) {
            if (d.displayId == id) return "#" + d.displayId + " (" + d.width + "×" + d.height + ")";
        }
        return "#" + id;
    }

    private static final class IdentifyPresentation extends Presentation {
        private final String label;

        IdentifyPresentation(Activity owner, Display display, String label) {
            super(owner, display);
            this.label = label;
        }

        @Override
        protected void onCreate(Bundle savedInstanceState) {
            super.onCreate(savedInstanceState);
            setCancelable(false);
            Window window = getWindow();
            if (window != null) {
                window.addFlags(
                    WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                        | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL
                );
                window.setLayout(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
                window.setBackgroundDrawable(new ColorDrawable(0xdd080d1a));
            }
            Ui overlayUi = new Ui(getContext());
            TextView tv = overlayUi.text(label, 30, Color.WHITE, 800);
            tv.setGravity(Gravity.CENTER);
            tv.setBackground(overlayUi.round(0xff101a30, 18, Ui.SUN, 3));
            tv.setPadding(overlayUi.dp(28), overlayUi.dp(22), overlayUi.dp(28), overlayUi.dp(22));
            FrameLayout box = new FrameLayout(getContext());
            box.addView(tv, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.CENTER));
            setContentView(box);
        }
    }
}
