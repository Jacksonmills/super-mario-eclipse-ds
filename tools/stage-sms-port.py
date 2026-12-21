#!/usr/bin/env python3
"""Stage a patched copy of sms-port/ in the build directory without mutating
the pinned sms-port git submodule.

Untouched directories (such as decomp/) and untouched files are symlinked so
staging completes in milliseconds, while files touched by patches/sms-port/*.patch
are copied, patched, and written only when their content changes (preserving
Ninja incremental build timestamps).
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile


SYMLINK_TOP_DIRS = {"decomp", "docs", "assets", "rom", "mods", "build", ".git"}


def parse_touched_files(patch_files):
    touched = set()
    hdr_re = re.compile(r"^\+\+\+ b/([^\t\r\n]+)")
    for pf in patch_files:
        with open(pf, "r", encoding="utf-8", errors="replace") as f:
            for line in f:
                m = hdr_re.match(line)
                if m:
                    rel = m.group(1).strip()
                    if rel != "/dev/null":
                        touched.add(rel)
    return sorted(touched)


def write_if_changed(src_path, dst_path):
    os.makedirs(os.path.dirname(dst_path), exist_ok=True)
    with open(src_path, "rb") as f:
        new_data = f.read()
    if os.path.islink(dst_path):
        os.unlink(dst_path)
    elif os.path.exists(dst_path):
        with open(dst_path, "rb") as f:
            if f.read() == new_data:
                return
    with open(dst_path, "wb") as f:
        f.write(new_data)
    shutil.copymode(src_path, dst_path)


def ensure_symlink(target, link_path):
    os.makedirs(os.path.dirname(link_path), exist_ok=True)
    if os.path.islink(link_path):
        if os.readlink(link_path) == target:
            return
        os.unlink(link_path)
    elif os.path.isdir(link_path):
        shutil.rmtree(link_path)
    elif os.path.exists(link_path):
        os.unlink(link_path)
    os.symlink(target, link_path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src", help="Path to clean sms-port submodule")
    ap.add_argument("patches_dir", help="Path to patches/sms-port directory")
    ap.add_argument("out", help="Output staged sms-port directory inside build tree")
    args = ap.parse_args()

    src_root = os.path.abspath(args.src)
    patches_dir = os.path.abspath(args.patches_dir)
    out_root = os.path.abspath(args.out)

    patch_files = []
    if os.path.isdir(patches_dir):
        patch_files = sorted(
            os.path.join(patches_dir, f)
            for f in os.listdir(patches_dir)
            if f.endswith(".patch")
        )

    touched = set(parse_touched_files(patch_files))
    os.makedirs(out_root, exist_ok=True)

    # Track every valid relative path in out_root so we can prune stale entries.
    expected_entries = set()

    # 1. Symlink top-level untouched heavy directories and mirror remaining tree.
    for entry in os.listdir(src_root):
        if entry == ".git":
            continue
        src_entry = os.path.join(src_root, entry)
        out_entry = os.path.join(out_root, entry)
        if entry in SYMLINK_TOP_DIRS and os.path.isdir(src_entry):
            if not any(t == entry or t.startswith(entry + "/") for t in touched):
                ensure_symlink(src_entry, out_entry)
                expected_entries.add(entry)
                continue

        if os.path.isdir(src_entry) and not os.path.islink(src_entry):
            for dirpath, dirnames, filenames in os.walk(src_entry):
                dirnames[:] = [d for d in dirnames if d != ".git"]
                rel_dir = os.path.relpath(dirpath, src_root)
                os.makedirs(os.path.join(out_root, rel_dir), exist_ok=True)
                for fn in filenames:
                    rel = os.path.join(rel_dir, fn)
                    expected_entries.add(rel)
                    if rel in touched:
                        continue
                    ensure_symlink(os.path.join(src_root, rel), os.path.join(out_root, rel))
        else:
            expected_entries.add(entry)
            if entry not in touched:
                ensure_symlink(src_entry, out_entry)

    # 2. Apply patches into a scratch directory containing copies of touched files.
    with tempfile.TemporaryDirectory(prefix="sms_port_stage_") as scratch:
        for rel in touched:
            src_file = os.path.join(src_root, rel)
            dst_file = os.path.join(scratch, rel)
            os.makedirs(os.path.dirname(dst_file), exist_ok=True)
            if os.path.exists(src_file):
                shutil.copy2(src_file, dst_file)

        for pf in patch_files:
            proc = subprocess.run(
                ["patch", "-p1", "--quiet", "--force", "-d", scratch, "-i", pf],
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
            )
            if proc.returncode != 0:
                sys.stderr.write(f"FAIL: patch {pf} failed (exit {proc.returncode}):\n")
                sys.stderr.write(proc.stdout)
                sys.stderr.write(proc.stderr)
                return 1

        for rel in touched:
            expected_entries.add(rel)
            patched_file = os.path.join(scratch, rel)
            out_file = os.path.join(out_root, rel)
            if os.path.exists(patched_file):
                write_if_changed(patched_file, out_file)
            elif os.path.exists(out_file) or os.path.islink(out_file):
                os.unlink(out_file)

    # 3. Prune stale files in out_root (not recursing into symlinked dirs).
    for dirpath, dirnames, filenames in os.walk(out_root, topdown=True):
        keep_dirs = []
        for d in dirnames:
            full = os.path.join(dirpath, d)
            rel = os.path.relpath(full, out_root)
            if os.path.islink(full):
                if rel not in expected_entries:
                    os.unlink(full)
            else:
                keep_dirs.append(d)
        dirnames[:] = keep_dirs
        for fn in filenames:
            full = os.path.join(dirpath, fn)
            rel = os.path.relpath(full, out_root)
            if rel not in expected_entries:
                os.unlink(full)

    return 0


if __name__ == "__main__":
    sys.exit(main())
