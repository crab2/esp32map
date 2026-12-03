Import("env")
import os
import subprocess

def merge_bin(source, target, env):
    build_dir = env.subst("$BUILD_DIR")
    firmware_bin = os.path.join(build_dir, "firmware.bin")
    bootloader_bin = os.path.join(build_dir, "bootloader.bin")
    partitions_bin = os.path.join(build_dir, "partitions.bin")
    merged_bin = os.path.join(build_dir, "motopod185-merged.bin")

    esptool_py = env.subst("$OBJCOPY")
    python_exe = env.subst("$PYTHONEXE")
    flash_mode = env.BoardConfig().get("build.flash_mode", "qio")

    flash_images = env.Flatten(env.get("FLASH_EXTRA_IMAGES", []))
    cmd = [
        python_exe,
        esptool_py,
        "--chip", "esp32s3",
        "merge_bin",
        "-o", merged_bin,
        "--flash_mode", flash_mode,
        "--flash_freq", "80m",
        "--flash_size", "16MB",
    ]

    added_offsets = set()
    for i in range(0, len(flash_images), 2):
        offset = str(flash_images[i])
        path = env.subst(str(flash_images[i + 1]))
        if os.path.exists(path):
            cmd.extend([offset, path])
            added_offsets.add(offset.lower())

    if "0x0" not in added_offsets and "0x0000" not in added_offsets and os.path.exists(bootloader_bin):
        cmd.extend(["0x0", bootloader_bin])
    if "0x8000" not in added_offsets and os.path.exists(partitions_bin):
        cmd.extend(["0x8000", partitions_bin])

    cmd.extend(["0x10000", firmware_bin])

    print("[MotoPod] Generating single-file merged firmware:", merged_bin)
    subprocess.check_call(cmd)
    size_kb = os.path.getsize(merged_bin) / 1024.0
    print(f"[MotoPod] Merged firmware ready: {merged_bin} ({size_kb:.1f} KiB)")

env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge_bin)
