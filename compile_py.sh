#!/usr/bin/env bash
set -Eeuo pipefail

# Raspberry Pi 4 Yocto: incremental build -> verified SD selection -> flash -> restore.
# Run as your regular user (sudo is requested only for privileged operations).
YOCTO="$HOME/Documents/learning/linux/robot/yocto"
BUILD="$YOCTO/build-pi"
BACKUP="$HOME/robot-card-backup.my4xfr"
MACHINE="raspberrypi4-64"
IMAGE_NAME="core-image-minimal"
IMAGE="$BUILD/tmp/deploy/images/$MACHINE/$IMAGE_NAME-$MACHINE.rootfs.wic.bz2"

# Identifies the USB *reader*, not necessarily the individual SD card inside it.
EXPECTED_SERIAL="20240418000000"
# Size is verified by a bounded range instead of hardcoding a decimal lsblk string.
MIN_SIZE_BYTES=$((110 * 1024 * 1024 * 1024))
MAX_SIZE_BYTES=$((130 * 1024 * 1024 * 1024))

BOOT_MOUNT=""
ROOT_MOUNT=""
FLASH_STARTED=0
SUCCESS=0

fail() { printf '\nERROR: %s\n' "$*" >&2; exit 1; }
cleanup() {
    local rc=$?
    trap - EXIT
    if [[ -n "$ROOT_MOUNT" ]] && mountpoint -q "$ROOT_MOUNT"; then
        sudo umount "$ROOT_MOUNT" || printf 'WARNING: Could not unmount %s\n' "$ROOT_MOUNT" >&2
    fi
    if [[ -n "$BOOT_MOUNT" ]] && mountpoint -q "$BOOT_MOUNT"; then
        sudo umount "$BOOT_MOUNT" || printf 'WARNING: Could not unmount %s\n' "$BOOT_MOUNT" >&2
    fi
    if [[ -n "$ROOT_MOUNT" ]] && ! mountpoint -q "$ROOT_MOUNT"; then rmdir "$ROOT_MOUNT" 2>/dev/null || true; fi
    if [[ -n "$BOOT_MOUNT" ]] && ! mountpoint -q "$BOOT_MOUNT"; then rmdir "$BOOT_MOUNT" 2>/dev/null || true; fi
    if (( rc != 0 )); then
        printf '\nStopped. Check mounts and device status before removing the SD card.\n' >&2
        if (( FLASH_STARTED )); then printf 'Flashing had started; card contents might be incomplete.\n' >&2; fi
    fi
    exit "$rc"
}
trap cleanup EXIT

for cmd in lsblk mountpoint bzcat dd mount umount sync cmp awk grep sudo mktemp install bitbake readlink; do
    # bitbake is loaded after sourcing the Yocto environment, checked separately.
    [[ "$cmd" == bitbake ]] && continue
    command -v "$cmd" >/dev/null || fail "Missing command: $cmd"
done
[[ -f "$YOCTO/poky/oe-init-build-env" ]] || fail "Missing Yocto init script."
[[ -d "$BUILD" ]] || fail "Missing build directory: $BUILD"
[[ -d "$BACKUP" ]] || fail "Missing backup folder: $BACKUP"

# Check all essential settings before building, or especially flashing.
for rel in etc/wpa_supplicant.conf etc/network/interfaces home/root/.ssh/authorized_keys etc/dropbear/dropbear_rsa_host_key; do
    sudo test -s "$BACKUP/$rel" || fail "Backup file missing, empty, or inaccessible: $BACKUP/$rel"
done

printf '=== Incremental Yocto build ===\n'
cd "$YOCTO"
# Yocto's init script expects some optional variables to be unset.
set +u
# shellcheck disable=SC1091
source "$YOCTO/poky/oe-init-build-env" "$BUILD"
set -u
command -v bitbake >/dev/null || fail 'bitbake not found after sourcing Yocto.'
bitbake "$IMAGE_NAME"
[[ -s "$IMAGE" ]] || fail "Expected image missing: $IMAGE"

printf '\n=== Image to flash ===\n%s\n' "$IMAGE"
ls -lhL "$IMAGE"
printf '\n=== Connected disks: VERIFY TARGET ===\n'
lsblk -o NAME,PATH,SIZE,MODEL,SERIAL,TRAN,RM,TYPE,MOUNTPOINTS

# Select by the known USB reader serial, NOT by /dev/sdX which can change.
mapfile -t usb_disks < <(lsblk -dnpo NAME,TRAN,TYPE | awk '$2 == "usb" && $3 == "disk" {print $1}')
candidates=()
for disk in "${usb_disks[@]}"; do
    serial="$(lsblk -dn -o SERIAL "$disk" | awk '{$1=$1;print}')"
    if [[ "$serial" == "$EXPECTED_SERIAL" ]]; then candidates+=("$disk"); fi
done
(( ${#candidates[@]} == 1 )) || fail "Found ${#candidates[@]} USB disks matching expected serial $EXPECTED_SERIAL. Refusing to guess."
DEVICE="${candidates[0]}"

# Capture block-device identity and size before approval and recheck afterward.
check_disk() {
    [[ -b "$DEVICE" ]] || fail "Disk disappeared: $DEVICE"
    [[ "$(lsblk -dn -o TYPE "$DEVICE")" == disk ]] || fail "Target no longer a disk: $DEVICE"
    [[ "$(lsblk -dn -o TRAN "$DEVICE")" == usb ]] || fail "Target no longer USB: $DEVICE"
    local serial size
    serial="$(lsblk -dn -o SERIAL "$DEVICE" | awk '{$1=$1;print}')"
    [[ "$serial" == "$EXPECTED_SERIAL" ]] || fail 'USB reader serial changed.'
    size="$(lsblk -bdn -o SIZE "$DEVICE" | awk '{$1=$1;print}')"
    [[ "$size" =~ ^[0-9]+$ ]] || fail 'Unable to determine target size.'
    (( size >= MIN_SIZE_BYTES && size <= MAX_SIZE_BYTES )) || fail "Unexpected target capacity: $size bytes"
    # Any mounted child partition (or the disk itself) means abort.
    if [[ -n "$(lsblk -nr -o MOUNTPOINTS "$DEVICE" | tr -d '[:space:]')" ]]; then
        fail "Target $DEVICE has mounted partitions; unmount them first."
    fi
}
check_disk
ORIGINAL_MAJMIN="$(lsblk -dn -o MAJ:MIN "$DEVICE" | awk '{$1=$1;print}')"
ORIGINAL_SIZE="$(lsblk -bdn -o SIZE "$DEVICE" | awk '{$1=$1;print}')"
ORIGINAL_SYSFS="$(readlink -f "/sys/dev/block/$ORIGINAL_MAJMIN")"
[[ -n "$ORIGINAL_SYSFS" && -d "$ORIGINAL_SYSFS" ]] || fail 'Cannot verify target sysfs identity.'

printf '\n=== DESTRUCTIVE TARGET ===\n'
lsblk -o NAME,PATH,SIZE,MODEL,SERIAL,TRAN,TYPE "$DEVICE"
printf '\nImage: %s\nBackup: %s\n' "$IMAGE" "$BACKUP"
printf '\nWARNING: ALL DATA ON %s WILL BE ERASED.\n' "$DEVICE"
printf 'Verify that this is your 128 GB SD card in the expected USB reader.\n'
printf 'Press ENTER to FLASH, or Ctrl+C to cancel: '
IFS= read -r answer || fail 'Confirmation input unavailable.'
[[ -z "$answer" ]] || fail 'Only empty Enter is accepted.'

# Check the selection still points to the same kernel block device.
check_disk
[[ "$(lsblk -dn -o MAJ:MIN "$DEVICE" | awk '{$1=$1;print}')" == "$ORIGINAL_MAJMIN" ]] || fail 'Block-device identity changed.'
[[ "$(lsblk -bdn -o SIZE "$DEVICE" | awk '{$1=$1;print}')" == "$ORIGINAL_SIZE" ]] || fail 'Device capacity changed.'
[[ "$(readlink -f "/sys/dev/block/$ORIGINAL_MAJMIN")" == "$ORIGINAL_SYSFS" ]] || fail 'Device topology changed.'

printf '\n=== Flashing (do not remove card) ===\n'
FLASH_STARTED=1
bzcat -- "$IMAGE" | sudo dd of="$DEVICE" bs=4M status=progress conv=fsync
sudo sync

if command -v partprobe >/dev/null; then sudo partprobe "$DEVICE" || true; fi
if command -v udevadm >/dev/null; then sudo udevadm settle; fi

# Yocto .wic layout has two partitions: boot then rootfs.
mapfile -t partitions < <(lsblk -nrpo NAME,TYPE "$DEVICE" | awk '$2 == "part" {print $1}')
(( ${#partitions[@]} == 2 )) || fail "Expected exactly 2 partitions after flashing; found ${#partitions[@]}."
BOOT_PART="${partitions[0]}"
ROOT_PART="${partitions[1]}"
BOOT_MOUNT="$(mktemp -d /tmp/robot-boot.XXXXXX)"
ROOT_MOUNT="$(mktemp -d /tmp/robot-root.XXXXXX)"
sudo mount "$BOOT_PART" "$BOOT_MOUNT"
sudo mount "$ROOT_PART" "$ROOT_MOUNT"

printf '\n=== Restoring known-working network and SSH settings ===\n'
sudo install -d -o root -g root -m 755 "$ROOT_MOUNT/etc/network"
sudo install -d -o root -g root -m 755 "$ROOT_MOUNT/etc/dropbear"
sudo install -d -o root -g root -m 700 "$ROOT_MOUNT/home/root/.ssh"
sudo install -o root -g root -m 644 "$BACKUP/etc/network/interfaces" "$ROOT_MOUNT/etc/network/interfaces"
sudo install -o root -g root -m 600 "$BACKUP/etc/wpa_supplicant.conf" "$ROOT_MOUNT/etc/wpa_supplicant.conf"
sudo install -o root -g root -m 600 "$BACKUP/home/root/.ssh/authorized_keys" "$ROOT_MOUNT/home/root/.ssh/authorized_keys"
sudo install -o root -g root -m 600 "$BACKUP/etc/dropbear/dropbear_rsa_host_key" "$ROOT_MOUNT/etc/dropbear/dropbear_rsa_host_key"

# Optional Wi-Fi diagnostic scripts.
for rel in etc/rcS.d/S99wifi-debug etc/rcS.d/S99wifi-reachability; do
    if sudo test -f "$BACKUP/$rel"; then
        sudo install -d -o root -g root -m 755 "$ROOT_MOUNT/etc/rcS.d"
        sudo install -o root -g root -m 755 "$BACKUP/$rel" "$ROOT_MOUNT/$rel"
    fi
done

for rel in etc/network/interfaces etc/wpa_supplicant.conf home/root/.ssh/authorized_keys etc/dropbear/dropbear_rsa_host_key; do
    sudo cmp "$BACKUP/$rel" "$ROOT_MOUNT/$rel" || fail "Restored file differs: $rel"
done

if [[ -f "$BOOT_MOUNT/config.txt" ]]; then
    if grep -n '^dtoverlay=robot-led$' "$BOOT_MOUNT/config.txt"; then
        echo 'Robot LED overlay enabled.'
    else
        printf 'WARNING: robot-led overlay not enabled in config.txt.\n' >&2
    fi
else
    printf 'WARNING: boot config.txt not found.\n' >&2
fi

sudo sync
sudo umount "$ROOT_MOUNT" || fail 'Root filesystem unmount failed; do not remove SD card.'
sudo umount "$BOOT_MOUNT" || fail 'Boot filesystem unmount failed; do not remove SD card.'
rmdir "$ROOT_MOUNT" "$BOOT_MOUNT"
ROOT_MOUNT=""
BOOT_MOUNT=""
SUCCESS=1
printf '\nSUCCESS: image flashed, critical backup files verified, partitions safely unmounted.\n'
