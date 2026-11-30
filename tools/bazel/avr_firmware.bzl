"""Small, hermetic AVR C firmware action backed by a pinned AVR GCC toolchain."""

def _avr_firmware_impl(ctx):
    output = ctx.actions.declare_file(ctx.label.name + ".elf")
    compiler = ctx.executable.compiler
    args = ctx.actions.args()
    args.add("-B" + compiler.dirname + "/")
    args.add("-mmcu=atmega2560")
    args.add("-DF_CPU=16000000UL")
    args.add("-std=gnu11")
    args.add("-Os")
    args.add("-g")
    args.add("-Wall")
    args.add("-Wextra")
    args.add("-Werror")
    args.add_all(ctx.files.srcs)
    args.add("-o")
    args.add(output)

    ctx.actions.run(
        executable = compiler,
        arguments = [args],
        inputs = depset(
            direct = ctx.files.srcs + ctx.files.hdrs,
            transitive = [ctx.attr.toolchain_files[DefaultInfo].files],
        ),
        tools = [compiler],
        outputs = [output],
        mnemonic = "AvrFirmware",
        progress_message = "Building ATmega2560 firmware %{label}",
    )
    return DefaultInfo(files = depset([output]))

avr_firmware = rule(
    implementation = _avr_firmware_impl,
    attrs = {
        "srcs": attr.label_list(
            allow_files = [".c"],
            mandatory = True,
        ),
        "hdrs": attr.label_list(allow_files = True),
        "compiler": attr.label(
            executable = True,
            cfg = "exec",
            allow_files = True,
            mandatory = True,
        ),
        "toolchain_files": attr.label(
            allow_files = True,
            mandatory = True,
        ),
    },
)
