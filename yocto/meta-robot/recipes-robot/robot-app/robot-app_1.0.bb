
SUMMARY = "Robot userspace application"
LICENSE = "CLOSED"

FILESEXTRAPATHS:prepend := "${THISDIR}/../../../../src_userspace:"

SRC_URI = " \
    file://Makefile \
    file://app \
    file://middleware \
    file://utility \
"

S = "${WORKDIR}"

do_compile() {
    oe_runmake CXX="${CXX}"
}

do_install() {
    install -d ${D}${bindir}

    install -m 0755 ${S}/bin/robot ${D}${bindir}/robot
    install -m 0755 ${S}/bin/robot_launcher ${D}${bindir}/robot_launcher
    install -m 0755 ${S}/bin/robot_comms_host ${D}${bindir}/robot_comms_host
}

