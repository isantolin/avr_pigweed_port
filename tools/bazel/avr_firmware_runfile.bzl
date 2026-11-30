"""Select the ELF output of an AVR firmware target for host-side runfiles."""

load("@avr//avr:defs.bzl", "AvrFirmwareInfo")

def _avr_platform_transition_impl(_settings, _attr):
    return {
        "//command_line_option:platforms": ["//:atmega2560"],
    }

_avr_platform_transition = transition(
    implementation = _avr_platform_transition_impl,
    inputs = [],
    outputs = ["//command_line_option:platforms"],
)

def _avr_firmware_runfile_impl(ctx):
    firmware = ctx.attr.firmware[AvrFirmwareInfo]
    return [DefaultInfo(files = depset([firmware.elf]))]

avr_firmware_runfile = rule(
    implementation = _avr_firmware_runfile_impl,
    attrs = {
        "firmware": attr.label(
            cfg = _avr_platform_transition,
            mandatory = True,
            providers = [AvrFirmwareInfo],
        ),
    },
)
