SUMMARY = "Device tree overlay for the robot SPI LEDs"
LICENSE = "CLOSED"

inherit devicetree

COMPATIBLE_MACHINE = "^raspberrypi4-64$"
FILESEXTRAPATHS:prepend := "${THISDIR}/../../../../src_kernel/dts:"
SRC_URI = "file://robot-led-overlay.dts"
