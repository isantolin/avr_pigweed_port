"""Select the ELF output of an AVR firmware target for host-side runfiles."""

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

    # toolchains_avr's avr_firmware rule declares its outputs as [ELF, HEX].
    # Keep only the ELF in the host test's runfiles without depending on the
    # rule's custom provider implementation.
    outputs = firmware.files.to_list()
    if len(outputs) != 2:
        fail("expected AVR firmware ELF and HEX outputs, got {}".format(len(outputs)))
    return [DefaultInfo(files = depset([outputs[0]]))]

avr_firmware_runfile = rule(
    implementation = _avr_firmware_runfile_impl,
    attrs = {
        "firmware": attr.label(
            cfg = _avr_platform_transition,
            mandatory = True,
        ),
    },
)
