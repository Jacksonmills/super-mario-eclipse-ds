package dev.eclipseds.android;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.security.MessageDigest;
import java.util.Locale;

public final class DiscImportTest {
    private static int failures;

    private static void expect(boolean ok, String what) {
        System.out.println((ok ? "PASS " : "FAIL ") + what);
        if (!ok) failures++;
    }

    private static byte[] makeHeader(String gameId, int discNo, int revision, boolean validMagic) {
        byte[] h = new byte[64];
        byte[] id = gameId.getBytes(StandardCharsets.US_ASCII);
        System.arraycopy(id, 0, h, 0, Math.min(id.length, 6));
        h[6] = (byte) discNo;
        h[7] = (byte) revision;
        if (validMagic) {
            h[28] = (byte) 0xC2;
            h[29] = 0x33;
            h[30] = (byte) 0x9F;
            h[31] = 0x3D;
        }
        return h;
    }

    private static byte[] makeIso(String gameId, int size, byte fill) {
        byte[] data = new byte[size];
        java.util.Arrays.fill(data, fill);
        byte[] header = makeHeader(gameId, 0, 0, true);
        System.arraycopy(header, 0, data, 0, header.length);
        return data;
    }

    private static String md5(byte[] data) {
        try {
            MessageDigest md = MessageDigest.getInstance("MD5");
            StringBuilder sb = new StringBuilder();
            for (byte b : md.digest(data)) sb.append(String.format(Locale.ROOT, "%02x", b));
            return sb.toString();
        } catch (Exception e) {
            throw new AssertionError(e);
        }
    }

    private static void testHeaderClassification() {
        // Known-good Eclipse v1.1.0 header
        DiscImage.HeaderResult gmse04 = DiscImage.inspectHeader(makeHeader("GMSE04", 0, 0, true));
        expect(gmse04.ok && gmse04.kind == DiscImage.Kind.ECLIPSE_V110 && "GMSE04".equals(gmse04.gameId),
            "GMSE04 rev 0 header is recognized as Eclipse v1.1.0");

        // Known-good vanilla US rev 0 Sunshine header
        DiscImage.HeaderResult gmse01 = DiscImage.inspectHeader(makeHeader("GMSE01", 0, 0, true));
        expect(gmse01.ok && gmse01.kind == DiscImage.Kind.SUNSHINE_US_REV0 && "GMSE01".equals(gmse01.gameId),
            "GMSE01 rev 0 header is recognized as vanilla US Sunshine rev 0");

        // Unsupported regions: PAL (GMSP01) and Japan (GMSJ01)
        DiscImage.HeaderResult pal = DiscImage.inspectHeader(makeHeader("GMSP01", 0, 0, true));
        expect(!pal.ok && pal.error.contains("GMSP01") && pal.error.toLowerCase(Locale.ROOT).contains("region"),
            "PAL GMSP01 header is rejected with clear region diagnostic");

        DiscImage.HeaderResult jpn = DiscImage.inspectHeader(makeHeader("GMSJ01", 0, 0, true));
        expect(!jpn.ok && jpn.error.contains("GMSJ01") && jpn.error.toLowerCase(Locale.ROOT).contains("region"),
            "Japan GMSJ01 header is rejected with clear region diagnostic");

        // Wrong revision (rev 1)
        DiscImage.HeaderResult rev1 = DiscImage.inspectHeader(makeHeader("GMSE01", 0, 1, true));
        expect(!rev1.ok && rev1.error.toLowerCase(Locale.ROOT).contains("revision"),
            "GMSE01 rev 1 is rejected with clear revision diagnostic");

        // Wrong game (Melee GALE01)
        DiscImage.HeaderResult otherGame = DiscImage.inspectHeader(makeHeader("GALE01", 0, 0, true));
        expect(!otherGame.ok && otherGame.error.contains("GALE01"),
            "Non-Sunshine GameCube disc (GALE01) is rejected naming the Game ID");

        // Compressed RVZ image
        byte[] rvz = new byte[64];
        rvz[0] = 'R'; rvz[1] = 'V'; rvz[2] = 'Z'; rvz[3] = 1;
        DiscImage.HeaderResult rvzRes = DiscImage.inspectHeader(rvz);
        expect(!rvzRes.ok && rvzRes.error.contains("RVZ"),
            "Compressed RVZ disc image is rejected with RVZ conversion diagnostic");

        // Corrupt / missing GC magic
        DiscImage.HeaderResult badMagic = DiscImage.inspectHeader(makeHeader("GMSE04", 0, 0, false));
        expect(!badMagic.ok && badMagic.error.toLowerCase(Locale.ROOT).contains("gamecube"),
            "Corrupt image without GameCube magic is rejected clearly");

        // Truncated file (< 32 bytes)
        DiscImage.HeaderResult tiny = DiscImage.inspectHeader(new byte[16]);
        expect(!tiny.ok && tiny.error.toLowerCase(Locale.ROOT).contains("truncated"),
            "Truncated image smaller than 32 bytes is rejected clearly");

        // Default production spec constants match Eclipse v1.1.0 & vanilla US Sunshine
        expect(DiscImage.DEFAULT.eclipseSize == 1459978240L
            && "caa546309e0443f7b47632b040a250d7".equals(DiscImage.DEFAULT.eclipseMd5)
            && DiscImage.DEFAULT.sunshineSize == 1459978240L
            && "0c6d2edae9fdf40dfc410ff1623e4119".equals(DiscImage.DEFAULT.sunshineMd5),
            "Default DiscImage spec matches official GMSE04 v1.1.0 and GMSE01 rev 0 sizes and MD5s");
    }

    /** Builds a valid RFC 3284 / xdelta3 VCDIFF delta (with Adler-32 checksum) that transforms source into target. */
    private static byte[] buildVcdiffDelta(byte[] source, byte[] target) throws IOException {
        // Single window: VCD_SOURCE (1) | VCD_ADLER32 (4) = 5.
        // Instruction stream: single ADD of all target bytes (code 1 = ADD size 0 -> varint target.length).
        ByteArrayOutputStream inst = new ByteArrayOutputStream();
        inst.write(1); // ADD with size in varint
        writeVarint(inst, target.length);
        byte[] instBytes = inst.toByteArray();

        java.util.zip.Adler32 adler = new java.util.zip.Adler32();
        adler.update(target);
        long cksum = adler.getValue();

        ByteArrayOutputStream deltaBody = new ByteArrayOutputStream();
        writeVarint(deltaBody, target.length);       // target window length
        deltaBody.write(0);                          // delta indicator = uncompressed
        writeVarint(deltaBody, target.length);       // data section length
        writeVarint(deltaBody, instBytes.length);    // instructions length
        writeVarint(deltaBody, 0);                   // addresses length
        // Adler-32 checksum (big-endian u32)
        deltaBody.write((int) ((cksum >>> 24) & 0xff));
        deltaBody.write((int) ((cksum >>> 16) & 0xff));
        deltaBody.write((int) ((cksum >>> 8) & 0xff));
        deltaBody.write((int) (cksum & 0xff));
        deltaBody.write(target);
        deltaBody.write(instBytes);
        byte[] body = deltaBody.toByteArray();

        ByteArrayOutputStream out = new ByteArrayOutputStream();
        // VCDIFF magic + version 0 + hdr indicator 0
        out.write(0xD6); out.write(0xC3); out.write(0xC4); out.write(0x00); out.write(0x00);
        // Window indicator: VCD_SOURCE | VCD_ADLER32
        out.write(0x05);
        writeVarint(out, source.length);
        writeVarint(out, 0);
        writeVarint(out, body.length);
        out.write(body);
        return out.toByteArray();
    }

    private static void writeVarint(ByteArrayOutputStream out, long value) {
        byte[] tmp = new byte[10];
        int n = 0;
        tmp[n++] = (byte) (value & 0x7f);
        value >>>= 7;
        while (value != 0) {
            tmp[n++] = (byte) ((value & 0x7f) | 0x80);
            value >>>= 7;
        }
        for (int i = n - 1; i >= 0; i--) out.write(tmp[i]);
    }

    private static void erase(File f) {
        if (f == null || !f.exists()) return;
        File[] children = f.listFiles();
        if (children != null) for (File c : children) erase(c);
        f.delete();
    }

    private static void testDirectGmse04ImportAndValidation() throws IOException {
        File tmp = Files.createTempDirectory("disc-gmse04").toFile();
        try {
            byte[] gmse04Bytes = makeIso("GMSE04", 4096, (byte) 0x4E);
            byte[] gmse01Bytes = makeIso("GMSE01", 4096, (byte) 0x1A);
            DiscImage.Spec spec = new DiscImage.Spec(gmse04Bytes.length, md5(gmse04Bytes), gmse01Bytes.length, md5(gmse01Bytes));

            DiscImporter importer = new DiscImporter(new File(tmp, "disc"), spec);
            expect(!importer.isReady() && !importer.needsPatch(), "fresh disc directory is neither ready nor waiting for patch");

            // Direct GMSE04 import succeeds and marks game ready immediately without needing xdelta
            DiscImporter.ImportResult res = importer.importDisc(new ByteArrayInputStream(gmse04Bytes), null);
            expect(res.status == DiscImporter.Status.READY && importer.isReady() && !importer.needsPatch(),
                "direct GMSE04 import marks game ready immediately without xdelta");
            expect(java.util.Arrays.equals(gmse04Bytes, Files.readAllBytes(importer.eclipseDisc().toPath())),
                "imported GMSE04 disc matches source bytes identically");

            // Corrupt GMSE04 (1 flipped byte -> MD5 mismatch) is rejected and preserves existing ready disc
            byte[] corrupt = gmse04Bytes.clone();
            corrupt[2000] ^= 0x55;
            String corruptErr = null;
            try { importer.importDisc(new ByteArrayInputStream(corrupt), null); }
            catch (IOException e) { corruptErr = e.getMessage(); }
            expect(corruptErr != null && corruptErr.toLowerCase(Locale.ROOT).contains("checksum"),
                "corrupt GMSE04 image fails checksum verification with clear diagnostic");
            expect(java.util.Arrays.equals(gmse04Bytes, Files.readAllBytes(importer.eclipseDisc().toPath())),
                "rejected corrupt import leaves existing ready GMSE04 disc untouched");

            // Trimmed GMSE04 (wrong size) is rejected with size mismatch diagnostic
            byte[] trimmed = java.util.Arrays.copyOf(gmse04Bytes, 2048);
            String trimErr = null;
            try { importer.importDisc(new ByteArrayInputStream(trimmed), null); }
            catch (IOException e) { trimErr = e.getMessage(); }
            expect(trimErr != null && trimErr.toLowerCase(Locale.ROOT).contains("size"),
                "trimmed GMSE04 image fails size verification with clear diagnostic");
        } finally {
            erase(tmp);
        }
    }

    private static void testGmse01FallbackAndXdeltaPatch() throws IOException {
        File tmp = Files.createTempDirectory("disc-gmse01").toFile();
        try {
            byte[] gmse01Bytes = makeIso("GMSE01", 4096, (byte) 0x1A);
            byte[] gmse04Bytes = makeIso("GMSE04", 4096, (byte) 0x4E);
            DiscImage.Spec spec = new DiscImage.Spec(gmse04Bytes.length, md5(gmse04Bytes), gmse01Bytes.length, md5(gmse01Bytes));
            DiscImporter importer = new DiscImporter(new File(tmp, "disc"), spec);

            // Step 1: Import vanilla GMSE01 rev 0 -> stages sunshine.iso and requests patch
            DiscImporter.ImportResult step1 = importer.importDisc(new ByteArrayInputStream(gmse01Bytes), null);
            expect(step1.status == DiscImporter.Status.NEEDS_PATCH && !importer.isReady() && importer.needsPatch(),
                "vanilla GMSE01 rev 0 import stages sunshine.iso and enters NEEDS_PATCH state");
            expect(java.util.Arrays.equals(gmse01Bytes, Files.readAllBytes(importer.sunshineDisc().toPath())),
                "staged GMSE01 disc matches source bytes");

            // Bad xdelta patch (produces wrong bytes) is refused and keeps sunshine.iso intact
            byte[] wrongTarget = makeIso("GMSE04", 4096, (byte) 0x77);
            byte[] badDelta = buildVcdiffDelta(gmse01Bytes, wrongTarget);
            String badPatchErr = null;
            try { importer.applyXdeltaPatch(new ByteArrayInputStream(badDelta), badDelta.length, null); }
            catch (IOException e) { badPatchErr = e.getMessage(); }
            expect(badPatchErr != null && badPatchErr.toLowerCase(Locale.ROOT).contains("checksum"),
                "xdelta patch producing wrong checksum is rejected clearly");
            expect(!importer.isReady() && importer.needsPatch(),
                "failed xdelta patch keeps staged GMSE01 disc intact for retry");

            // Good xdelta patch transforms GMSE01 -> GMSE04, verifies integrity, marks ready, cleans up sunshine.iso
            byte[] goodDelta = buildVcdiffDelta(gmse01Bytes, gmse04Bytes);
            DiscImporter.ImportResult step2 = importer.applyXdeltaPatch(new ByteArrayInputStream(goodDelta), goodDelta.length, null);
            expect(step2.status == DiscImporter.Status.READY && importer.isReady() && !importer.needsPatch(),
                "valid v1.1.0 xdelta patch turns GMSE01 into verified GMSE04 and cleans up staging");
            expect(java.util.Arrays.equals(gmse04Bytes, Files.readAllBytes(importer.eclipseDisc().toPath())),
                "patched disc matches expected GMSE04 bytes identically");
            expect(!importer.sunshineDisc().exists(),
                "staged sunshine.iso is cleaned up after successful patching");

            // Non-VCDIFF file passed as xdelta patch is refused cleanly
            DiscImporter importer2 = new DiscImporter(new File(tmp, "disc2"), spec);
            importer2.importDisc(new ByteArrayInputStream(gmse01Bytes), null);
            String nonDeltaErr = null;
            try { importer2.applyXdeltaPatch(new ByteArrayInputStream("not-a-delta".getBytes(StandardCharsets.US_ASCII)), 11, null); }
            catch (IOException e) { nonDeltaErr = e.getMessage(); }
            expect(nonDeltaErr != null && !importer2.isReady() && importer2.needsPatch(),
                "non-VCDIFF file is refused as xdelta patch and preserves staged GMSE01 disc");

            // Importing GMSE01 when GMSE04 is already ready does not clobber ready GMSE04 disc
            DiscImporter.ImportResult alreadyReady = importer.importDisc(new ByteArrayInputStream(gmse01Bytes), null);
            expect(alreadyReady.status == DiscImporter.Status.ALREADY_READY && importer.isReady()
                && !importer.sunshineDisc().exists(),
                "importing GMSE01 when GMSE04 is already installed preserves ready GMSE04 disc");
        } finally {
            erase(tmp);
        }
    }

    public static void main(String[] args) throws IOException {
        testHeaderClassification();
        testDirectGmse04ImportAndValidation();
        testGmse01FallbackAndXdeltaPatch();
        System.out.println("Disc import tests: " + failures + " failures");
        if (failures > 0) System.exit(1);
    }
}
