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
    firmware = ctx.attr.firmware
    # Split transitions expose a sequence of configured targets. Accept either
    # shape so the rule remains compatible with the transition implementation.
    if type(firmware) == "list":
        if len(firmware) != 1:
            fail("expected exactly one ATmega2560 firmware target, got {}".format(len(firmware)))
        firmware = firmware[0]

    if AvrFirmwareInfo not in firmware:
        fail("{} must provide AvrFirmwareInfo".format(ctx.attr.firmware.label))
    # Consume the toolchain's declared ELF provider instead of relying on
    # DefaultInfo output ordering or assuming a fixed number of firmware files.
    return [DefaultInfo(files = depset([firmware[AvrFirmwareInfo].elf]))]

avr_firmware_runfile = rule(
    implementation = _avr_firmware_runfile_impl,
    attrs = {
        "firmware": attr.label(
            cfg = _avr_platform_transition,
            mandatory = True,
        ),
    },
)
