package dev.eclipseds.android;

import java.io.*;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

/**
 * Pure-Java Dolphin .gci and sms-port card-a memory card save manager for Super Mario Eclipse (GMSE04).
 *
 * Matches sms-port/platform/card/card.cpp and dolphin/card/CARDStat.h:
 * - Slot A emulates a 59-block (8 KiB sector) Memory Card with up to 127 file slots.
 * - Each file is stored as <diskName>.dat (big-endian save payload) + <diskName>.stat (108-byte
 *   little-endian CARDStat) and registered in index.txt (one line per slot, trailing blanks trimmed).
 * - Non-GMSE01 games use <gameName><company>_<fileName> on disk (e.g. GMSE04_super_mario_sunshine).
 * - Dolphin .gci files consist of a 64-byte big-endian CARDDir header followed immediately by
 *   blockCount * 8192 raw save bytes.
 */
final class SaveManager {
    static final int SECTOR_SIZE = 8192;
    static final int MAX_BLOCKS = 59;
    static final int MAX_FILES = 127;
    static final int FILENAME_MAX = 32;
    static final int CARD_STAT_SIZE = 108;
    static final int GCI_HEADER_SIZE = 64;
    static final String ECLIPSE_GAME_CODE = "GMSE";
    static final String ECLIPSE_COMPANY = "04";
    static final String ECLIPSE_GAME_ID = "GMSE04";
    static final String PRIMARY_SAVE_FILENAME = "super_mario_sunshine";

    private static final int MAX_ZIP_FILES = 32;
    private static final long MAX_ZIP_BYTES = 16L << 20;
    private static final int MAX_GCI_BYTES = GCI_HEADER_SIZE + MAX_BLOCKS * SECTOR_SIZE;

    enum Format { GCI, CARD_ZIP }

    static final class ImportResult {
        final Format format;
        final int fileCount;
        final String summary;

        ImportResult(Format format, int fileCount, String summary) {
            this.format = format;
            this.fileCount = fileCount;
            this.summary = summary;
        }
    }

    static final class CardEntry {
        final String gameName;
        final String company;
        final String fileName;
        final int length;
        final int time;
        final int bannerFormat;
        final int iconAddr;
        final int iconFormat;
        final int iconSpeed;
        final int commentAddr;
        final byte[] data;

        CardEntry(String gameName, String company, String fileName, int length, int time,
                  int bannerFormat, int iconAddr, int iconFormat, int iconSpeed, int commentAddr,
                  byte[] data) {
            this.gameName = gameName;
            this.company = company;
            this.fileName = fileName;
            this.length = length;
            this.time = time;
            this.bannerFormat = bannerFormat & 0xff;
            this.iconAddr = iconAddr;
            this.iconFormat = iconFormat & 0xffff;
            this.iconSpeed = iconSpeed & 0xffff;
            this.commentAddr = commentAddr;
            this.data = data;
        }

        String gameId() { return gameName + company; }

        boolean isEclipse() { return ECLIPSE_GAME_CODE.equals(gameName) && ECLIPSE_COMPANY.equals(company); }

        int blocks() { return (data.length + SECTOR_SIZE - 1) / SECTOR_SIZE; }

        /** Matches sms-port/platform/card/card.cpp::disk_name(). */
        String diskName() {
            if ("GMSE".equals(gameName) && "01".equals(company)) return safeName(fileName);
            return safeName(gameName + company + "_" + fileName);
        }

        /** Standard Dolphin .gci export filename: <company>-<gameCode>-<fileName>.gci. */
        String gciFileName() {
            return safeName(company + "-" + gameName + "-" + fileName) + ".gci";
        }
    }

    private SaveManager() {}

    /** Matches sms-port/platform/card/card.cpp::safe(). */
    static String safeName(String name) {
        StringBuilder sb = new StringBuilder(name.length());
        for (int i = 0; i < name.length(); i++) {
            char c = name.charAt(i);
            boolean ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
                || c == '_' || c == '-' || c == '.';
            sb.append(ok ? c : '_');
        }
        return sb.toString();
    }

    static CardEntry parseGci(byte[] raw) throws IOException {
        if (raw == null || raw.length < GCI_HEADER_SIZE + SECTOR_SIZE) {
            throw new IOException("Save file is too small to be a valid Dolphin .gci file.");
        }
        if (raw.length > MAX_GCI_BYTES) {
            throw new IOException("Save file exceeds the 59-block GameCube memory card limit.");
        }
        int payloadLen = raw.length - GCI_HEADER_SIZE;
        if ((payloadLen % SECTOR_SIZE) != 0) {
            throw new IOException("Invalid Dolphin .gci file: payload size (" + payloadLen + " bytes) is not a multiple of 8192 bytes.");
        }

        ByteBuffer hdr = ByteBuffer.wrap(raw, 0, GCI_HEADER_SIZE).order(ByteOrder.BIG_ENDIAN);
        String gameName = readFixedAscii(raw, 0, 4);
        String company = readFixedAscii(raw, 4, 2);
        if (!isAsciiId(gameName) || !isAsciiId(company)) {
            throw new IOException("Not a valid Dolphin .gci save file (invalid Game ID header).");
        }
        int bannerFormat = raw[7] & 0xff;
        String fileName = readCString(raw, 8, FILENAME_MAX);
        if (fileName.isEmpty()) {
            throw new IOException("Invalid Dolphin .gci file: internal save filename is empty.");
        }
        int time = hdr.getInt(0x28);
        int iconAddr = hdr.getInt(0x2C);
        int iconFormat = hdr.getShort(0x30) & 0xffff;
        int iconSpeed = hdr.getShort(0x32) & 0xffff;
        int blockCount = hdr.getShort(0x38) & 0xffff;
        int commentAddr = hdr.getInt(0x3C);

        if (blockCount <= 0 || blockCount * SECTOR_SIZE != payloadLen) {
            throw new IOException("Corrupt Dolphin .gci file: header declares " + blockCount
                + " blocks (" + ((long) blockCount * SECTOR_SIZE) + " bytes), but payload is " + payloadLen + " bytes.");
        }
        byte[] payload = Arrays.copyOfRange(raw, GCI_HEADER_SIZE, raw.length);
        return new CardEntry(gameName, company, fileName, payloadLen, time,
            bannerFormat, iconAddr, iconFormat, iconSpeed, commentAddr, payload);
    }

    static byte[] toGciBytes(CardEntry entry) throws IOException {
        if (entry.data.length == 0 || (entry.data.length % SECTOR_SIZE) != 0) {
            throw new IOException("Save payload size must be a positive multiple of 8192 bytes.");
        }
        int blocks = entry.data.length / SECTOR_SIZE;
        if (blocks > 0xffff) throw new IOException("Save file is too large for .gci format.");

        ByteBuffer out = ByteBuffer.allocate(GCI_HEADER_SIZE + entry.data.length).order(ByteOrder.BIG_ENDIAN);
        out.put(asciiPadded(entry.gameName, 4));     // 0x00..0x03
        out.put(asciiPadded(entry.company, 2));      // 0x04..0x05
        out.put((byte) 0xFF);                        // 0x06 _padding0
        out.put((byte) entry.bannerFormat);          // 0x07 bannerFormat
        out.put(asciiPadded(entry.fileName, 32));    // 0x08..0x27 fileName[32]
        out.putInt(entry.time);                      // 0x28..0x2B time
        out.putInt(entry.iconAddr);                  // 0x2C..0x2F iconAddr
        out.putShort((short) entry.iconFormat);      // 0x30..0x31 iconFormat
        out.putShort((short) entry.iconSpeed);       // 0x32..0x33 iconSpeed
        out.put((byte) 0x04);                        // 0x34 CARD_ATTR_PUBLIC
        out.put((byte) 0x00);                        // 0x35 copyTimes
        out.putShort((short) 0x0005);                // 0x36..0x37 startBlock (first data block)
        out.putShort((short) blocks);                // 0x38..0x39 length in blocks
        out.put((byte) 0xFF);                        // 0x3A _padding1[0]
        out.put((byte) 0xFF);                        // 0x3B _padding1[1]
        out.putInt(entry.commentAddr);               // 0x3C..0x3F commentAddr
        out.put(entry.data);                         // 0x40..
        return out.array();
    }

    /** Encodes exact little-endian sizeof(CARDStat) = 108 bytes matching dolphin/card/CARDStat.h. */
    static byte[] toCardStatBytes(CardEntry entry) {
        ByteBuffer st = ByteBuffer.allocate(CARD_STAT_SIZE).order(ByteOrder.LITTLE_ENDIAN);
        st.put(asciiPadded(entry.fileName, FILENAME_MAX)); // 0x00..0x1F
        st.putInt(0x20, entry.length);                     // 0x20..0x23
        st.putInt(0x24, entry.time);                       // 0x24..0x27
        byte[] g = asciiPadded(entry.gameName, 4);
        byte[] c = asciiPadded(entry.company, 2);
        for (int i = 0; i < 4; i++) st.put(0x28 + i, g[i]);
        for (int i = 0; i < 2; i++) st.put(0x2C + i, c[i]);
        st.put(0x2E, (byte) entry.bannerFormat);           // 0x2E
        st.put(0x2F, (byte) 0);                            // 0x2F struct alignment padding
        st.putInt(0x30, entry.iconAddr);                   // 0x30..0x33
        st.putShort(0x34, (short) entry.iconFormat);       // 0x34..0x35
        st.putShort(0x36, (short) entry.iconSpeed);        // 0x36..0x37
        st.putInt(0x38, entry.commentAddr);                // 0x38..0x3B
        // 0x3C..0x6B (offsetBanner, offsetBannerTlut, offsetIcon[8], offsetIconTlut, offsetData) remain 0
        return st.array();
    }

    static CardEntry fromCardStatAndData(byte[] statBytes, byte[] data, String fallbackFileName) throws IOException {
        if (statBytes == null || statBytes.length != CARD_STAT_SIZE) {
            throw new IOException("Invalid card-a .stat file (expected " + CARD_STAT_SIZE + " bytes).");
        }
        ByteBuffer st = ByteBuffer.wrap(statBytes).order(ByteOrder.LITTLE_ENDIAN);
        String fileName = readCString(statBytes, 0, FILENAME_MAX);
        if (fileName.isEmpty()) fileName = fallbackFileName;
        int length = st.getInt(0x20);
        int time = st.getInt(0x24);
        String gameName = readFixedAscii(statBytes, 0x28, 4);
        String company = readFixedAscii(statBytes, 0x2C, 2);
        int bannerFormat = statBytes[0x2E] & 0xff;
        int iconAddr = st.getInt(0x30);
        int iconFormat = st.getShort(0x34) & 0xffff;
        int iconSpeed = st.getShort(0x36) & 0xffff;
        int commentAddr = st.getInt(0x38);
        if (length == 0) length = data.length;
        if (data.length != length || data.length == 0 || (data.length % SECTOR_SIZE) != 0) {
            throw new IOException("Card save '" + fileName + "' has invalid data length (" + data.length + " bytes).");
        }
        return new CardEntry(gameName, company, fileName, length, time,
            bannerFormat, iconAddr, iconFormat, iconSpeed, commentAddr, data);
    }

    /** Loads all slots (0..126) from a card-a directory exactly as sms-port/platform/card/card.cpp::load() does. */
    static CardEntry[] loadCardSlots(File cardDir) throws IOException {
        CardEntry[] slots = new CardEntry[MAX_FILES];
        File idx = new File(cardDir, "index.txt");
        if (!idx.isFile()) return slots;
        String text = new String(Files.readAllBytes(idx.toPath()), StandardCharsets.UTF_8);
        int pos = 0, no = 0;
        while (pos < text.length() && no < MAX_FILES) {
            int nl = text.indexOf('\n', pos);
            String line = nl < 0 ? text.substring(pos) : text.substring(pos, nl);
            if (line.endsWith("\r")) line = line.substring(0, line.length() - 1);
            pos = nl < 0 ? text.length() : nl + 1;
            if (line.isEmpty()) { no++; continue; }
            String base = safeName(line);
            File datFile = new File(cardDir, base + ".dat");
            File statFile = new File(cardDir, base + ".stat");
            if (datFile.isFile() && statFile.isFile()) {
                byte[] st = Files.readAllBytes(statFile.toPath());
                if (st.length == CARD_STAT_SIZE) {
                    byte[] dat = Files.readAllBytes(datFile.toPath());
                    slots[no] = fromCardStatAndData(st, dat, line);
                }
            }
            no++;
        }
        return slots;
    }

    static List<CardEntry> listEclipseEntries(File cardDir) throws IOException {
        List<CardEntry> list = new ArrayList<>();
        for (CardEntry e : loadCardSlots(cardDir)) {
            if (e != null && e.isEclipse()) list.add(e);
        }
        return list;
    }

    /**
     * Imports a single Dolphin .gci save for Super Mario Eclipse (GMSE04) into cardDir,
     * preserving any other files already on the card and backing up the previous cardDir to backupDir.
     */
    static ImportResult importGci(File cardDir, File backupDir, InputStream in) throws IOException {
        byte[] raw = readAllBounded(in, MAX_GCI_BYTES + 1);
        if (raw.length > MAX_GCI_BYTES) {
            throw new IOException("Save file exceeds the 59-block GameCube memory card limit.");
        }
        CardEntry incoming = parseGci(raw);
        if (!incoming.isEclipse()) {
            if ("GMSE01".equals(incoming.gameId())) {
                throw new IOException("This .gci save is for GMSE01 (vanilla Super Mario Sunshine), not Super Mario Eclipse (GMSE04).");
            }
            throw new IOException("This .gci save is for " + incoming.gameId() + ", not Super Mario Eclipse (GMSE04).");
        }

        CardEntry[] slots = cardDir.isDirectory() ? loadCardSlots(cardDir) : new CardEntry[MAX_FILES];
        int targetSlot = -1;
        int firstFree = -1;
        for (int i = 0; i < MAX_FILES; i++) {
            CardEntry e = slots[i];
            if (e == null) {
                if (firstFree < 0) firstFree = i;
            } else if (e.gameName.equals(incoming.gameName) && e.company.equals(incoming.company)
                    && e.fileName.equals(incoming.fileName)) {
                targetSlot = i;
                break;
            }
        }
        if (targetSlot < 0) targetSlot = firstFree;
        if (targetSlot < 0) {
            throw new IOException("Memory card has no free file slots (maximum " + MAX_FILES + ").");
        }

        int totalBlocks = incoming.blocks();
        for (int i = 0; i < MAX_FILES; i++) {
            if (i != targetSlot && slots[i] != null) totalBlocks += slots[i].blocks();
        }
        if (totalBlocks > MAX_BLOCKS) {
            throw new IOException("Not enough space on the 59-block memory card for '" + incoming.fileName
                + "' (needs " + totalBlocks + " blocks total).");
        }

        slots[targetSlot] = incoming;
        writeCardAtomically(cardDir, backupDir, slots);
        return new ImportResult(Format.GCI, 1,
            "Dolphin .gci save '" + incoming.fileName + "' (" + incoming.blocks() + " blocks) imported. Previous save kept in local backup.");
    }

    /** Exports an Eclipse card-a file as a standard Dolphin .gci file. */
    static CardEntry exportGci(File cardDir, String fileName, OutputStream out) throws IOException {
        List<CardEntry> entries = listEclipseEntries(cardDir);
        if (entries.isEmpty()) {
            throw new IOException("No Super Mario Eclipse save found yet. Save in the game first.");
        }
        CardEntry chosen = null;
        if (fileName != null) {
            for (CardEntry e : entries) {
                if (fileName.equals(e.fileName)) { chosen = e; break; }
            }
            if (chosen == null) throw new IOException("Eclipse save '" + fileName + "' was not found on the memory card.");
        } else {
            for (CardEntry e : entries) {
                if (PRIMARY_SAVE_FILENAME.equals(e.fileName)) { chosen = e; break; }
            }
            if (chosen == null) chosen = entries.get(0);
        }
        out.write(toGciBytes(chosen));
        return chosen;
    }

    /** Exports the entire card-a directory as a .zip backup. */
    static int exportCardZip(File cardDir, OutputStream out) throws IOException {
        File[] files = cardDir.listFiles();
        if (files == null || files.length == 0) {
            throw new IOException("No save yet. Save in the game first.");
        }
        Arrays.sort(files, (a, b) -> a.getName().compareTo(b.getName()));
        int count = 0;
        try (ZipOutputStream zip = new ZipOutputStream(out)) {
            for (File f : files) {
                if (!f.isFile()) continue;
                zip.putNextEntry(new ZipEntry(f.getName()));
                try (InputStream in = new FileInputStream(f)) { copyBounded(in, zip, MAX_ZIP_BYTES); }
                zip.closeEntry();
                count++;
            }
        }
        if (count == 0) throw new IOException("No save yet. Save in the game first.");
        return count;
    }

    /** Imports a full card-a .zip backup for Super Mario Eclipse (GMSE04), backing up previous cardDir. */
    static ImportResult importCardZip(File cardDir, File backupDir, InputStream in) throws IOException {
        File parent = cardDir.getParentFile();
        if (parent != null) parent.mkdirs();
        File staged = new File(parent, "import-" + System.nanoTime());
        erase(staged);
        staged.mkdirs();
        try {
            int count = 0;
            long total = 0;
            try (ZipInputStream zip = new ZipInputStream(in)) {
                for (ZipEntry e; (e = zip.getNextEntry()) != null; ) {
                    String name = e.getName().replace('\\', '/');
                    if (name.startsWith("card-a/")) name = name.substring(7);
                    if (e.isDirectory() || name.isEmpty()) continue;
                    if (name.contains("/") || name.equals(".") || name.equals("..") || ++count > MAX_ZIP_FILES) {
                        throw new IOException("Backup must contain the card-a files, without nested folders.");
                    }
                    File f = new File(staged, name);
                    if (f.exists()) throw new IOException("Duplicate file in backup: " + name);
                    try (OutputStream out = new FileOutputStream(f)) {
                        total += copyBounded(zip, out, MAX_ZIP_BYTES - total);
                    }
                }
            }
            if (!new File(staged, "index.txt").isFile()) {
                throw new IOException("Backup is missing Eclipse card files (index.txt).");
            }
            List<CardEntry> eclipseEntries = listEclipseEntries(staged);
            if (eclipseEntries.isEmpty()) {
                throw new IOException("Backup is missing valid Super Mario Eclipse (GMSE04) card files.");
            }
            swapStagedIntoCard(staged, cardDir, backupDir);
            return new ImportResult(Format.CARD_ZIP, eclipseEntries.size(),
                "Memory card backup imported (" + eclipseEntries.size() + " Eclipse save file"
                + (eclipseEntries.size() == 1 ? "" : "s") + "). Previous save kept in local backup.");
        } finally {
            erase(staged);
        }
    }

    /** Auto-detects Dolphin .gci vs card-a .zip from magic bytes and imports into cardDir. */
    static ImportResult importAuto(File cardDir, File backupDir, InputStream in) throws IOException {
        PushbackInputStream pb = new PushbackInputStream(new BufferedInputStream(in, 8192), 4);
        byte[] magic = new byte[4];
        int n = 0;
        while (n < 4) {
            int r = pb.read(magic, n, 4 - n);
            if (r < 0) break;
            n += r;
        }
        if (n > 0) pb.unread(magic, 0, n);
        boolean isZip = n == 4 && magic[0] == 'P' && magic[1] == 'K' && magic[2] == 3 && magic[3] == 4;
        return isZip ? importCardZip(cardDir, backupDir, pb) : importGci(cardDir, backupDir, pb);
    }

    private static void writeCardAtomically(File cardDir, File backupDir, CardEntry[] slots) throws IOException {
        File parent = cardDir.getParentFile();
        if (parent != null) parent.mkdirs();
        File staged = new File(parent, "import-" + System.nanoTime());
        erase(staged);
        staged.mkdirs();
        try {
            StringBuilder idx = new StringBuilder();
            for (int i = 0; i < MAX_FILES; i++) {
                CardEntry e = slots[i];
                if (e != null) {
                    String base = e.diskName();
                    Files.write(new File(staged, base + ".dat").toPath(), e.data);
                    Files.write(new File(staged, base + ".stat").toPath(), toCardStatBytes(e));
                    idx.append(base);
                }
                idx.append('\n');
            }
            // Match sms-port/platform/card/card.cpp::save_index() trailing newline trimming
            while (idx.length() > 1 && idx.charAt(idx.length() - 1) == '\n' && idx.charAt(idx.length() - 2) == '\n') {
                idx.setLength(idx.length() - 1);
            }
            Files.write(new File(staged, "index.txt").toPath(), idx.toString().getBytes(StandardCharsets.UTF_8));
            swapStagedIntoCard(staged, cardDir, backupDir);
        } finally {
            erase(staged);
        }
    }

    private static void swapStagedIntoCard(File staged, File cardDir, File backupDir) throws IOException {
        if (!cardDir.exists()) cardDir.mkdirs();
        erase(backupDir);
        if (!cardDir.renameTo(backupDir)) {
            throw new IOException("Previous save could not be backed up.");
        }
        if (!staged.renameTo(cardDir)) {
            backupDir.renameTo(cardDir);
            throw new IOException("Save could not be installed.");
        }
    }

    private static byte[] readAllBounded(InputStream in, int maxBytes) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buf = new byte[16384];
        int total = 0;
        for (int n; (n = in.read(buf)) >= 0; ) {
            if (n == 0) continue;
            int take = Math.min(n, maxBytes - total);
            out.write(buf, 0, take);
            total += take;
            if (total >= maxBytes) break;
        }
        return out.toByteArray();
    }

    private static long copyBounded(InputStream in, OutputStream out, long limit) throws IOException {
        byte[] buf = new byte[65536];
        long total = 0;
        for (int n; (n = in.read(buf)) >= 0; ) {
            if (n == 0) continue;
            total += n;
            if (total > limit) throw new IOException("Save backup is too large.");
            out.write(buf, 0, n);
        }
        return total;
    }

    private static byte[] asciiPadded(String s, int len) {
        byte[] out = new byte[len];
        byte[] src = s.getBytes(StandardCharsets.US_ASCII);
        System.arraycopy(src, 0, out, 0, Math.min(src.length, len));
        return out;
    }

    private static String readFixedAscii(byte[] b, int off, int len) {
        return new String(b, off, len, StandardCharsets.US_ASCII);
    }

    private static String readCString(byte[] b, int off, int maxLen) {
        int end = off;
        while (end < off + maxLen && b[end] != 0) end++;
        return new String(b, off, end - off, StandardCharsets.US_ASCII);
    }

    private static boolean isAsciiId(String s) {
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) return false;
        }
        return !s.isEmpty();
    }

    private static void erase(File f) throws IOException {
        if (f == null || !f.exists()) return;
        if (f.isDirectory()) {
            File[] files = f.listFiles();
            if (files == null) throw new IOException("Cannot read " + f.getName());
            for (File child : files) erase(child);
        }
        if (!f.delete()) throw new IOException("Cannot remove " + f.getName());
    }
}
