package dev.eclipseds.android;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;

/**
 * Pure-Java configuration store for dual-screen setup (AYN Thor, Retroid Dual
 * Screen, AYANEO Pocket DS). Zero Android SDK dependencies so it is tested
 * directly on the host JVM and safely shared across the launcher and :game
 * processes via an atomic file in app storage.
 */
public final class ScreenSetupStore {
    public static final String FILE_NAME = "screen-setup.cfg";

    public enum Mode {
        AUTO("auto"),
        SWAP("swap"),
        EXPLICIT("explicit");

        public final String key;

        Mode(String key) {
            this.key = key;
        }

        public static Mode fromKey(String key) {
            if (key == null) return AUTO;
            String normalized = key.trim().toLowerCase(java.util.Locale.ROOT);
            for (Mode m : values()) {
                if (m.key.equals(normalized)) return m;
            }
            return AUTO;
        }
    }

    public static final class Config {
        public final Mode mode;
        public final int explicitGameDisplayId;
        public final int explicitCompanionDisplayId;
        public final boolean cleanTopHud;

        public Config(Mode mode, int explicitGameDisplayId, int explicitCompanionDisplayId, boolean cleanTopHud) {
            this.mode = mode == null ? Mode.AUTO : mode;
            this.explicitGameDisplayId = explicitGameDisplayId >= 0 ? explicitGameDisplayId : DisplayResolver.NO_DISPLAY;
            this.explicitCompanionDisplayId = explicitCompanionDisplayId >= 0 ? explicitCompanionDisplayId : DisplayResolver.NO_DISPLAY;
            this.cleanTopHud = cleanTopHud;
        }

        public static Config defaults() {
            return new Config(Mode.AUTO, DisplayResolver.NO_DISPLAY, DisplayResolver.NO_DISPLAY, true);
        }

        public String summary() {
            if (mode == Mode.SWAP) return "Swap screens (top/bottom inverted)";
            if (mode == Mode.EXPLICIT) {
                String game = explicitGameDisplayId >= 0 ? "#" + explicitGameDisplayId : "Auto";
                String comp = explicitCompanionDisplayId >= 0 ? "#" + explicitCompanionDisplayId : "Off";
                return "Custom (Game " + game + ", Companion " + comp + ")";
            }
            return "Auto (AYN Thor default)";
        }
    }

    private ScreenSetupStore() {}

    public static String serialize(Config config) {
        Config c = config == null ? Config.defaults() : config;
        return "mode=" + c.mode.key + "\n"
            + "explicit_game=" + c.explicitGameDisplayId + "\n"
            + "explicit_companion=" + c.explicitCompanionDisplayId + "\n"
            + "clean_top_hud=" + (c.cleanTopHud ? "1" : "0") + "\n";
    }

    public static Config parse(String text) {
        if (text == null || text.isEmpty()) return Config.defaults();
        Mode mode = Mode.AUTO;
        int explicitGame = DisplayResolver.NO_DISPLAY;
        int explicitCompanion = DisplayResolver.NO_DISPLAY;
        boolean cleanTop = true;

        String[] lines = text.split("\\r?\\n");
        for (String raw : lines) {
            String line = raw.trim();
            if (line.isEmpty() || line.startsWith("#")) continue;
            int eq = line.indexOf('=');
            if (eq <= 0) continue;
            String key = line.substring(0, eq).trim();
            String value = line.substring(eq + 1).trim();
            if ("mode".equals(key)) {
                mode = Mode.fromKey(value);
            } else if ("explicit_game".equals(key)) {
                explicitGame = parseDisplayId(value);
            } else if ("explicit_companion".equals(key)) {
                explicitCompanion = parseDisplayId(value);
            } else if ("clean_top_hud".equals(key)) {
                if ("0".equals(value) || "false".equalsIgnoreCase(value) || "off".equalsIgnoreCase(value)) {
                    cleanTop = false;
                } else if ("1".equals(value) || "true".equalsIgnoreCase(value) || "on".equalsIgnoreCase(value)) {
                    cleanTop = true;
                }
            }
        }
        return new Config(mode, explicitGame, explicitCompanion, cleanTop);
    }

    public static void save(File file, Config config) throws IOException {
        if (file == null) throw new IOException("Screen setup path is null");
        writeUtf8FileAtomic(file, serialize(config));
    }

    public static Config load(File file) {
        String text = readUtf8File(file);
        return text == null ? Config.defaults() : parse(text);
    }

    /**
     * Reads top_hud_mode (clean/classic) from the shared C++ companion config file
     * (filesDir/game/eclipse_ds.cfg). Returns null when the file or key is absent.
     */
    public static Boolean readCompanionTopHudClean(File companionCfg) {
        String val = readCompanionConfigValue(companionCfg, "top_hud_mode");
        if (val == null) return null;
        String norm = val.toLowerCase(java.util.Locale.ROOT);
        if ("clean".equals(norm) || "cleantop".equals(norm) || "clean_top".equals(norm) || "0".equals(norm)) {
            return Boolean.TRUE;
        }
        if ("classic".equals(norm) || "classictop".equals(norm) || "classic_top".equals(norm) || "1".equals(norm)) {
            return Boolean.FALSE;
        }
        return null;
    }

    /**
     * Atomically updates top_hud_mode in filesDir/game/eclipse_ds.cfg while preserving
     * any unrelated keys or comments managed by the C++ companion runtime.
     */
    public static void writeCompanionTopHudClean(File companionCfg, boolean cleanTop) throws IOException {
        writeCompanionConfigValue(companionCfg, "top_hud_mode", cleanTop ? "clean" : "classic");
    }

    /**
     * Reads experimental_exact_states (1/0) from filesDir/game/eclipse_ds.cfg.
     * Returns null when absent (caller treats absent as disabled / false).
     */
    public static Boolean readCompanionExperimentalExactStates(File companionCfg) {
        String val = readCompanionConfigValue(companionCfg, "experimental_exact_states");
        if (val == null) return null;
        String norm = val.toLowerCase(java.util.Locale.ROOT);
        if ("1".equals(norm) || "true".equals(norm) || "on".equals(norm) || "yes".equals(norm)) {
            return Boolean.TRUE;
        }
        if ("0".equals(norm) || "false".equals(norm) || "off".equals(norm) || "no".equals(norm)) {
            return Boolean.FALSE;
        }
        return null;
    }

    /**
     * Atomically updates experimental_exact_states in filesDir/game/eclipse_ds.cfg while
     * preserving top_hud_mode and any other companion preferences.
     */
    public static void writeCompanionExperimentalExactStates(File companionCfg, boolean enabled) throws IOException {
        writeCompanionConfigValue(companionCfg, "experimental_exact_states", enabled ? "1" : "0");
    }

    private static String readUtf8File(File file) {
        if (file == null || !file.isFile()) return null;
        long len = file.length();
        if (len <= 0 || len > 65536) return null;
        byte[] buf = new byte[(int) len];
        int offset = 0;
        try (FileInputStream in = new FileInputStream(file)) {
            while (offset < buf.length) {
                int n = in.read(buf, offset, buf.length - offset);
                if (n <= 0) break;
                offset += n;
            }
        } catch (IOException e) {
            return null;
        }
        return new String(buf, 0, offset, StandardCharsets.UTF_8);
    }

    private static void writeUtf8FileAtomic(File file, String content) throws IOException {
        if (file == null) throw new IOException("Config path is null");
        File parent = file.getParentFile();
        if (parent != null && !parent.exists() && !parent.mkdirs() && !parent.exists()) {
            throw new IOException("Could not create directory: " + parent);
        }
        byte[] bytes = content.getBytes(StandardCharsets.UTF_8);
        File tmp = new File(parent != null ? parent : new File("."), file.getName() + ".tmp");
        try (FileOutputStream out = new FileOutputStream(tmp)) {
            out.write(bytes);
            out.getFD().sync();
        }
        if (file.exists() && !tmp.renameTo(file)) {
            if (!file.delete() || !tmp.renameTo(file)) {
                tmp.delete();
                throw new IOException("Could not replace config file: " + file);
            }
        } else if (!file.exists() && !tmp.renameTo(file)) {
            tmp.delete();
            throw new IOException("Could not write config file: " + file);
        }
    }

    private static String readCompanionConfigValue(File companionCfg, String targetKey) {
        String text = readUtf8File(companionCfg);
        if (text == null) return null;
        for (String raw : text.split("\\r?\\n")) {
            String line = raw.trim();
            if (line.isEmpty() || line.startsWith("#")) continue;
            int eq = line.indexOf('=');
            if (eq <= 0) continue;
            String key = line.substring(0, eq).trim().toLowerCase(java.util.Locale.ROOT);
            if (targetKey.equals(key)) {
                return line.substring(eq + 1).trim();
            }
        }
        return null;
    }

    private static void writeCompanionConfigValue(File companionCfg, String targetKey, String value) throws IOException {
        if (companionCfg == null) throw new IOException("Companion config path is null");
        java.util.List<String> lines = new java.util.ArrayList<>();
        boolean replaced = false;
        String entry = targetKey + " = " + value;
        String existing = readUtf8File(companionCfg);
        if (existing != null) {
            for (String raw : existing.split("\\r?\\n")) {
                String trimmed = raw.trim();
                int eq = trimmed.indexOf('=');
                if (!trimmed.isEmpty() && !trimmed.startsWith("#") && eq > 0
                        && targetKey.equals(trimmed.substring(0, eq).trim().toLowerCase(java.util.Locale.ROOT))) {
                    if (!replaced) {
                        lines.add(entry);
                        replaced = true;
                    }
                    continue;
                }
                lines.add(raw);
            }
        }
        if (!replaced) {
            if (lines.isEmpty()) {
                lines.add("# Super Mario Eclipse DS companion preferences");
            }
            lines.add(entry);
        }
        StringBuilder sb = new StringBuilder();
        for (String l : lines) {
            sb.append(l).append('\n');
        }
        writeUtf8FileAtomic(companionCfg, sb.toString());
    }

    private static int parseDisplayId(String value) {
        try {
            int parsed = Integer.parseInt(value);
            return parsed >= 0 ? parsed : DisplayResolver.NO_DISPLAY;
        } catch (NumberFormatException e) {
            return DisplayResolver.NO_DISPLAY;
        }
    }
}
