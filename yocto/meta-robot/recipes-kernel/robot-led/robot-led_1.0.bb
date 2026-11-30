SUMMARY = "Robot SPI LED kernel module"
LICENSE = "CLOSED"

inherit module

FILESEXTRAPATHS:prepend := "${THISDIR}/../../../../src_kernel/driver:"
SRC_URI = "file://Makefile file://d_led_spi.c"
S = "${WORKDIR}"

EXTRA_OEMAKE += "KDIR=${STAGING_KERNEL_DIR}"