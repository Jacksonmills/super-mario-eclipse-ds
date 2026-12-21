package dev.eclipseds.android;

import java.io.*;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;

/**
 * Pure-Java disc import and local xdelta patching workflow for Super Mario Eclipse DS.
 * Primary path: direct import of pre-patched GMSE04 v1.1.0 ISO (verified in a single streaming pass).
 * Fallback path: import unmodified North American GMSE01 rev 0 ISO, then apply the official v1.1.0
 * xdelta patch on device and verify the resulting GMSE04 image.
 */
final class DiscImporter {
    interface Progress { void update(String text); }

    enum Status { READY, NEEDS_PATCH, ALREADY_READY }

    static final class ImportResult {
        final Status status;
        final DiscImage.Kind kind;
        final String message;

        ImportResult(Status status, DiscImage.Kind kind, String message) {
            this.status = status;
            this.kind = kind;
            this.message = message;
        }
    }

    private static final long MAX_DISC_BYTES = 2L << 30;
    private final File discDir, eclipseDisc, sunshineDisc;
    private final DiscImage.Spec spec;

    DiscImporter(File discDir) {
        this(discDir, DiscImage.DEFAULT);
    }

    DiscImporter(File discDir, DiscImage.Spec spec) {
        this.discDir = discDir;
        this.eclipseDisc = new File(discDir, "game.iso");
        this.sunshineDisc = new File(discDir, "sunshine.iso");
        this.spec = spec;
    }

    File eclipseDisc() { return eclipseDisc; }
    File sunshineDisc() { return sunshineDisc; }
    boolean isReady() { return eclipseDisc.isFile(); }
    boolean needsPatch() { return !eclipseDisc.isFile() && sunshineDisc.isFile(); }

    /**
     * Imports either a pre-patched GMSE04 v1.1.0 ISO (marks ready immediately)
     * or a vanilla US rev 0 GMSE01 ISO (stages sunshine.iso for v1.1.0 xdelta patching).
     * Rejects invalid headers before copying the full image, and computes MD5 in a single pass.
     */
    ImportResult importDisc(InputStream in, Progress progress) throws IOException {
        discDir.mkdirs();
        // Read and validate the 32-byte GameCube header before copying gigabytes to flash.
        byte[] header = new byte[DiscImage.HEADER_SIZE];
        int headerRead = 0;
        while (headerRead < DiscImage.HEADER_SIZE) {
            int n = in.read(header, headerRead, DiscImage.HEADER_SIZE - headerRead);
            if (n < 0) break;
            headerRead += n;
        }
        byte[] actualHeader = headerRead == DiscImage.HEADER_SIZE
            ? header : java.util.Arrays.copyOf(header, headerRead);
        DiscImage.HeaderResult hr = DiscImage.inspectHeader(actualHeader);
        if (!hr.ok) throw new IOException(hr.error);

        long expectedSize = hr.kind == DiscImage.Kind.ECLIPSE_V110 ? spec.eclipseSize : spec.sunshineSize;
        String label = hr.kind == DiscImage.Kind.ECLIPSE_V110
            ? "Importing Super Mario Eclipse (GMSE04)…"
            : "Importing Super Mario Sunshine (GMSE01)…";
        if (progress != null) progress.update(label);

        File temp = new File(discDir, "import.part");
        try {
            MessageDigest md;
            try { md = MessageDigest.getInstance("MD5"); }
            catch (java.security.NoSuchAlgorithmException e) { throw new IOException(e); }

            long total = 0;
            long shown = 0;
            try (OutputStream out = new FileOutputStream(temp)) {
                out.write(actualHeader);
                md.update(actualHeader);
                total += actualHeader.length;

                byte[] buf = new byte[1 << 18];
                for (int n; (n = in.read(buf)) >= 0; ) {
                    if (n == 0) continue;
                    total += n;
                    if (total > MAX_DISC_BYTES) throw new IOException("Disc image is larger than 2 GB.");
                    out.write(buf, 0, n);
                    md.update(buf, 0, n);
                    if (progress != null && expectedSize > 0) {
                        long now = System.nanoTime();
                        if (now - shown > 250_000_000L) {
                            shown = now;
                            long pct = Math.min(100, (100 * total) / expectedSize);
                            progress.update(label + " " + pct + "%");
                        }
                    }
                }
            }

            if (progress != null) progress.update("Verifying disc integrity…");
            DiscImage.verifyIntegrity(hr.kind, total, DiscImage.hex(md.digest()), spec);

            if (hr.kind == DiscImage.Kind.ECLIPSE_V110) {
                moveAtomic(temp, eclipseDisc);
                sunshineDisc.delete();
                return new ImportResult(Status.READY, hr.kind,
                    "Super Mario Eclipse v1.1.0 (GMSE04) imported and verified. Ready to play.");
            }
            if (eclipseDisc.isFile()) {
                return new ImportResult(Status.ALREADY_READY, hr.kind,
                    "Super Mario Eclipse is already set up, so this GMSE01 disc was not kept.");
            }
            moveAtomic(temp, sunshineDisc);
            return new ImportResult(Status.NEEDS_PATCH, hr.kind,
                "North American Super Mario Sunshine (GMSE01 rev 0) imported. Select the Eclipse v1.1.0 .xdelta patch or download it to finish.");
        } finally {
            temp.delete();
        }
    }

    /**
     * Applies a local VCDIFF / xdelta3 patch stream to the staged GMSE01 sunshine.iso,
     * verifies the resulting GMSE04 header, size, and MD5 checksum, installs game.iso,
     * and cleans up the staged sunshine.iso.
     */
    ImportResult applyXdeltaPatch(InputStream xdeltaStream, long expectedPatchBytes, Progress progress) throws IOException {
        if (!sunshineDisc.isFile()) {
            throw new IOException("Import a North American Super Mario Sunshine (GMSE01 rev 0) disc image first.");
        }
        discDir.mkdirs();
        File part = new File(discDir, "eclipse.iso.part");
        try {
            if (progress != null) progress.update("Applying Eclipse v1.1.0 .xdelta patch…");
            long[] shown = {0};
            Vcdiff.apply(sunshineDisc, xdeltaStream, part, read -> {
                if (progress == null) return;
                long now = System.nanoTime();
                if (now - shown[0] > 250_000_000L) {
                    shown[0] = now;
                    if (expectedPatchBytes > 0) {
                        long pct = Math.min(100, (100 * read) / expectedPatchBytes);
                        progress.update("Applying Eclipse v1.1.0 .xdelta patch… " + pct + "%");
                    } else {
                        progress.update("Applying Eclipse v1.1.0 .xdelta patch… " + (read / 1048576) + " MB");
                    }
                }
            });
            if (progress != null) progress.update("Verifying patched Super Mario Eclipse (GMSE04) disc…");
            DiscImage.Kind kind = DiscImage.verifyFile(part, spec);
            if (kind != DiscImage.Kind.ECLIPSE_V110) {
                throw new IOException("The patched disc is not Super Mario Eclipse v1.1.0 (GMSE04).");
            }
            moveAtomic(part, eclipseDisc);
            sunshineDisc.delete();
            return new ImportResult(Status.READY, kind,
                "Super Mario Eclipse v1.1.0 patched and verified. Ready to play.");
        } finally {
            part.delete();
        }
    }

    private static void moveAtomic(File from, File to) throws IOException {
        try {
            Files.move(from.toPath(), to.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
        } catch (java.nio.file.AtomicMoveNotSupportedException e) {
            Files.move(from.toPath(), to.toPath(), StandardCopyOption.REPLACE_EXISTING);
        }
    }
}
