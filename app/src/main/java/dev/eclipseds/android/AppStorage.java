package dev.eclipseds.android;

import java.io.File;

/**
 * Persistent app storage layout rooted at Android's Context.getFilesDir().
 * Keeping imported discs, memory card saves, settings, cached baked maps, and custom maps
 * under filesDir (never getCacheDir()) guarantees all user data persists across in-place APK updates.
 */
final class AppStorage {
    private final File root;
    private final File externalCustomMapsDir;

    AppStorage(File root) {
        this(root, null);
    }

    /**
     * @param root Android Context.getFilesDir() for private persistent discs, saves, settings, and map cache.
     * @param externalCustomMapsDir Android Context.getExternalFilesDir("custom_maps") for user-accessible
     *                              custom map packs over USB/file managers (falls back to filesDir/game/custom_maps if null).
     */
    AppStorage(File root, File externalCustomMapsDir) {
        this.root = root;
        this.externalCustomMapsDir = externalCustomMapsDir;
    }

    File rootDir() { return root; }
    File discDir() { return new File(root, "disc"); }
    File eclipseDisc() { return new File(discDir(), "game.iso"); }
    File savesDir() { return new File(root, "saves"); }
    File cardDir() { return new File(savesDir(), "card-a"); }
    File previousSavesDir() { return new File(savesDir(), "previous"); }
    File gameDir() { return new File(root, "game"); }
    File gameCacheDir() { return new File(gameDir(), "cache"); }
    File bakedMapsDir() { return new File(gameCacheDir(), "baked_maps"); }
    File customMapsDir() {
        return externalCustomMapsDir != null ? externalCustomMapsDir : new File(gameDir(), "custom_maps");
    }
    File settingsFile() { return new File(gameDir(), "settings.txt"); }
    File companionConfigFile() { return new File(gameDir(), "eclipse_ds.cfg"); }
    File gameLogFile() { return new File(gameDir(), "game.log"); }

    /** Non-destructively creates all persistent directories without altering existing files. */
    void ensureDirectories() {
        discDir().mkdirs();
        cardDir().mkdirs();
        gameDir().mkdirs();
        gameCacheDir().mkdirs();
        bakedMapsDir().mkdirs();
        customMapsDir().mkdirs();
    }
}
