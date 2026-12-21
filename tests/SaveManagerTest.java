package dev.eclipseds.android;

import java.io.*;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.Locale;

public final class SaveManagerTest {
    private static int failures;

    private static void expect(boolean ok, String what) {
        System.out.println((ok ? "PASS " : "FAIL ") + what);
        if (!ok) failures++;
    }

    /** Independently encodes a Dolphin .gci file per GameCube CARDDir (64B BE header + raw payload). */
    private static byte[] buildDolphinGci(String gameCode, String company, String fileName,
                                          int bannerFormat, int time, int iconAddr,
                                          int iconFormat, int iconSpeed, int commentAddr,
                                          byte[] payload) {
        ByteBuffer buf = ByteBuffer.allocate(64 + payload.length).order(ByteOrder.BIG_ENDIAN);
        buf.put(gameCode.getBytes(StandardCharsets.US_ASCII), 0, 4);     // 0x00..0x03
        buf.put(company.getBytes(StandardCharsets.US_ASCII), 0, 2);      // 0x04..0x05
        buf.put((byte) 0xFF);                                            // 0x06 _padding0
        buf.put((byte) bannerFormat);                                    // 0x07 bannerFormat
        byte[] nameBytes = new byte[32];
        byte[] rawName = fileName.getBytes(StandardCharsets.US_ASCII);
        System.arraycopy(rawName, 0, nameBytes, 0, Math.min(rawName.length, 32));
        buf.put(nameBytes);                                              // 0x08..0x27 fileName[32]
        buf.putInt(time);                                                // 0x28..0x2B time
        buf.putInt(iconAddr);                                            // 0x2C..0x2F iconAddr
        buf.putShort((short) iconFormat);                                // 0x30..0x31 iconFormat
        buf.putShort((short) iconSpeed);                                 // 0x32..0x33 iconSpeed
        buf.put((byte) 0x04);                                            // 0x34 permission (PUBLIC)
        buf.put((byte) 0x00);                                            // 0x35 copyTimes
        buf.putShort((short) 0x0005);                                    // 0x36..0x37 startBlock
        buf.putShort((short) (payload.length / 8192));                   // 0x38..0x39 blockCount
        buf.put((byte) 0xFF);                                            // 0x3A _padding1[0]
        buf.put((byte) 0xFF);                                            // 0x3B _padding1[1]
        buf.putInt(commentAddr);                                         // 0x3C..0x3F commentAddr
        buf.put(payload);                                                // 0x40..
        return buf.array();
    }

    private static byte[] deterministicPayload(int blocks, int seed) {
        byte[] out = new byte[blocks * 8192];
        int x = seed;
        for (int i = 0; i < out.length; i++) {
            x = x * 1103515245 + 12345;
            out[i] = (byte) ((x >>> 16) & 0xff);
        }
        return out;
    }

    private static void erase(File f) {
        if (f == null || !f.exists()) return;
        File[] children = f.listFiles();
        if (children != null) for (File c : children) erase(c);
        f.delete();
    }

    private static void testGciToCardARoundTrip() throws IOException {
        File tmp = Files.createTempDirectory("gci-roundtrip").toFile();
        try {
            File cardDir = new File(tmp, "saves/card-a");
            File backupDir = new File(tmp, "saves/previous");
            cardDir.mkdirs();

            byte[] savePayload = deterministicPayload(7, 0x12345); // 0xE000 = 57344 bytes (Eclipse game save)
            byte[] gciBytes = buildDolphinGci("GMSE", "04", "super_mario_sunshine",
                0x01, 0x31A2B3C4, 0x00000044, 0x0005, 0x000F, 0x00000004, savePayload);

            File srcGci = new File(tmp, "04-GMSE-super_mario_sunshine.gci");
            Files.write(srcGci.toPath(), gciBytes);

            // Import Dolphin .gci into card-a
            SaveManager.ImportResult res;
            try (InputStream in = new FileInputStream(srcGci)) {
                res = SaveManager.importGci(cardDir, backupDir, in);
            }
            expect(res.format == SaveManager.Format.GCI && res.fileCount == 1,
                "importGci imports GMSE04 .gci save cleanly");

            // Source file untouched
            expect(Arrays.equals(gciBytes, Files.readAllBytes(srcGci.toPath())),
                "importGci does not alter the source .gci file");

            // Verify card-a layout matches sms-port/platform/card/card.cpp byte-for-byte
            File datFile = new File(cardDir, "GMSE04_super_mario_sunshine.dat");
            File statFile = new File(cardDir, "GMSE04_super_mario_sunshine.stat");
            File indexFile = new File(cardDir, "index.txt");
            expect(datFile.isFile() && statFile.isFile() && indexFile.isFile(),
                "card-a contains GMSE04_super_mario_sunshine.dat, .stat, and index.txt");

            expect(Arrays.equals(savePayload, Files.readAllBytes(datFile.toPath())),
                "card-a .dat payload is byte-identical to .gci payload");

            String indexText = new String(Files.readAllBytes(indexFile.toPath()), StandardCharsets.UTF_8);
            expect("GMSE04_super_mario_sunshine\n".equals(indexText),
                "index.txt lists GMSE04_super_mario_sunshine on slot 0");

            byte[] statBytes = Files.readAllBytes(statFile.toPath());
            expect(statBytes.length == 108, "card-a .stat is exact sizeof(CARDStat) = 108 bytes");

            ByteBuffer st = ByteBuffer.wrap(statBytes).order(ByteOrder.LITTLE_ENDIAN);
            String statName = new String(statBytes, 0, 20, StandardCharsets.US_ASCII);
            expect("super_mario_sunshine".equals(statName) && statBytes[20] == 0,
                "CARDStat.fileName at offset 0x00 is NUL-padded 'super_mario_sunshine'");
            expect(st.getInt(32) == 0xE000, "CARDStat.length at offset 0x20 is LE 0xE000");
            expect(st.getInt(36) == 0x31A2B3C4, "CARDStat.time at offset 0x24 is LE 0x31A2B3C4");
            expect("GMSE04".equals(new String(statBytes, 40, 6, StandardCharsets.US_ASCII)),
                "CARDStat.gameName+company at offset 0x28..0x2D is 'GMSE04'");
            expect(statBytes[46] == 0x01 && statBytes[47] == 0x00,
                "CARDStat.bannerFormat at 0x2E is 0x01 with 0x00 alignment pad at 0x2F");
            expect(st.getInt(48) == 0x44, "CARDStat.iconAddr at offset 0x30 is LE 0x44");
            expect((st.getShort(52) & 0xffff) == 0x0005, "CARDStat.iconFormat at offset 0x34 is LE 0x0005");
            expect((st.getShort(54) & 0xffff) == 0x000F, "CARDStat.iconSpeed at offset 0x36 is LE 0x000F");
            expect(st.getInt(56) == 0x04, "CARDStat.commentAddr at offset 0x38 is LE 0x04");

            // Export back to Dolphin .gci -> byte-for-byte round-trip match!
            ByteArrayOutputStream exported = new ByteArrayOutputStream();
            SaveManager.exportGci(cardDir, "super_mario_sunshine", exported);
            expect(Arrays.equals(gciBytes, exported.toByteArray()),
                "card-a -> .gci export produces byte-for-byte identical Dolphin .gci file");
        } finally {
            erase(tmp);
        }
    }

    private static void testMultiFilePreservationAndCardZipRoundTrip() throws IOException {
        File tmp = Files.createTempDirectory("gci-multi").toFile();
        try {
            File cardDir = new File(tmp, "saves/card-a");
            File backupDir = new File(tmp, "saves/previous");
            cardDir.mkdirs();

            byte[] gamePayload1 = deterministicPayload(7, 0x1111);
            byte[] settingsPayload = deterministicPayload(1, 0x2222);
            byte[] gamePayload2 = deterministicPayload(7, 0x3333);

            byte[] gameGci1 = buildDolphinGci("GMSE", "04", "super_mario_sunshine",
                0x01, 1000, 0x44, 0x05, 0x0F, 0x04, gamePayload1);
            byte[] settingsGci = buildDolphinGci("GMSE", "04", "super_mario_eclipse",
                0x00, 2000, 0xFFFFFFFF, 0x00, 0x00, 0xFFFFFFFF, settingsPayload);
            byte[] gameGci2 = buildDolphinGci("GMSE", "04", "super_mario_sunshine",
                0x01, 3000, 0x44, 0x05, 0x0F, 0x04, gamePayload2);

            // Import game save then module settings: both coexist on card-a
            SaveManager.importAuto(cardDir, backupDir, new ByteArrayInputStream(gameGci1));
            SaveManager.importAuto(cardDir, backupDir, new ByteArrayInputStream(settingsGci));
            java.util.List<SaveManager.CardEntry> entries = SaveManager.listEclipseEntries(cardDir);
            expect(entries.size() == 2, "importing a second GMSE04 .gci preserves the existing save on card-a");
            expect("04-GMSE-super_mario_sunshine.gci".equals(entries.get(0).gciFileName()),
                "Dolphin export filename follows <company>-<gameCode>-<fileName>.gci");

            // Replace game save via .gci -> replaces slot 0, preserves settings on slot 1, backs up previous card-a
            SaveManager.importAuto(cardDir, backupDir, new ByteArrayInputStream(gameGci2));
            expect(Arrays.equals(gamePayload2, Files.readAllBytes(new File(cardDir, "GMSE04_super_mario_sunshine.dat").toPath())),
                "re-importing same .gci filename updates its .dat payload in place");
            expect(Arrays.equals(settingsPayload, Files.readAllBytes(new File(cardDir, "GMSE04_super_mario_eclipse.dat").toPath())),
                "updating game save .gci preserves module settings file on card-a");
            expect(Arrays.equals(gamePayload1, Files.readAllBytes(new File(backupDir, "GMSE04_super_mario_sunshine.dat").toPath())),
                "previous save is safely backed up in saves/previous");

            // Full card-a .zip export & restore round-trip (via importAuto)
            ByteArrayOutputStream zipBuf = new ByteArrayOutputStream();
            int zippedCount = SaveManager.exportCardZip(cardDir, zipBuf);
            expect(zippedCount == 5, "card-a .zip export packs index.txt + 2 .dat + 2 .stat files (5 files)");

            File restoredCard = new File(tmp, "restored/card-a");
            File restoredBackup = new File(tmp, "restored/previous");
            restoredCard.mkdirs();
            SaveManager.ImportResult zipRes = SaveManager.importAuto(restoredCard, restoredBackup, new ByteArrayInputStream(zipBuf.toByteArray()));
            expect(zipRes.format == SaveManager.Format.CARD_ZIP && zipRes.fileCount == 2,
                "importAuto detects card-a .zip backup and restores both Eclipse entries");
            expect(Arrays.equals(gamePayload2, Files.readAllBytes(new File(restoredCard, "GMSE04_super_mario_sunshine.dat").toPath()))
                && Arrays.equals(settingsPayload, Files.readAllBytes(new File(restoredCard, "GMSE04_super_mario_eclipse.dat").toPath())),
                "card-a .zip round-trip preserves exact bytes of every save file");

            // Exporting primary .gci with null filename picks super_mario_sunshine automatically
            ByteArrayOutputStream primaryExport = new ByteArrayOutputStream();
            SaveManager.CardEntry exported = SaveManager.exportGci(restoredCard, null, primaryExport);
            expect("super_mario_sunshine".equals(exported.fileName) && Arrays.equals(gameGci2, primaryExport.toByteArray()),
                "default .gci export selects primary Eclipse game save and round-trips identically");
        } finally {
            erase(tmp);
        }
    }

    private static void testInvalidSaveRejection() throws IOException {
        File tmp = Files.createTempDirectory("gci-reject").toFile();
        try {
            File cardDir = new File(tmp, "saves/card-a");
            File backupDir = new File(tmp, "saves/previous");
            cardDir.mkdirs();

            // Vanilla GMSE01 .gci rejected with clear message
            byte[] vanillaGci = buildDolphinGci("GMSE", "01", "super_mario_sunshine",
                0x01, 1000, 0x44, 0x05, 0x0F, 0x04, deterministicPayload(7, 1));
            String err = null;
            try { SaveManager.importGci(cardDir, backupDir, new ByteArrayInputStream(vanillaGci)); }
            catch (IOException e) { err = e.getMessage(); }
            expect(err != null && err.contains("GMSE01") && err.contains("GMSE04"),
                "vanilla GMSE01 .gci is rejected explaining it is not GMSE04");

            // Unrelated game GALE01 .gci rejected
            byte[] otherGci = buildDolphinGci("GALE", "01", "SuperSmashBros0110290334",
                0x01, 1000, 0x44, 0x05, 0x0F, 0x04, deterministicPayload(1, 2));
            err = null;
            try { SaveManager.importGci(cardDir, backupDir, new ByteArrayInputStream(otherGci)); }
            catch (IOException e) { err = e.getMessage(); }
            expect(err != null && err.contains("GALE01"),
                "other GameCube game .gci (GALE01) is rejected naming its Game ID");

            // Truncated .gci rejected
            byte[] truncated = Arrays.copyOf(vanillaGci, 100);
            err = null;
            try { SaveManager.importGci(cardDir, backupDir, new ByteArrayInputStream(truncated)); }
            catch (IOException e) { err = e.getMessage(); }
            expect(err != null && err.toLowerCase(Locale.ROOT).contains("too small"),
                "truncated .gci file is rejected clearly");

            // Corrupt block count mismatch rejected
            byte[] badBlocks = buildDolphinGci("GMSE", "04", "super_mario_sunshine",
                0x01, 1000, 0x44, 0x05, 0x0F, 0x04, deterministicPayload(2, 3));
            badBlocks[0x39] = 7; // claims 7 blocks while payload is 2 blocks
            err = null;
            try { SaveManager.importGci(cardDir, backupDir, new ByteArrayInputStream(badBlocks)); }
            catch (IOException e) { err = e.getMessage(); }
            expect(err != null && err.toLowerCase(Locale.ROOT).contains("blocks"),
                "corrupt .gci with mismatched block count is rejected clearly");

            // Path traversal inside zip rejected
            ByteArrayOutputStream badZip = new ByteArrayOutputStream();
            try (java.util.zip.ZipOutputStream z = new java.util.zip.ZipOutputStream(badZip)) {
                z.putNextEntry(new java.util.zip.ZipEntry("../evil.txt"));
                z.write("nope".getBytes(StandardCharsets.UTF_8));
                z.closeEntry();
            }
            err = null;
            try { SaveManager.importAuto(cardDir, backupDir, new ByteArrayInputStream(badZip.toByteArray())); }
            catch (IOException e) { err = e.getMessage(); }
            expect(err != null, "zip backup with path traversal entry is rejected");
        } finally {
            erase(tmp);
        }
    }

    private static void testStoragePersistenceAcrossUpgrade() throws IOException {
        File root = Files.createTempDirectory("eclipse-upgrade").toFile();
        try {
            // Simulate initial install populating disc, cached maps, settings, and saves
            AppStorage v1 = new AppStorage(root);
            v1.ensureDirectories();
            byte[] discBytes = "GMSE04-mock-disc".getBytes(StandardCharsets.US_ASCII);
            byte[] mapBytes = "PNG-mock-map".getBytes(StandardCharsets.US_ASCII);
            byte[] settingsBytes = "frame_rate=60\nwidescreen=16:9\n".getBytes(StandardCharsets.UTF_8);
            byte[] companionCfgBytes = "top_hud_mode = classic\n".getBytes(StandardCharsets.UTF_8);
            byte[] saveBytes = deterministicPayload(7, 0xBEEF);

            Files.write(v1.eclipseDisc().toPath(), discBytes);
            Files.write(new File(v1.bakedMapsDir(), "bianco_01.png").toPath(), mapBytes);
            Files.write(v1.settingsFile().toPath(), settingsBytes);
            Files.write(v1.companionConfigFile().toPath(), companionCfgBytes);
            SaveManager.importGci(v1.cardDir(), v1.previousSavesDir(),
                new ByteArrayInputStream(buildDolphinGci("GMSE", "04", "super_mario_sunshine",
                    0x01, 5555, 0x44, 0x05, 0x0F, 0x04, saveBytes)));

            // Simulate in-place APK update re-initializing AppStorage over the same filesDir
            AppStorage v2 = new AppStorage(root);
            v2.ensureDirectories();
            expect(Arrays.equals(discBytes, Files.readAllBytes(v2.eclipseDisc().toPath())),
                "imported disc persists across in-place APK update");
            expect(Arrays.equals(mapBytes, Files.readAllBytes(new File(v2.bakedMapsDir(), "bianco_01.png").toPath())),
                "cached baked maps persist under filesDir across in-place APK update");
            expect(Arrays.equals(settingsBytes, Files.readAllBytes(v2.settingsFile().toPath())),
                "settings.txt persists across in-place APK update");
            expect(Arrays.equals(companionCfgBytes, Files.readAllBytes(v2.companionConfigFile().toPath())),
                "eclipse_ds.cfg persists under filesDir/game across in-place APK update");
            expect(Arrays.equals(saveBytes, Files.readAllBytes(new File(v2.cardDir(), "GMSE04_super_mario_sunshine.dat").toPath())),
                "card-a saves persist across in-place APK update");
            expect(v2.customMapsDir().isDirectory(),
                "custom_maps directory is provisioned persistently under filesDir");

            // External user-accessible custom_maps directory (Android getExternalFilesDir("custom_maps"))
            // is preferred when available, falling back to filesDir/game/custom_maps when null.
            File extCustomMaps = new File(root, "external_files/custom_maps");
            AppStorage withExternal = new AppStorage(root, extCustomMaps);
            withExternal.ensureDirectories();
            expect(withExternal.customMapsDir().equals(extCustomMaps),
                "AppStorage exposes external custom_maps directory when provided");
            expect(withExternal.customMapsDir().isDirectory(),
                "AppStorage provisions external custom_maps directory cleanly");

            AppStorage nullExternal = new AppStorage(root, null);
            expect(nullExternal.customMapsDir().equals(new File(new File(root, "game"), "custom_maps")),
                "AppStorage falls back to internal game/custom_maps when external storage is unavailable");
        } finally {
            erase(root);
        }
    }

    public static void main(String[] args) throws IOException {
        testGciToCardARoundTrip();
        testMultiFilePreservationAndCardZipRoundTrip();
        testInvalidSaveRejection();
        testStoragePersistenceAcrossUpgrade();
        System.out.println("Save manager tests: " + failures + " failures");
        if (failures > 0) System.exit(1);
    }
}
