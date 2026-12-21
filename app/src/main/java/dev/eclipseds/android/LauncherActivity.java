package dev.eclipseds.android;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Insets;
import android.graphics.RenderEffect;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.text.SpannableString;
import android.text.Spanned;
import android.text.style.StyleSpan;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.widget.*;
import java.io.*;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * The launcher, after the desktop SMS Launcher: the seaside art with one
 * Play button, which does the next setup step until the game is ready, and
 * settings in a panel over it. Android's document picker keeps disc images
 * and saves private without storage permissions.
 */
public class LauncherActivity extends Activity {
    private static final int DISC = 1, IMPORT_SAVE = 2, EXPORT_SAVE_ZIP = 3, EXPORT_LOG = 4, IMPORT_XDELTA = 5, EXPORT_SAVE_GCI = 6;
    private static final int GAMEPLAY = 0, CONTROLS = 1, GRAPHICS = 2, PERFORMANCE = 3, DATA = 4, ABOUT = 5;
    private static final String DISCORD = "https://discord.gg/97sVPsbxsY", SOURCE = "https://github.com/chasem-dev/sms-android";
    private static final Pattern PERCENT = Pattern.compile("(\\d+)%"), AMOUNT = Pattern.compile("([\\d.,]+) of ([\\d.,]+)");
    private final ExecutorService io = Executors.newSingleThreadExecutor();
    private Ui ui;
    private boolean busy;
    private SharedPreferences prefs;
    private AppStorage storage;
    private File root, disc, card, game;
    private DiscImporter discImporter;
    private TexturePack textures;
    private boolean hdWorking;
    // The Eclipse app's: the disc it is made from, and its download and patch.
    private EclipseDisc eclipse;
    private boolean eclipseWorking;
    private String pendingGciExportName;
    // The language packs the game plays (its tools/mods/language-packs.json).
    private final List<LanguagePack> languages = new ArrayList<>();

    // The home screen
    private FrameLayout scene;
    private LinearLayout home, topBar, hero, statusBar, play, stepBox, taskBox, hints;
    private TextView device, update, heroText, playLabel, stepLabel, stepText, stepLink, stepLinkAlt, statusText, taskTitle, taskPercent, taskDetail, taskStop, notice;
    private ImageView playIcon;
    private View statusDot;
    private ProgressBar taskBar;
    private Runnable taskStopAction;
    private final Runnable hideNotice = () -> notice.animate().alpha(0).setDuration(250).withEndAction(() -> notice.setVisibility(View.GONE));
    // Settings
    private FrameLayout settingsLayer;
    private LinearLayout settingsCard;
    private TextView pageTitle;
    private ScrollView pageScroll;
    private final List<TextView> railItems = new ArrayList<>();
    private final List<View> pages = new ArrayList<>();
    private final List<String> pageNames = new ArrayList<>();
    private LinearLayout titleLine;
    private TextView rowDetail;
    private Switch hdSwitch;
    private TextView hdBadge, hdDetail, hdButton, discDetail, discButton, xdeltaDetail, xdeltaButton, languageDetail, screenSetupDetail;
    private ProgressBar hdBar;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        root = getFilesDir();
        storage = new AppStorage(root);
        storage.ensureDirectories();
        disc = storage.eclipseDisc();
        card = storage.cardDir();
        game = storage.gameDir();
        discImporter = new DiscImporter(storage.discDir());
        prefs = getSharedPreferences("settings", MODE_PRIVATE);
        textures = new TexturePack(game);
        if (BuildConfig.ECLIPSE) eclipse = new EclipseDisc(disc);
        for (int i = 0; i < BuildConfig.LANGUAGE_CODES.length; i++)
            languages.add(new LanguagePack(BuildConfig.LANGUAGE_CODES[i], BuildConfig.LANGUAGE_NAMES[i], BuildConfig.LANGUAGE_RELEASE,
                BuildConfig.LANGUAGE_URLS[i], BuildConfig.LANGUAGE_FILES[i], BuildConfig.LANGUAGE_MD5S[i], BuildConfig.LANGUAGE_SIZES[i]));
        ui = new Ui(this);

        // The art runs under the system bars.
        getWindow().setStatusBarColor(Color.TRANSPARENT); getWindow().setNavigationBarColor(Color.TRANSPARENT);
        getWindow().setNavigationBarContrastEnforced(false);
        if (Build.VERSION.SDK_INT >= 30) getWindow().setDecorFitsSystemWindows(false);
        else getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);

        FrameLayout frame = new FrameLayout(this);
        frame.setBackgroundColor(Ui.NIGHT);
        scene = new FrameLayout(this);
        frame.addView(scene, matchParent());
        ImageView art = new ImageView(this);
        art.setImageResource(R.drawable.launcher_background); art.setScaleType(ImageView.ScaleType.CENTER_CROP);
        scene.addView(art, matchParent());
        // Shade the sky behind the title and the sea behind the panel.
        View shade = new View(this);
        shade.setBackground(new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,
            new int[]{0xa60b2236, 0x260b2236, 0x000b2236, 0x590b2236}));
        scene.addView(shade, matchParent());
        home = new LinearLayout(this); home.setOrientation(LinearLayout.VERTICAL);
        scene.addView(home, matchParent());
        home.addView(topBar = topBar(), Ui.fill());
        home.addView(hero = hero(), Ui.fill());
        home.addView(new View(this), new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        LinearLayout panel = launchPanel();
        home.addView(panel, ui.margins(new LinearLayout.LayoutParams(panelWidth(), ViewGroup.LayoutParams.WRAP_CONTENT), 0, 0, 0, 14));
        ((LinearLayout.LayoutParams)panel.getLayoutParams()).gravity = Gravity.CENTER_HORIZONTAL;
        home.addView(statusBar = statusBar(), Ui.fill());

        notice = ui.text("", 13, Color.WHITE, 600);
        notice.setBackground(ui.round(0xf2173f59, 10, 0x4dffffff, 1));
        notice.setPadding(ui.dp(16), ui.dp(11), ui.dp(16), ui.dp(11)); notice.setMaxWidth(ui.dp(560));
        notice.setLineSpacing(0, 1.2f); notice.setElevation(ui.dp(10)); notice.setVisibility(View.GONE);
        notice.setOnClickListener(v -> hideNotice.run());
        FrameLayout.LayoutParams noticeAt = new FrameLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
            ViewGroup.LayoutParams.WRAP_CONTENT, Gravity.TOP | Gravity.CENTER_HORIZONTAL);
        frame.addView(notice, noticeAt);

        settingsLayer = settings();
        frame.addView(settingsLayer, matchParent());

        frame.setOnApplyWindowInsetsListener((view, insets) -> {
            Insets safe = insets.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
            // The bars run under the system bars and the cutout; what is on
            // them, and everything between, stays clear of both.
            topBar.setPadding(safe.left + ui.dp(22), safe.top, safe.right + ui.dp(22), 0);
            topBar.getLayoutParams().height = safe.top + ui.dp(56);
            statusBar.setPadding(safe.left + ui.dp(22), 0, safe.right + ui.dp(22), safe.bottom);
            statusBar.getLayoutParams().height = safe.bottom + ui.dp(34);
            hero.setPadding(safe.left + ui.dp(30), ui.dp(16), safe.right + ui.dp(30), 0);
            home.requestLayout();
            settingsLayer.setPadding(safe.left, safe.top, safe.right, safe.bottom);
            noticeAt.topMargin = safe.top + ui.dp(66); notice.setLayoutParams(noticeAt);
            return insets;
        });
        setContentView(frame);
        refresh();
    }
    private static FrameLayout.LayoutParams matchParent() {
        return new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
    }
    private int panelWidth() { return Math.min(ui.dp(620), getResources().getDisplayMetrics().widthPixels - ui.dp(48)); }
    @Override public void onConfigurationChanged(android.content.res.Configuration config) {
        super.onConfigurationChanged(config);
        View panel = play == null ? null : (View)play.getParent().getParent();
        if (panel != null) { panel.getLayoutParams().width = panelWidth(); panel.requestLayout(); }
    }

    private LinearLayout topBar() {
        LinearLayout bar = new LinearLayout(this);
        bar.setGravity(Gravity.CENTER_VERTICAL); bar.setPadding(ui.dp(22), 0, ui.dp(22), 0);
        bar.setMinimumHeight(ui.dp(56));
        bar.setBackgroundColor(0x990f2a3f);
        TextView mark = ui.text("✦", 18, Ui.NAVY, 800);
        mark.setGravity(Gravity.CENTER); mark.setBackground(ui.round(Ui.SUN, 9));
        bar.addView(mark, new LinearLayout.LayoutParams(ui.dp(32), ui.dp(32)));
        LinearLayout names = new LinearLayout(this); names.setOrientation(LinearLayout.VERTICAL);
        String brand = "Super Mario Eclipse DS";
        SpannableString title = new SpannableString(brand);
        title.setSpan(new StyleSpan(Typeface.BOLD), 12, brand.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        TextView name = ui.text("", 15, Color.WHITE, 600); name.setText(title);
        names.addView(name);
        TextView version = ui.text("Version " + BuildConfig.VERSION_NAME + " · Game " + BuildConfig.GAME_REVISION, 11, 0xffd2eaf0, 500);
        names.addView(version, ui.margins(Ui.wrap(), 0, 3, 0, 0));
        bar.addView(names, ui.margins(Ui.wrap(), 10, 0, 0, 0));
        bar.addView(new View(this), Ui.share(1));
        device = ui.text(Build.MODEL, 12, 0xffb7cdd6, 500);
        device.setSingleLine(true);
        bar.addView(device);
        // In place of the device's name while a newer version is out.
        bar.addView(update = updateButton());
        // Join the Discord server, as the desktop launcher's Discord link.
        ImageView discord = ui.iconButton(R.drawable.ic_discord, Color.WHITE,
            Ui.states(ui.round(0xff5865f2, 10), ui.round(0xff4752c4, 10), ui.round(0xff5865f2, 10, Color.WHITE, 2.5f)), 7);
        discord.setContentDescription("Join our Discord server");
        discord.setOnClickListener(v -> open(DISCORD));
        bar.addView(discord, ui.margins(new LinearLayout.LayoutParams(ui.dp(34), ui.dp(34)), 14, 0, 0, 0));
        return bar;
    }
    private LinearLayout hero() {
        LinearLayout hero = new LinearLayout(this); hero.setOrientation(LinearLayout.VERTICAL);
        hero.setPadding(ui.dp(30), ui.dp(16), ui.dp(30), 0);
        hero.addView(shadowed(ui.eyebrow("Dual-Screen Native Port", 0xf2ffffff)));
        TextView title = shadowed(ui.text("Super Mario Eclipse DS", 33, Color.WHITE, 800));
        title.setLetterSpacing(-0.02f);
        hero.addView(title, ui.margins(Ui.wrap(), 0, 7, 0, 0));
        heroText = shadowed(ui.text("", 15, 0xf2ffffff, 500));
        heroText.setMaxWidth(ui.dp(520)); heroText.setLineSpacing(0, 1.15f);
        hero.addView(heroText, ui.margins(Ui.wrap(), 0, 8, 0, 0));
        return hero;
    }
    private static TextView shadowed(TextView v) { v.setShadowLayer(10, 0, 2, 0x99000000); return v; }

    private LinearLayout launchPanel() {
        LinearLayout panel = new LinearLayout(this); panel.setOrientation(LinearLayout.VERTICAL);
        GradientDrawable glass = new GradientDrawable(GradientDrawable.Orientation.TL_BR, new int[]{0xeb173f59, 0xeb116e77});
        glass.setCornerRadius(ui.dp(16)); glass.setStroke(ui.dp(1), 0x4dffffff);
        panel.setBackground(glass); panel.setPadding(ui.dp(14), ui.dp(14), ui.dp(14), ui.dp(14));
        panel.setElevation(ui.dp(8));

        stepBox = new LinearLayout(this); stepBox.setOrientation(LinearLayout.VERTICAL);
        stepBox.setPadding(ui.dp(4), 0, ui.dp(4), ui.dp(12));
        LinearLayout stepLine = new LinearLayout(this); stepLine.setGravity(Gravity.CENTER_VERTICAL);
        stepLabel = ui.eyebrow("", Ui.SUN_TEXT);
        stepLine.addView(stepLabel);
        stepText = ui.text("", 13, Color.WHITE, 600); stepText.setLineSpacing(0, 1.15f);
        stepLine.addView(stepText, ui.margins(Ui.share(1), 10, 0, 0, 0));
        stepBox.addView(stepLine);
        stepLink = ui.text("", 12, Ui.MIST, 600);
        stepLink.setPaintFlags(stepLink.getPaintFlags() | android.graphics.Paint.UNDERLINE_TEXT_FLAG);
        stepLink.setBackground(ui.states(new GradientDrawable(), ui.round(0x26ffffff, 6), ui.round(0x26ffffff, 6, Color.WHITE, 2)));
        stepLink.setPadding(ui.dp(4), ui.dp(4), ui.dp(4), ui.dp(4));
        stepLink.setFocusable(true); stepLink.setClickable(true);
        stepLink.setOnClickListener(v -> { if (!busy) pick(IMPORT_XDELTA); });
        stepBox.addView(stepLink, ui.margins(Ui.wrap(), -4, 6, 0, 0));
        stepLinkAlt = ui.text("", 12, Ui.MIST, 600);
        stepLinkAlt.setPaintFlags(stepLinkAlt.getPaintFlags() | android.graphics.Paint.UNDERLINE_TEXT_FLAG);
        stepLinkAlt.setBackground(ui.states(new GradientDrawable(), ui.round(0x26ffffff, 6), ui.round(0x26ffffff, 6, Color.WHITE, 2)));
        stepLinkAlt.setPadding(ui.dp(4), ui.dp(4), ui.dp(4), ui.dp(4));
        stepLinkAlt.setFocusable(true); stepLinkAlt.setClickable(true);
        stepLinkAlt.setOnClickListener(v -> { if (!busy) pick(DISC); });
        stepBox.addView(stepLinkAlt, ui.margins(Ui.wrap(), -4, 4, 0, 0));
        panel.addView(stepBox, Ui.fill());

        LinearLayout buttons = new LinearLayout(this);
        play = new LinearLayout(this); play.setGravity(Gravity.CENTER);
        play.setBackground(ui.primaryBackground()); play.setFocusable(true); play.setClickable(true);
        play.setPadding(0, 0, 0, ui.dp(3));
        playIcon = new ImageView(this); playIcon.setImageResource(R.drawable.ic_play);
        playIcon.setImageTintList(android.content.res.ColorStateList.valueOf(Ui.NAVY));
        play.addView(playIcon, new LinearLayout.LayoutParams(ui.dp(30), ui.dp(30)));
        playLabel = ui.text("Play", 21, Ui.NAVY, 800); playLabel.setSingleLine(true);
        play.addView(playLabel, ui.margins(Ui.wrap(), 4, 0, 0, 0));
        play.setOnClickListener(v -> playAction());
        buttons.addView(play, new LinearLayout.LayoutParams(0, ui.dp(58), 1));
        ImageView gear = ui.iconButton(R.drawable.ic_settings, Color.WHITE, ui.glassBackground(), 16);
        gear.setContentDescription("Settings");
        gear.setOnClickListener(v -> openSettings(GAMEPLAY));
        buttons.addView(gear, ui.margins(new LinearLayout.LayoutParams(ui.dp(58), ui.dp(58)), 10, 0, 0, 0));
        panel.addView(buttons, Ui.fill());

        taskBox = new LinearLayout(this); taskBox.setOrientation(LinearLayout.VERTICAL);
        taskBox.setVisibility(View.GONE);
        View rule = ui.divider(0x42ffffff);
        taskBox.addView(rule, ui.margins(new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 1), 0, 14, 0, 12));
        LinearLayout taskLine = new LinearLayout(this); taskLine.setGravity(Gravity.CENTER_VERTICAL);
        taskTitle = ui.text("", 13, Color.WHITE, 750); taskTitle.setSingleLine(true);
        taskLine.addView(taskTitle, Ui.share(1));
        taskPercent = ui.text("", 13, Ui.SUN_TEXT, 750);
        taskLine.addView(taskPercent);
        taskStop = ui.glass("Stop"); taskStop.setTextSize(12); taskStop.setPadding(ui.dp(12), ui.dp(5), ui.dp(12), ui.dp(5));
        taskStop.setOnClickListener(v -> { if (taskStopAction != null) taskStopAction.run(); });
        taskLine.addView(taskStop, ui.margins(Ui.wrap(), 12, 0, 0, 0));
        taskBox.addView(taskLine, Ui.fill());
        taskDetail = ui.text("", 11, Ui.MIST, 500); taskDetail.setSingleLine(true);
        taskDetail.setEllipsize(android.text.TextUtils.TruncateAt.END);
        taskBox.addView(taskDetail, ui.margins(Ui.fill(), 0, 5, 0, 9));
        taskBar = ui.progress(0x38ffffff);
        taskBox.addView(taskBar, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ui.dp(5)));
        panel.addView(taskBox, Ui.fill());
        return panel;
    }

    /** Get update: there while a newer version is on the releases page, which Android won't let the launcher install itself. */
    private TextView updateButton() {
        TextView b = ui.text("Get update", 13, Ui.SUN_TEXT, 750);
        b.setGravity(Gravity.CENTER); b.setSingleLine(true);
        // See-through over the bar, tinted the sun's yellow.
        b.setBackground(Ui.states(ui.round(0x33ffc75a, 10, Ui.SUN, 1), ui.round(0x59ffc75a, 10, Ui.SUN, 1),
            ui.round(0x40ffc75a, 10, Color.WHITE, 2.5f)));
        b.setPadding(ui.dp(14), ui.dp(8), ui.dp(14), ui.dp(8));
        b.setFocusable(true); b.setClickable(true);
        b.setOnClickListener(v -> open(prefs.getString("update_url", SOURCE + "/releases")));
        b.setVisibility(View.GONE);
        return b;
    }
    /** Looks for a newer release at most every few hours, in the background; offline, it tries again next time. */
    private void checkForUpdate() {
        if (UpdateCheck.RELEASES.isEmpty()) return;
        showUpdate();
        long now = System.currentTimeMillis();
        if (Math.abs(now - prefs.getLong("update_checked", 0)) < UpdateCheck.INTERVAL_MS) return;
        new Thread(() -> {
            try {
                UpdateCheck.Release newer = UpdateCheck.newer(releases(), BuildConfig.VERSION_CODE, UpdateCheck.isPreview(BuildConfig.VERSION_NAME));
                SharedPreferences.Editor edit = prefs.edit().putLong("update_checked", now);
                if (newer == null) edit.remove("update_tag").remove("update_url");
                else edit.putString("update_tag", newer.tag).putString("update_url", newer.url);
                edit.apply();
                runOnUiThread(this::showUpdate);
            } catch (Exception ignored) {}
        }, "update-check").start();
    }
    private static List<UpdateCheck.Release> releases() throws IOException, org.json.JSONException {
        java.net.HttpURLConnection c = (java.net.HttpURLConnection) new java.net.URL(UpdateCheck.RELEASES).openConnection();
        try {
            c.setConnectTimeout(15000); c.setReadTimeout(15000);
            c.setRequestProperty("Accept", "application/vnd.github+json");
            c.setRequestProperty("User-Agent", "Super Mario Eclipse DS for Android");
            if (c.getResponseCode() != 200) throw new IOException("GitHub answered " + c.getResponseCode());
            ByteArrayOutputStream body = new ByteArrayOutputStream();
            try (InputStream in = c.getInputStream()) { copy(in, body, 4L << 20); }
            org.json.JSONArray list = new org.json.JSONArray(body.toString("UTF-8"));
            List<UpdateCheck.Release> releases = new ArrayList<>();
            for (int i = 0; i < list.length(); i++) {
                org.json.JSONObject r = list.getJSONObject(i);
                if (!r.optBoolean("draft"))
                    releases.add(new UpdateCheck.Release(r.optString("tag_name"), r.optString("html_url"), r.optBoolean("prerelease")));
            }
            return releases;
        } finally { c.disconnect(); }
    }
    private void showUpdate() {
        String tag = prefs.getString("update_tag", null);
        boolean show = tag != null && UpdateCheck.versionCode(tag) > BuildConfig.VERSION_CODE;
        update.setVisibility(show ? View.VISIBLE : View.GONE);
        device.setVisibility(show ? View.GONE : View.VISIBLE);
        if (show) update.setContentDescription("Get update: version " + tag.substring(1) + " is out");
    }

    private LinearLayout statusBar() {
        LinearLayout bar = new LinearLayout(this);
        bar.setGravity(Gravity.CENTER_VERTICAL); bar.setPadding(ui.dp(22), 0, ui.dp(22), 0);
        bar.setMinimumHeight(ui.dp(34));
        bar.setBackgroundColor(0xb30f2a3f);
        statusDot = new View(this);
        bar.addView(statusDot, new LinearLayout.LayoutParams(ui.dp(8), ui.dp(8)));
        statusText = ui.text("", 12, 0xf2ffffff, 600); statusText.setSingleLine(true);
        statusText.setEllipsize(android.text.TextUtils.TruncateAt.END);
        bar.addView(statusText, ui.margins(Ui.share(1), 9, 0, 12, 0));
        hints = new LinearLayout(this); hints.setGravity(Gravity.CENTER_VERTICAL);
        hint("A", "Select"); hint("B", "Back"); hint("Start", "Settings");
        bar.addView(hints);
        TextView own = ui.text("Bring your own disc · No game data included", 11, 0xffa9c3cc, 500);
        own.setSingleLine(true);
        bar.addView(own, ui.margins(Ui.wrap(), 14, 0, 0, 0));
        return bar;
    }
    private void hint(String key, String action) {
        TextView chip = ui.text(key, 10, Color.WHITE, 750);
        chip.setBackground(ui.round(0x1affffff, 4, 0x55ffffff, 1)); chip.setPadding(ui.dp(5), ui.dp(2), ui.dp(5), ui.dp(2));
        hints.addView(chip, ui.margins(Ui.wrap(), hints.getChildCount() == 0 ? 0 : 10, 0, 5, 0));
        hints.addView(ui.text(action, 11, 0xffd2eaf0, 500));
    }
    private void status(String text, int dot) {
        statusText.setText(text);
        GradientDrawable d = new GradientDrawable(); d.setShape(GradientDrawable.OVAL); d.setColor(dot);
        statusDot.setBackground(d);
    }
    /** A message over the art for a few seconds, for what just happened. */
    private void notice(String text) {
        notice.setText(text == null ? "Something went wrong." : text);
        notice.removeCallbacks(hideNotice); notice.animate().cancel();
        if (notice.getVisibility() != View.VISIBLE) { notice.setAlpha(0); notice.setTranslationY(-ui.dp(8)); notice.setVisibility(View.VISIBLE); }
        notice.animate().alpha(1).translationY(0).setDuration(200);
        notice.postDelayed(hideNotice, 6000);
    }

    // ----- Settings

    private FrameLayout settings() {
        FrameLayout layer = new FrameLayout(this);
        layer.setBackgroundColor(0x8c071a2a); layer.setVisibility(View.GONE);
        layer.setClickable(true); layer.setOnClickListener(v -> closeSettings());
        settingsCard = new LinearLayout(this);
        settingsCard.setBackground(ui.round(Ui.PAGE, 18)); settingsCard.setClipToOutline(true);
        settingsCard.setElevation(ui.dp(24)); settingsCard.setClickable(true);
        FrameLayout.LayoutParams at = matchParent();
        at.setMargins(ui.dp(26), ui.dp(12), ui.dp(26), ui.dp(12));
        layer.addView(settingsCard, at);

        LinearLayout side = new LinearLayout(this); side.setOrientation(LinearLayout.VERTICAL);
        side.setBackgroundColor(Ui.CARD); side.setPadding(ui.dp(16), ui.dp(18), ui.dp(16), ui.dp(14));
        side.addView(ui.eyebrow("Preferences", Ui.TEAL), ui.margins(Ui.wrap(), 6, 0, 0, 0));
        side.addView(ui.text("Settings", 24, Ui.INK, 800), ui.margins(Ui.wrap(), 6, 6, 0, 0));
        side.addView(new View(this), new LinearLayout.LayoutParams(1, ui.dp(10)));
        ScrollView railScroll = new ScrollView(this); railScroll.setVerticalScrollBarEnabled(false);
        LinearLayout rail = new LinearLayout(this); rail.setOrientation(LinearLayout.VERTICAL);
        railScroll.addView(rail);
        side.addView(railScroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        settingsCard.addView(side, new LinearLayout.LayoutParams(ui.dp(200), ViewGroup.LayoutParams.MATCH_PARENT));
        settingsCard.addView(ui.divider(Ui.BORDER), new LinearLayout.LayoutParams(1, ViewGroup.LayoutParams.MATCH_PARENT));

        LinearLayout main = new LinearLayout(this); main.setOrientation(LinearLayout.VERTICAL);
        LinearLayout head = new LinearLayout(this); head.setGravity(Gravity.CENTER_VERTICAL);
        head.setPadding(ui.dp(24), ui.dp(14), ui.dp(14), ui.dp(8));
        pageTitle = ui.text("", 21, Ui.INK, 800);
        head.addView(pageTitle, Ui.share(1));
        head.addView(ui.text("Changes save automatically", 12, Ui.FAINT, 500), ui.margins(Ui.wrap(), 12, 0, 14, 0));
        ImageView close = ui.iconButton(R.drawable.ic_close, 0xff31545b, ui.subtleBackground(), 8);
        close.setContentDescription("Close settings");
        close.setOnClickListener(v -> closeSettings());
        head.addView(close, new LinearLayout.LayoutParams(ui.dp(38), ui.dp(38)));
        main.addView(head, Ui.fill());
        pageScroll = new ScrollView(this);
        FrameLayout holder = new FrameLayout(this);
        holder.setPadding(ui.dp(24), ui.dp(2), ui.dp(24), ui.dp(20));
        pageScroll.addView(holder);
        main.addView(pageScroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        settingsCard.addView(main, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1));

        page(rail, holder, "Gameplay", gameplayPage());
        page(rail, holder, "Controls", controlsPage());
        page(rail, holder, "Graphics", graphicsPage());
        page(rail, holder, "Performance", performancePage());
        page(rail, holder, "Saves & data", dataPage());
        page(rail, holder, "About", aboutPage());
        return layer;
    }
    private void page(LinearLayout rail, FrameLayout holder, String name, View content) {
        final int index = pages.size();
        TextView item = ui.text(name, 14, Ui.BODY, 650);
        item.setPadding(ui.dp(12), ui.dp(8), ui.dp(12), ui.dp(8));
        item.setFocusable(true); item.setClickable(true);
        android.graphics.drawable.StateListDrawable bg = new android.graphics.drawable.StateListDrawable();
        bg.addState(new int[]{android.R.attr.state_focused}, ui.round(Ui.TEAL_SOFT, 9, Ui.TEAL, 2));
        bg.addState(new int[]{android.R.attr.state_selected}, ui.round(Ui.TEAL_SOFT, 9));
        bg.addState(new int[]{android.R.attr.state_pressed}, ui.round(0xfff0f6f5, 9));
        bg.addState(new int[]{}, new GradientDrawable());
        item.setBackground(bg);
        item.setTextColor(new android.content.res.ColorStateList(new int[][]{{android.R.attr.state_selected}, {}},
            new int[]{Ui.TEAL_DARK, Ui.BODY}));
        // A controller moves through the pages by moving through this list,
        // and A goes into the page.
        item.setOnFocusChangeListener((v, focused) -> { if (focused) showPage(index); });
        item.setOnClickListener(v -> {
            showPage(index);
            if (!v.isInTouchMode()) content.requestFocus(View.FOCUS_RIGHT);
        });
        rail.addView(item, ui.margins(Ui.fill(), 0, 0, 0, 2));
        railItems.add(item); pages.add(content); pageNames.add(name);
        content.setVisibility(View.GONE);
        holder.addView(content, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }
    private void showPage(int index) {
        for (int i = 0; i < pages.size(); i++) {
            pages.get(i).setVisibility(i == index ? View.VISIBLE : View.GONE);
            railItems.get(i).setSelected(i == index);
        }
        pageTitle.setText(pageNames.get(index));
        pageScroll.scrollTo(0, 0);
    }
    private boolean settingsOpen() { return settingsLayer.getVisibility() == View.VISIBLE; }
    private void openSettings(int page) {
        showPage(page);
        if (!settingsOpen()) {
            settingsLayer.setVisibility(View.VISIBLE); settingsLayer.setAlpha(0);
            settingsLayer.animate().alpha(1).setDuration(180);
            settingsCard.setScaleX(0.97f); settingsCard.setScaleY(0.97f);
            settingsCard.animate().scaleX(1).scaleY(1).setDuration(220);
            if (Build.VERSION.SDK_INT >= 31)
                scene.setRenderEffect(RenderEffect.createBlurEffect(ui.dp(10), ui.dp(10), Shader.TileMode.CLAMP));
            scene.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
            setFocusable(home, false);
        }
        railItems.get(page).requestFocus();
    }
    private void closeSettings() {
        if (!settingsOpen()) return;
        settingsLayer.animate().alpha(0).setDuration(150).withEndAction(() -> settingsLayer.setVisibility(View.GONE));
        if (Build.VERSION.SDK_INT >= 31) scene.setRenderEffect(null);
        scene.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_AUTO);
        setFocusable(home, true);
        play.requestFocus();
    }
    // Keeps a controller's focus inside settings while they are open.
    private static void setFocusable(ViewGroup group, boolean on) {
        group.setDescendantFocusability(on ? ViewGroup.FOCUS_AFTER_DESCENDANTS : ViewGroup.FOCUS_BLOCK_DESCENDANTS);
    }

    private LinearLayout pageColumn() { LinearLayout page = new LinearLayout(this); page.setOrientation(LinearLayout.VERTICAL); return page; }
    /** A white card of settings, with an optional heading. */
    private LinearLayout section(LinearLayout page, String title) {
        LinearLayout section = new LinearLayout(this); section.setOrientation(LinearLayout.VERTICAL);
        section.setBackground(ui.round(Ui.CARD, 12, Ui.BORDER, 1));
        section.setPadding(ui.dp(8), ui.dp(title == null ? 4 : 12), ui.dp(8), ui.dp(4));
        if (title != null) section.addView(ui.text(title, 15, Ui.INK, 750), ui.margins(Ui.wrap(), 10, 0, 0, 4));
        page.addView(section, ui.margins(Ui.fill(), 0, 0, 0, 12));
        return section;
    }
    /** A setting: its name and what it does, and its control on the right. */
    private LinearLayout row(LinearLayout section, String title, String detail, View control) {
        if (section.getChildCount() > (section.getChildAt(0) instanceof LinearLayout ? 0 : 1))
            section.addView(ui.divider(Ui.DIVIDER), ui.margins(new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 1), 10, 0, 10, 0));
        LinearLayout row = new LinearLayout(this); row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(ui.dp(10), ui.dp(11), ui.dp(10), ui.dp(11)); row.setMinimumHeight(ui.dp(54));
        LinearLayout words = new LinearLayout(this); words.setOrientation(LinearLayout.VERTICAL);
        titleLine = new LinearLayout(this); titleLine.setGravity(Gravity.CENTER_VERTICAL);
        titleLine.addView(ui.text(title, 14, Ui.BODY, 650));
        words.addView(titleLine);
        rowDetail = ui.text(detail == null ? "" : detail, 12, Ui.FAINT, 500);
        rowDetail.setLineSpacing(0, 1.2f); rowDetail.setVisibility(detail == null ? View.GONE : View.VISIBLE);
        words.addView(rowDetail, ui.margins(Ui.fill(), 0, 4, 0, 0));
        row.addView(words, Ui.share(1));
        if (control != null) row.addView(control, ui.margins(Ui.wrap(), 16, 0, 0, 0));
        section.addView(row, Ui.fill());
        return row;
    }
    private Switch switchRow(LinearLayout section, String title, String detail, String key, boolean fallback) {
        Switch toggle = ui.toggle();
        toggle.setChecked(prefs.getBoolean(key, fallback));
        LinearLayout row = row(section, title, detail, toggle);
        row.setBackground(ui.row()); row.setFocusable(true); row.setClickable(true);
        row.setOnClickListener(v -> { toggle.toggle(); prefs.edit().putBoolean(key, toggle.isChecked()).apply(); });
        return toggle;
    }
    private void choiceRow(LinearLayout section, String title, String detail, String key, String[] values, String[] labels, String fallback) {
        String value = prefs.getString(key, fallback);
        int selected = 0;
        for (int i = 0; i < values.length; i++) if (values[i].equals(value)) selected = i;
        row(section, title, detail, ui.segmented(labels, selected, i -> prefs.edit().putString(key, values[i]).apply()));
    }
    private TextView actionRow(LinearLayout section, String title, String detail, String label, Runnable action) {
        TextView button = ui.subtle(label);
        button.setOnClickListener(v -> { if (!busy) action.run(); });
        row(section, title, detail, button);
        return button;
    }

    private View gameplayPage() {
        LinearLayout page = pageColumn();
        LinearLayout play = section(page, null);
        choiceRow(play, "Frame rate", "60 is smoother; 30 is the GameCube's own speed and easier on the battery.",
            "frame_rate", new String[]{"30", "60"}, new String[]{"30 FPS", "60 FPS"}, "60");
        choiceRow(play, "Volume", null, "volume", new String[]{"0", "25", "50", "75", "100"},
            new String[]{"Off", "25", "50", "75", "100"}, "100");
        // Super Mario Eclipse has no language packs; its own text is English.
        if (!BuildConfig.ECLIPSE) languageRow(play);
        LinearLayout camera = section(page, "Camera");
        switchRow(camera, "Invert left/right", "Turns the camera the other way when you push the C-stick sideways.", "camera_invert_x", false);
        switchRow(camera, "Invert up/down", "Tilts the camera the other way when you push the C-stick up or down.", "camera_invert_y", false);
        return page;
    }
    /** Language: English, the disc's own, or one of the game's language packs, each in its own name. */
    private void languageRow(LinearLayout section) {
        String[] labels = new String[languages.size() + 1];
        labels[0] = "English";
        int selected = 0;
        for (int i = 0; i < languages.size(); i++) {
            labels[i + 1] = languages.get(i).name;
            if (languages.get(i).code.equals(prefs.getString("language", "en"))) selected = i + 1;
        }
        row(section, "Language", "", ui.dropdown(labels, selected, i -> {
            prefs.edit().putString("language", i == 0 ? "en" : languages.get(i - 1).code).apply();
            refreshLanguage();
        }));
        languageDetail = rowDetail; languageDetail.setVisibility(View.VISIBLE);
    }
    /** The chosen language's pack, or null for English. */
    private LanguagePack chosenLanguage() {
        if (BuildConfig.ECLIPSE) return null;
        String code = prefs.getString("language", "en");
        for (LanguagePack pack : languages) if (pack.code.equals(code)) return pack;
        return null;
    }
    private void refreshLanguage() {
        if (languageDetail == null) return;
        LanguagePack pack = chosenLanguage();
        languageDetail.setText(pack == null
            ? "Plays the game's text, menus and pictures in another language. Its pack downloads before the game starts. Your saves work in every language."
            : pack.installed(game) ? pack.name + " is downloaded. Your saves work in every language."
            : "The " + pack.name + " language pack (about " + pack.sizeText() + ") downloads before the game starts.");
    }
    private View controlsPage() {
        LinearLayout page = pageColumn();
        LinearLayout pads = section(page, null);
        actionRow(pads, "Controller configuration", "Assign buttons for a controller the game doesn't set up well by itself.",
            "Configure", () -> startActivity(new Intent(this, ControllerConfigActivity.class)));
        switchRow(pads, "Touch screen controls", "Shows a GameCube controller on the screen. It hides while a controller is used, and comes back when you touch the screen.",
            "touch_controls", false);
        actionRow(pads, "Input test", "Shows what your controllers and keyboards send, to find out why a button does nothing.",
            "Open", () -> startActivity(new Intent(this, InputMonitorActivity.class)));
        return page;
    }
    private View graphicsPage() {
        LinearLayout page = pageColumn();
        LinearLayout screens = section(page, "Dual screen");
        actionRow(screens, "Screen setup", "", "Configure",
            () -> startActivity(new Intent(this, ScreenSetupActivity.class)));
        screenSetupDetail = rowDetail;
        screenSetupDetail.setVisibility(View.VISIBLE);
        refreshScreenSetupSummary();
        LinearLayout picture = section(page, null);
        choiceRow(picture, "Picture sharpness", "Sharper settings render the game at a higher resolution and need more of the graphics chip.",
            "resolution", new String[]{"1", "2", "3", "4"}, new String[]{"1×", "2×", "3×", "4×"}, "1");
        choiceRow(picture, "Aspect ratio", "16:9 fills a wide screen; 4:3 is the GameCube's picture.",
            "widescreen", new String[]{"off", "16:9"}, new String[]{"4:3", "16:9"}, "16:9");
        LinearLayout hd = section(page, null);
        hdSwitch = switchRow(hd, "HD textures", "", "hd_textures", false);
        hdBadge = ui.badge("", 0, 0);
        titleLine.addView(hdBadge, ui.margins(Ui.wrap(), 8, 0, 0, 0));
        hdDetail = rowDetail; hdDetail.setVisibility(View.VISIBLE);
        LinearLayout actions = new LinearLayout(this); actions.setGravity(Gravity.CENTER_VERTICAL);
        actions.setPadding(ui.dp(10), 0, ui.dp(10), ui.dp(12));
        hdBar = ui.progress(Ui.DIVIDER); hdBar.setVisibility(View.INVISIBLE);
        actions.addView(hdBar, new LinearLayout.LayoutParams(0, ui.dp(5), 1));
        hdButton = ui.solid("");
        hdButton.setOnClickListener(v -> hdAction());
        actions.addView(hdButton, ui.margins(Ui.wrap(), 16, 0, 0, 0));
        hd.addView(actions, Ui.fill());
        return page;
    }
    private View performancePage() {
        LinearLayout page = pageColumn();
        LinearLayout speed = section(page, "Speed");
        switchRow(speed, "Android performance hints", "Lets supported devices schedule the CPU for each frame's work. It doesn't force clock speeds.", "performance_hints", true);
        switchRow(speed, "Use performance CPU cores", "Keeps the game on the fastest group of CPU cores. Turn it off to save battery.", "performance_cores", true);
        switchRow(speed, "Request performance headroom", "Asks Android to finish each frame's work with time to spare. An experiment; off by default.", "performance_headroom", false);
        switchRow(speed, "Match display refresh to game FPS", "Asks Android to run the screen at the game's frame rate, on Android 11 or newer.", "match_display_rate", false);
        LinearLayout measure = section(page, "Measuring");
        switchRow(measure, "Show performance overlay", "Shows the frame rate and frame times over the game.", "performance_overlay", false);
        switchRow(measure, "Log performance timings", "Writes frame timings to the game log, to export from Saves & data.", "timing_log", false);
        return page;
    }
    private View dataPage() {
        LinearLayout page = pageColumn();
        LinearLayout discs = section(page, "Game disc");
        discButton = actionRow(discs, "Disc image (GMSE04 or GMSE01)", "", "Import", () -> pick(DISC));
        discDetail = rowDetail; discDetail.setVisibility(View.VISIBLE);
        xdeltaButton = actionRow(discs, "Local v1.1.0 .xdelta patch", "", "Select .xdelta", () -> {
            if (!discImporter.needsPatch()) {
                notice(discImporter.isReady()
                    ? "Super Mario Eclipse (GMSE04) is already installed."
                    : "Import a North American GMSE01 rev 0 Super Mario Sunshine ISO first.");
                return;
            }
            pick(IMPORT_XDELTA);
        });
        xdeltaDetail = rowDetail; xdeltaDetail.setVisibility(View.VISIBLE);
        String saveName = "eclipse-ds";
        LinearLayout saves = section(page, "Save manager");
        actionRow(saves, "Import Dolphin save (.gci)", "Imports a GMSE04 Dolphin .gci save into Slot A without altering your source file. Previous saves stay in a local backup.",
            "Import .gci", () -> pick(IMPORT_SAVE));
        actionRow(saves, "Export Dolphin save (.gci)", "Exports your Super Mario Eclipse save as a standard Dolphin .gci file.",
            "Export .gci", this::beginExportGci);
        actionRow(saves, "Back up memory card (card-a .zip)", "Exports all Slot A memory card files as a .zip backup.",
            "Export .zip", () -> create(EXPORT_SAVE_ZIP, "application/zip", saveName + "-card-a.zip"));
        actionRow(saves, "Restore memory card (card-a .zip)", "Restores a card-a .zip backup (or .gci save). Previous saves stay in a local backup.",
            "Import .zip", () -> pick(IMPORT_SAVE));
        LinearLayout help = section(page, "Problems");
        actionRow(help, "Game log", "Saves the last game's log, to share when reporting a problem.",
            "Export", () -> create(EXPORT_LOG, "text/plain", saveName + "-game.log"));
        TextView privacy = ui.text("Disc images, cached maps, settings, and saves are stored privately and persist across app updates; uninstalling removes them.", 12, Ui.MUTED, 500);
        privacy.setLineSpacing(0, 1.2f);
        page.addView(privacy, ui.margins(Ui.fill(), 4, 0, 4, 0));
        return page;
    }
    private View aboutPage() {
        LinearLayout page = pageColumn();
        LinearLayout about = section(page, null);
        row(about, "Super Mario Eclipse DS", BuildInfo.summary(), null);
        if (BuildConfig.ECLIPSE)
            row(about, "Super Mario Eclipse", EclipseDisc.NAME + " by the Eclipse Team, from GameBanana, patched into your own disc.", null);
        row(about, "Super Mario Sunshine PC port", "The game runs natively, built from the Super Mario Sunshine decompilation. No game data is included: it plays your own disc image.", null);
        LinearLayout links = section(page, null);
        actionRow(links, "Discord", "Talk with other players, and report problems.", "Open", () -> open(DISCORD));
        actionRow(links, "Source code", "The launcher and its release notes.", "Open", () -> open(SOURCE));
        return page;
    }
    private void open(String url) {
        try { startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url))); }
        catch (android.content.ActivityNotFoundException e) { notice("No app here can open " + url); }
    }

    // ----- Controllers: Start opens settings, and B (Back) closes them.

    @Override public boolean onKeyDown(int keyCode, KeyEvent event) {
        if ((keyCode == KeyEvent.KEYCODE_BUTTON_START || keyCode == KeyEvent.KEYCODE_MENU) && event.getRepeatCount() == 0) {
            if (settingsOpen()) closeSettings(); else openSettings(GAMEPLAY);
            return true;
        }
        if (keyCode == KeyEvent.KEYCODE_BUTTON_B && settingsOpen()) { closeSettings(); return true; }
        return super.onKeyDown(keyCode, event);
    }
    @SuppressWarnings("deprecation")
    @Override public void onBackPressed() { if (settingsOpen()) closeSettings(); else super.onBackPressed(); }
    private boolean controllerConnected() {
        for (int id : InputDevice.getDeviceIds()) {
            InputDevice device = InputDevice.getDevice(id);
            if (device != null && !device.isVirtual() && (device.getSources() & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD) return true;
        }
        return false;
    }

    @Override protected void onResume() {
        super.onResume();
        hints.setVisibility(controllerConnected() ? View.VISIBLE : View.GONE);
        if (!busy) refresh();
        checkForUpdate();
        if (!settingsOpen() && getCurrentFocus() == null) play.requestFocus();
    }
    @Override protected void onDestroy() { io.shutdown(); super.onDestroy(); }

    // ----- What Play does: the next setup step, until the game is ready.

    private void playAction() {
        if (busy) return;
        if (discImporter.isReady()) launch();
        else if (BuildConfig.ECLIPSE && discImporter.needsPatch()) eclipseAction();
        else pick(DISC);
    }
    private void launch() {
        if (prefs.getBoolean("hd_textures", false) && !textures.installed()) {
            notice("HD textures are on but not downloaded. Download them, or turn them off.");
            openSettings(GRAPHICS);
            return;
        }
        LanguagePack language = chosenLanguage();
        if (language != null && !language.installed(game)) { installLanguage(language); return; }
        try {
            writeSettings();
            Intent launch = new Intent(this, GameActivity.class);
            if (BuildConfig.DEBUG && getIntent().hasExtra("testEnvironment"))
                launch.putExtra("testEnvironment", getIntent().getStringArrayExtra("testEnvironment"));
            if (BuildConfig.DEBUG) launch.putExtra("gxSelftest", getIntent().getBooleanExtra("gxSelftest", false));
            startGameOnPreferredDisplay(launch);
        }
        catch (IOException e) { notice(e.getMessage()); }
    }
    private void startGameOnPreferredDisplay(Intent launch) {
        android.hardware.display.DisplayManager dm = getSystemService(android.hardware.display.DisplayManager.class);
        ScreenSetupStore.Config cfg = ScreenSetupStore.load(new File(root, ScreenSetupStore.FILE_NAME));
        DisplayResolver.Resolution resolved = DisplayResolver.resolveForLaunch(
            ScreenSetupActivity.queryDisplays(dm), cfg);
        int localDisplayId = ScreenSetupActivity.currentDisplayId(this);
        if (resolved.dualScreenActive && resolved.gameDisplayId >= 0 && resolved.gameDisplayId != localDisplayId) {
            try {
                android.app.ActivityOptions opts = android.app.ActivityOptions.makeBasic();
                opts.setLaunchDisplayId(resolved.gameDisplayId);
                launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                startActivity(launch, opts.toBundle());
                return;
            } catch (RuntimeException ignored) {
                // Fall back to default launch display if OEM restricts setLaunchDisplayId.
            }
        }
        startActivity(launch);
    }
    private void refreshScreenSetupSummary() {
        if (screenSetupDetail == null) return;
        ScreenSetupStore.Config cfg = ScreenSetupStore.load(new File(root, ScreenSetupStore.FILE_NAME));
        android.hardware.display.DisplayManager dm = getSystemService(android.hardware.display.DisplayManager.class);
        List<DisplayResolver.DisplayInfo> displays = ScreenSetupActivity.queryDisplays(dm);
        DisplayResolver.Resolution resolved = DisplayResolver.resolveForLaunch(displays, cfg);
        String active = resolved.dualScreenActive
            ? "Dual-screen ready (Game #" + resolved.gameDisplayId + ", Companion #" + resolved.companionDisplayId + ")"
            : "Single-screen mode (Classic Top HUD fallback)";
        screenSetupDetail.setText(cfg.summary() + " · " + active);
    }
    /** Downloads the chosen language's pack, then starts the game in it. */
    private void installLanguage(LanguagePack pack) {
        startTask("Installing " + pack.name, null);
        taskProgress("Downloading " + pack.name + "…");
        io.execute(() -> {
            String failure = null;
            try { pack.install(game, text -> runOnUiThread(() -> taskProgress(text))); }
            catch (Exception e) { failure = e.getMessage() == null ? e.getClass().getSimpleName() : e.getMessage().replaceAll("\\.$", ""); }
            final String error = failure;
            runOnUiThread(() -> {
                endTask();
                if (error == null) launch();
                else notice("The " + pack.name + " language pack could not be downloaded (" + error
                    + "). Choose Play to try again, or choose English under Settings → Gameplay.");
            });
        });
    }
    private void writeSettings() throws IOException {
        ControllerProfiles.writeGameFile(this);
        String text = "frame_rate=" + prefs.getString("frame_rate", "60") + "\nresolution=" + prefs.getString("resolution", "1")
            + "\nwidescreen=" + prefs.getString("widescreen", "16:9") + "\nvolume=" + prefs.getString("volume", "100")
            + "\nmsaa=0\nfullscreen=on\nvsync=on\n"
            + "language=" + (chosenLanguage() == null ? "en" : chosenLanguage().code) + "\n"
            // The touch controls are a GameCube controller, so the game shows its own buttons.
            + "button_prompts=" + (prefs.getBoolean("touch_controls", false) ? "gamecube" : "auto") + "\n"
            // A GPU without BC7 gets the pack decoded to RGBA; images held so
            // are halved past 1024x1024 texels, keeping Delfino Plaza near 560
            // MiB (1.1 GiB at 2048). Blocks the GPU takes stay whole.
            + "texture_packs=" + (prefs.getBoolean("hd_textures", false)
                ? "on\ntexture_pack_max_size=1024\ntexture_pack_mb=1024" : "off") + "\n"
            + "camera_invert_x=" + (prefs.getBoolean("camera_invert_x", false) ? "1" : "0")
            + "\ncamera_invert_y=" + (prefs.getBoolean("camera_invert_y", false) ? "1" : "0") + "\n"
            + "SMS_ANDROID_PERFORMANCE_HINTS=" + (prefs.getBoolean("performance_hints", true) ? "1" : "0")
            + "\nSMS_ANDROID_PERFORMANCE_CORES=" + (prefs.getBoolean("performance_cores", true) ? "1" : "0")
            + "\nSMS_ANDROID_PERFORMANCE_HEADROOM=" + (prefs.getBoolean("performance_headroom", false) ? "1" : "0")
            + "\nSMS_TIMING_LOG=" + (prefs.getBoolean("timing_log", false) ? "1" : "0")
            + "\nSMS_OVERLAY=" + (prefs.getBoolean("performance_overlay", false) ? "1" : "0") + "\n";
        try (FileOutputStream out = new FileOutputStream(new File(game, "settings.txt"))) { out.write(text.getBytes(java.nio.charset.StandardCharsets.UTF_8)); }
    }
    private void refresh() {
        refreshScreenSetupSummary();
        boolean ready = discImporter.isReady();
        boolean needsPatch = BuildConfig.ECLIPSE && discImporter.needsPatch();
        long size = ready ? disc.length() / 1048576 : 0;
        stepBox.setVisibility(ready ? View.GONE : View.VISIBLE);
        playIcon.setVisibility(ready ? View.VISIBLE : View.GONE);
        if (ready) {
            heroText.setText("Ready when you are.");
            playLabel.setText("Play");
            status("Ready to play · GMSE04 · " + size + " MB", Ui.GOOD);
        } else if (needsPatch) {
            long partial = eclipse.partialBytes();
            heroText.setText("Your North American Super Mario Sunshine disc (GMSE01) is staged. Apply the official Eclipse v1.1.0 .xdelta patch or download it to finish.");
            stepLabel.setText("Step 2 of 2");
            stepText.setText(partial > 0
                ? "Continue downloading Eclipse v1.1.0 · " + TexturePack.mb(partial) + " MB so far"
                : "Download Eclipse v1.1.0 (~" + TexturePack.mb(EclipseDisc.SIZE) + " MB; allow "
                    + (EclipseDisc.SIZE + EclipseDisc.RESULT_SIZE + (1L << 30) - 1) / (1L << 30) + " GB free) or select your local v1.1.0 .xdelta patch");
            stepLink.setText("Have v1.1.0.xdelta on this device? Select local .xdelta patch");
            stepLink.setVisibility(View.VISIBLE);
            stepLinkAlt.setText("Or import a pre-patched GMSE04 Eclipse v1.1.0 ISO directly");
            stepLinkAlt.setVisibility(View.VISIBLE);
            playLabel.setText(partial > 0 ? "Continue download" : "Download & patch");
            status("Almost ready: apply Eclipse v1.1.0 patch", Ui.SUN);
        } else {
            heroText.setText("Import your pre-patched Super Mario Eclipse v1.1.0 ISO (GMSE04) to play immediately, or a vanilla US rev 0 GMSE01 ISO to patch on device.");
            stepLabel.setText("Setup");
            stepText.setText("Select a pre-patched GMSE04 v1.1.0 ISO (recommended — ready immediately), or a vanilla US rev 0 GMSE01 ISO.");
            stepLink.setVisibility(View.GONE);
            stepLinkAlt.setVisibility(View.GONE);
            playLabel.setText("Import disc image");
            status("Import a GMSE04 v1.1.0 (or GMSE01 rev 0) disc image", 0xff9fb3bc);
        }
        discDetail.setText(ready
            ? "Super Mario Eclipse v1.1.0 (GMSE04) · " + size + " MB"
            : needsPatch ? "Vanilla Super Mario Sunshine (GMSE01 rev 0) staged — ready for v1.1.0 .xdelta patch"
            : "Not imported yet — supports direct GMSE04 v1.1.0 ISO or GMSE01 rev 0 ISO");
        discButton.setText(ready ? "Replace" : "Import");
        if (xdeltaDetail != null && xdeltaButton != null) {
            xdeltaDetail.setText(needsPatch
                ? "Select an official Super Mario Eclipse v1.1.0 .xdelta file to patch your staged GMSE01 disc offline."
                : ready ? "Not needed — GMSE04 v1.1.0 disc is already installed."
                : "Available after importing a vanilla US rev 0 GMSE01 ISO.");
            xdeltaButton.setEnabled(needsPatch);
            xdeltaButton.setAlpha(needsPatch ? 1f : 0.55f);
        }
        refreshTextures();
        refreshLanguage();
    }

    // ----- Long work (imports, downloads), shown under Play.

    private void startTask(String title, Runnable stop) {
        busy = true;
        taskTitle.setText(title); taskDetail.setText(""); taskPercent.setText("");
        taskBar.setIndeterminate(true);
        taskStopAction = stop; taskStop.setVisibility(stop == null ? View.GONE : View.VISIBLE);
        taskBox.setVisibility(View.VISIBLE);
        play.setEnabled(false); play.setAlpha(0.55f);
        status(title, Ui.SUN);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }
    private void taskProgress(String text) {
        taskDetail.setText(text); status(text, Ui.SUN);
        float done = fraction(text);
        for (ProgressBar bar : hdWorking ? new ProgressBar[]{taskBar, hdBar} : new ProgressBar[]{taskBar}) {
            bar.setIndeterminate(done < 0);
            if (done >= 0) bar.setProgress(Math.round(done * 1000));
        }
        taskPercent.setText(done < 0 ? "" : Math.round(done * 100) + "%");
        if (hdWorking) hdDetail.setText(text);
    }
    private void endTask() {
        busy = false;
        taskBox.setVisibility(View.GONE); taskStopAction = null;
        play.setEnabled(true); play.setAlpha(1);
        getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        refresh();
    }
    /** How far along a progress message is ("43%", "120 of 851 MB"), or -1. */
    static float fraction(String text) {
        Matcher m = PERCENT.matcher(text);
        if (m.find()) return Math.min(1, Integer.parseInt(m.group(1)) / 100f);
        m = AMOUNT.matcher(text);
        if (m.find()) try {
            float have = Float.parseFloat(m.group(1).replace(",", "")), total = Float.parseFloat(m.group(2).replace(",", ""));
            if (total > 0) return Math.min(1, have / total);
        } catch (NumberFormatException ignored) {}
        return -1;
    }

    private void eclipseAction() {
        if (eclipseWorking) { eclipse.stop(); taskTitle.setText("Stopping…"); return; }
        if (busy) return;
        if (!eclipse.sunshineImported()) { notice("Import your Super Mario Sunshine disc image first."); return; }
        // The release's 7z needs a 256 MB dictionary in the launcher's memory.
        if (Runtime.getRuntime().maxMemory() < (320L << 20)) {
            notice("This device gives the launcher too little memory to unpack Super Mario Eclipse. Make the Eclipse disc image with Eclipse's own patcher on a computer, and import it instead.");
            return;
        }
        eclipseWorking = true;
        startTask("Setting up Super Mario Eclipse", this::eclipseAction);
        taskProgress("Starting the download… Keep the launcher open.");
        io.execute(() -> {
            String failure = null;
            try { eclipse.install(text -> runOnUiThread(() -> taskProgress(text))); }
            catch (Exception e) { failure = e.getMessage() == null ? "Super Mario Eclipse could not be set up." : e.getMessage(); }
            final String error = failure;
            runOnUiThread(() -> {
                eclipseWorking = false;
                endTask();
                notice(error != null ? error : "Super Mario Eclipse is ready. Choose Play.");
            });
        });
    }
    private void refreshTextures() {
        if (hdWorking) return;
        long partial = textures.partialBytes();
        hdBar.setVisibility(View.INVISIBLE);
        if (textures.installed()) {
            ui.setBadge(hdBadge, "Installed", "good");
            hdDetail.setText("Downloaded · " + TexturePack.mb(textures.installedBytes()) + " MB. They look best with a sharper picture, and take longer to load.");
            hdButton.setText("Remove HD textures");
        } else if (partial > 0) {
            ui.setBadge(hdBadge, "Partly downloaded", "warn");
            hdDetail.setText(TexturePack.mb(partial) + " MB downloaded so far. Download again to continue where it stopped.");
            hdButton.setText("Continue download");
        } else {
            ui.setBadge(hdBadge, "Not downloaded", "");
            hdDetail.setText("The Super Mario Sunshine UHD Texture Pack and the port's extras. About "
                + TexturePack.mb(TexturePack.DOWNLOAD_BYTES) + " MB to download; allow "
                + (TexturePack.FREE_BYTES_NEEDED + (1L << 30) - 1) / (1L << 30) + " GB of free space.");
            hdButton.setText("Download HD textures");
        }
    }
    private void setHd(boolean on) { hdSwitch.setChecked(on); prefs.edit().putBoolean("hd_textures", on).apply(); }
    private void hdAction() {
        if (hdWorking) { textures.stop(); hdButton.setText("Stopping…"); taskTitle.setText("Stopping…"); return; }
        if (busy) return;
        boolean remove = textures.installed();
        hdWorking = true;
        startTask(remove ? "Removing HD textures" : "Downloading HD textures", remove ? null : this::hdAction);
        hdButton.setText(remove ? "Removing…" : "Stop");
        ui.setBadge(hdBadge, remove ? "Removing" : "Downloading", "warn");
        hdBar.setVisibility(View.VISIBLE);
        taskProgress(remove ? "Removing HD textures…" : "Starting the download… Keep the launcher open.");
        io.execute(() -> {
            String failure = null;
            try {
                if (remove) textures.remove();
                else textures.install(text -> runOnUiThread(() -> taskProgress(text)));
            } catch (Exception e) { failure = e.getMessage() == null ? "HD textures could not be set up." : e.getMessage(); }
            final String error = failure;
            runOnUiThread(() -> {
                hdWorking = false;
                if (remove) setHd(false);
                else if (textures.installed()) setHd(true);
                endTask();
                if (error != null) hdDetail.setText(error + "\n" + hdDetail.getText());
                notice(error != null ? error : remove ? "HD textures removed." : "HD textures are ready.");
            });
        });
    }
    private void beginExportGci() {
        try {
            List<SaveManager.CardEntry> entries = SaveManager.listEclipseEntries(card);
            if (entries.isEmpty()) {
                notice("No Super Mario Eclipse save found yet. Save in the game first.");
                return;
            }
            if (entries.size() == 1) {
                SaveManager.CardEntry only = entries.get(0);
                pendingGciExportName = only.fileName;
                create(EXPORT_SAVE_GCI, "application/octet-stream", only.gciFileName());
                return;
            }
            // Show primary game save first so players can pick between game save and module settings.
            entries.sort((a, b) -> {
                boolean ap = SaveManager.PRIMARY_SAVE_FILENAME.equals(a.fileName);
                boolean bp = SaveManager.PRIMARY_SAVE_FILENAME.equals(b.fileName);
                if (ap != bp) return ap ? -1 : 1;
                return a.fileName.compareTo(b.fileName);
            });
            String[] labels = new String[entries.size()];
            for (int i = 0; i < entries.size(); i++) {
                SaveManager.CardEntry e = entries.get(i);
                labels[i] = e.fileName + " (" + e.blocks() + (e.blocks() == 1 ? " block)" : " blocks)");
            }
            new AlertDialog.Builder(this)
                .setTitle("Export Dolphin .gci save")
                .setItems(labels, (dialog, which) -> {
                    SaveManager.CardEntry chosen = entries.get(which);
                    pendingGciExportName = chosen.fileName;
                    create(EXPORT_SAVE_GCI, "application/octet-stream", chosen.gciFileName());
                })
                .setNegativeButton("Cancel", null)
                .show();
        } catch (IOException e) {
            notice("Could not read memory card: " + e.getMessage());
        }
    }
    private void pick(int request) {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
        startActivityForResult(i, request);
    }
    private void create(int request, String type, String title) {
        startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType(type).putExtra(Intent.EXTRA_TITLE, title), request);
    }
    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (result != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        String taskLabel = request == DISC ? "Importing your disc image"
            : request == IMPORT_XDELTA ? "Applying Eclipse v1.1.0 .xdelta patch"
            : request == IMPORT_SAVE ? "Importing your save"
            : request == EXPORT_SAVE_GCI ? "Exporting Dolphin .gci save"
            : request == EXPORT_SAVE_ZIP ? "Backing up your memory card"
            : "Exporting the game log";
        startTask(taskLabel, null);
        taskProgress("Working… Keep the launcher open.");
        io.execute(() -> {
            String done;
            try {
                if (request == DISC) done = importDisc(uri);
                else if (request == IMPORT_XDELTA) done = applyLocalXdelta(uri);
                else if (request == IMPORT_SAVE) done = importSave(uri);
                else if (request == EXPORT_SAVE_GCI) done = exportSaveGci(uri);
                else if (request == EXPORT_SAVE_ZIP) { exportSaveZip(uri); done = "Memory card backup (.zip) exported."; }
                else { exportLog(uri); done = "Game log exported."; }
            } catch (Exception e) { done = "Could not finish: " + e.getMessage(); }
            final String text = done; runOnUiThread(() -> { endTask(); notice(text); });
        });
    }
    private InputStream input(Uri uri) throws IOException {
        InputStream in = getContentResolver().openInputStream(uri);
        if (in == null) throw new IOException("Document could not be opened."); return in;
    }
    private OutputStream output(Uri uri) throws IOException {
        OutputStream out = getContentResolver().openOutputStream(uri, "wt");
        if (out == null) throw new IOException("Destination could not be opened."); return out;
    }
    private static long copy(InputStream in, OutputStream out, long limit) throws IOException {
        byte[] buf = new byte[262144]; long total = 0; int n;
        while ((n = in.read(buf)) != -1) { total += n; if (total > limit) throw new IOException("File is too large."); out.write(buf, 0, n); }
        return total;
    }
    private String importDisc(Uri uri) throws IOException {
        try (InputStream in = input(uri)) {
            DiscImporter.ImportResult res = discImporter.importDisc(in, text -> runOnUiThread(() -> taskProgress(text)));
            return res.message;
        }
    }
    private String applyLocalXdelta(Uri uri) throws IOException {
        try (InputStream in = input(uri)) {
            DiscImporter.ImportResult res = discImporter.applyXdeltaPatch(in, EclipseDisc.PATCH_SIZE,
                text -> runOnUiThread(() -> taskProgress(text)));
            return res.message;
        }
    }
    private String importSave(Uri uri) throws IOException {
        try (InputStream in = input(uri)) {
            SaveManager.ImportResult res = SaveManager.importAuto(card, storage.previousSavesDir(), in);
            return res.summary;
        }
    }
    private String exportSaveGci(Uri uri) throws IOException {
        String targetName = pendingGciExportName;
        pendingGciExportName = null;
        try (OutputStream out = output(uri)) {
            SaveManager.CardEntry exported = SaveManager.exportGci(card, targetName, out);
            return "Exported Dolphin .gci save (" + exported.gciFileName() + ").";
        }
    }
    private void exportSaveZip(Uri uri) throws IOException {
        try (OutputStream out = output(uri)) {
            SaveManager.exportCardZip(card, out);
        }
    }
    private void exportLog(Uri uri) throws IOException {
        try (InputStream in = new FileInputStream(storage.gameLogFile()); OutputStream out = output(uri)) { copy(in, out, 64L << 20); }
    }
}
