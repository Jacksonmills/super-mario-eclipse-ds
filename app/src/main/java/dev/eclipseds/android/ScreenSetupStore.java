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
        File parent = file.getParentFile();
        if (parent != null && !parent.exists() && !parent.mkdirs() && !parent.exists()) {
            throw new IOException("Could not create directory: " + parent);
        }
        byte[] bytes = serialize(config).getBytes(StandardCharsets.UTF_8);
        File tmp = new File(parent != null ? parent : new File("."), file.getName() + ".tmp");
        try (FileOutputStream out = new FileOutputStream(tmp)) {
            out.write(bytes);
            out.getFD().sync();
        }
        if (file.exists() && !tmp.renameTo(file)) {
            if (!file.delete() || !tmp.renameTo(file)) {
                tmp.delete();
                throw new IOException("Could not replace screen setup file: " + file);
            }
        } else if (!file.exists() && !tmp.renameTo(file)) {
            tmp.delete();
            throw new IOException("Could not write screen setup file: " + file);
        }
    }

    public static Config load(File file) {
        if (file == null || !file.isFile()) return Config.defaults();
        long len = file.length();
        if (len <= 0 || len > 65536) return Config.defaults();
        byte[] buf = new byte[(int) len];
        int offset = 0;
        try (FileInputStream in = new FileInputStream(file)) {
            while (offset < buf.length) {
                int n = in.read(buf, offset, buf.length - offset);
                if (n <= 0) break;
                offset += n;
            }
        } catch (IOException e) {
            return Config.defaults();
        }
        return parse(new String(buf, 0, offset, StandardCharsets.UTF_8));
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
