package dev.eclipseds.android;

import java.io.*;
import java.security.MessageDigest;
import java.util.Locale;

/**
 * Validates GameCube disc headers and full-image integrity for Super Mario Eclipse DS:
 * primary path accepts pre-patched Super Mario Eclipse v1.1.0 (GMSE04) directly,
 * fallback path accepts unmodified North American Super Mario Sunshine rev 0 (GMSE01)
 * for on-device v1.1.0 xdelta patching, and unsupported regions/revisions/containers/corrupt
 * dumps are rejected with actionable diagnostics.
 */
final class DiscImage {
    static final int HEADER_SIZE = 32;
    static final long STANDARD_GC_ISO_SIZE = 1459978240L;
    static final String ECLIPSE_GAME_ID = "GMSE04";
    static final String SUNSHINE_US_GAME_ID = "GMSE01";
    static final String ECLIPSE_V110_MD5 = "caa546309e0443f7b47632b040a250d7";
    static final String SUNSHINE_US_REV0_MD5 = "0c6d2edae9fdf40dfc410ff1623e4119";

    enum Kind { ECLIPSE_V110, SUNSHINE_US_REV0 }

    static final class Spec {
        final long eclipseSize;
        final String eclipseMd5;
        final long sunshineSize;
        final String sunshineMd5;

        Spec(long eclipseSize, String eclipseMd5, long sunshineSize, String sunshineMd5) {
            this.eclipseSize = eclipseSize;
            this.eclipseMd5 = eclipseMd5.toLowerCase(Locale.ROOT);
            this.sunshineSize = sunshineSize;
            this.sunshineMd5 = sunshineMd5.toLowerCase(Locale.ROOT);
        }
    }

    static final Spec DEFAULT = new Spec(STANDARD_GC_ISO_SIZE, ECLIPSE_V110_MD5, STANDARD_GC_ISO_SIZE, SUNSHINE_US_REV0_MD5);

    static final class HeaderResult {
        final boolean ok;
        final Kind kind;
        final String gameId;
        final int discNo;
        final int revision;
        final String error;

        private HeaderResult(boolean ok, Kind kind, String gameId, int discNo, int revision, String error) {
            this.ok = ok;
            this.kind = kind;
            this.gameId = gameId;
            this.discNo = discNo;
            this.revision = revision;
            this.error = error;
        }

        static HeaderResult accept(Kind kind, String gameId, int discNo, int revision) {
            return new HeaderResult(true, kind, gameId, discNo, revision, null);
        }

        static HeaderResult reject(String gameId, int discNo, int revision, String error) {
            return new HeaderResult(false, null, gameId, discNo, revision, error);
        }
    }

    private DiscImage() {}

    static HeaderResult inspectHeader(byte[] header) {
        if (header == null || header.length < HEADER_SIZE) {
            return HeaderResult.reject("", 0, 0,
                "Disc image is empty or truncated (smaller than a 32-byte GameCube disc header).");
        }
        String compressed = detectCompressedContainer(header);
        if (compressed != null) {
            return HeaderResult.reject("", 0, 0, compressed);
        }
        if ((header[28] & 0xff) != 0xC2 || (header[29] & 0xff) != 0x33
                || (header[30] & 0xff) != 0x9F || (header[31] & 0xff) != 0x3D) {
            return HeaderResult.reject("", 0, 0,
                "Not a valid GameCube disc image (missing GameCube disc magic). Use an uncompressed ISO or GCM image.");
        }
        String gameId = sanitizeAscii(header, 0, 6);
        int discNo = header[6] & 0xff;
        int revision = header[7] & 0xff;

        if (!gameId.startsWith("GMS")) {
            return HeaderResult.reject(gameId, discNo, revision,
                "Unsupported disc image (Game ID " + gameId + "). Expected Super Mario Eclipse v1.1.0 (GMSE04) "
                + "or North American Super Mario Sunshine rev 0 (GMSE01).");
        }
        char region = gameId.charAt(3);
        if (region != 'E') {
            return HeaderResult.reject(gameId, discNo, revision,
                "Unsupported disc region (" + gameId + " — " + regionLabel(region) + "). "
                + "Super Mario Eclipse requires a pre-patched GMSE04 v1.1.0 ISO or a North American (NTSC-U) GMSE01 rev 0 ISO.");
        }
        Kind kind;
        if (ECLIPSE_GAME_ID.equals(gameId)) {
            kind = Kind.ECLIPSE_V110;
        } else if (SUNSHINE_US_GAME_ID.equals(gameId)) {
            kind = Kind.SUNSHINE_US_REV0;
        } else {
            return HeaderResult.reject(gameId, discNo, revision,
                "Unsupported disc variant (" + gameId + "). Expected GMSE04 (Super Mario Eclipse v1.1.0) "
                + "or GMSE01 (North American Super Mario Sunshine rev 0).");
        }
        if (discNo != 0) {
            return HeaderResult.reject(gameId, discNo, revision,
                "Unsupported multi-disc image (" + gameId + " disc #" + (discNo + 1) + ").");
        }
        if (revision != 0) {
            return HeaderResult.reject(gameId, discNo, revision,
                "Unsupported disc revision (" + gameId + " rev " + revision + "). Only revision 0 is supported.");
        }
        return HeaderResult.accept(kind, gameId, discNo, revision);
    }

    static void verifyIntegrity(Kind kind, long actualSize, String actualMd5, Spec spec) throws IOException {
        String normalizedMd5 = actualMd5 == null ? "" : actualMd5.toLowerCase(Locale.ROOT);
        if (kind == Kind.ECLIPSE_V110) {
            if (actualSize != spec.eclipseSize) {
                throw new IOException("Super Mario Eclipse (GMSE04) image size mismatch ("
                    + actualSize + " bytes; expected " + spec.eclipseSize + " bytes). "
                    + "The image may be trimmed, corrupt, or not v1.1.0.");
            }
            if (!spec.eclipseMd5.equals(normalizedMd5)) {
                throw new IOException("Super Mario Eclipse (GMSE04) checksum mismatch (got " + normalizedMd5 + "). "
                    + "This image is corrupt or not the official Super Mario Eclipse v1.1.0 build.");
            }
            return;
        }
        if (actualSize != spec.sunshineSize) {
            throw new IOException("Vanilla Super Mario Sunshine (GMSE01) image size mismatch ("
                + actualSize + " bytes; expected " + spec.sunshineSize + " bytes). "
                + "On-device patching requires an unmodified 1:1 North American rev 0 ISO.");
        }
        if (!spec.sunshineMd5.equals(normalizedMd5)) {
            throw new IOException("Vanilla Super Mario Sunshine (GMSE01) checksum mismatch (got " + normalizedMd5 + "). "
                + "On-device patching requires an unmodified 1:1 North American rev 0 ISO (trimmed or NKit dumps cannot be patched).");
        }
    }

    static Kind verifyFile(File file, Spec spec) throws IOException {
        if (!file.isFile()) throw new IOException("Disc image file does not exist.");
        byte[] header = new byte[HEADER_SIZE];
        int readTotal = 0;
        try (InputStream in = new FileInputStream(file)) {
            while (readTotal < HEADER_SIZE) {
                int n = in.read(header, readTotal, HEADER_SIZE - readTotal);
                if (n < 0) break;
                readTotal += n;
            }
        }
        byte[] slice = readTotal == HEADER_SIZE ? header : java.util.Arrays.copyOf(header, readTotal);
        HeaderResult hr = inspectHeader(slice);
        if (!hr.ok) throw new IOException(hr.error);
        verifyIntegrity(hr.kind, file.length(), md5(file), spec);
        return hr.kind;
    }

    static String md5(File file) throws IOException {
        try (InputStream in = new BufferedInputStream(new FileInputStream(file), 1 << 18)) {
            MessageDigest md = MessageDigest.getInstance("MD5");
            byte[] buf = new byte[1 << 18];
            for (int n; (n = in.read(buf)) > 0; ) md.update(buf, 0, n);
            return hex(md.digest());
        } catch (java.security.NoSuchAlgorithmException e) {
            throw new IOException(e);
        }
    }

    static String hex(byte[] digest) {
        StringBuilder sb = new StringBuilder(digest.length * 2);
        for (byte b : digest) sb.append(String.format(Locale.ROOT, "%02x", b));
        return sb.toString();
    }

    private static String detectCompressedContainer(byte[] h) {
        if (h[0] == 'R' && h[1] == 'V' && h[2] == 'Z' && h[3] == 1) {
            return "Compressed RVZ disc images are not supported. Convert to an uncompressed ISO/GCM in Dolphin first.";
        }
        if (h[0] == 'C' && h[1] == 'I' && h[2] == 'S' && h[3] == 'O') {
            return "Compressed CISO disc images are not supported. Use an uncompressed ISO or GCM image.";
        }
        if (h[0] == 'W' && h[1] == 'I' && h[2] == 'A' && h[3] == 1) {
            return "Compressed WIA disc images are not supported. Use an uncompressed ISO or GCM image.";
        }
        if (h[0] == 'P' && h[1] == 'K' && h[2] == 3 && h[3] == 4) {
            return "ZIP archives cannot be imported as a disc image. Extract the ISO or GCM file first.";
        }
        if (h[0] == '7' && h[1] == 'z' && (h[2] & 0xff) == 0xBC && (h[3] & 0xff) == 0xAF) {
            return "7z archives cannot be imported directly as a disc image. Extract the ISO or GCM file first.";
        }
        return null;
    }

    private static String regionLabel(char region) {
        switch (region) {
            case 'P': return "Europe/PAL";
            case 'J': return "Japan/NTSC-J";
            case 'K': return "Korea";
            default: return "region '" + region + "'";
        }
    }

    private static String sanitizeAscii(byte[] buf, int off, int len) {
        StringBuilder sb = new StringBuilder(len);
        for (int i = off; i < off + len; i++) {
            int c = buf[i] & 0xff;
            sb.append(c >= 0x20 && c <= 0x7E ? (char) c : '?');
        }
        return sb.toString();
    }
}
