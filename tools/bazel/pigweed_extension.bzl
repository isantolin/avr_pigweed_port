"""Creates the single AVR-patched Pigweed repository owned by this port."""

_PIGWEED_COMMIT = "247492d08e49dc912bc60e855b57c542a84257df"
_PIGWEED_REMOTE = "https://pigweed.googlesource.com/pigweed/pigweed.git"

def _pigweed_repository_impl(ctx):
    clone = ctx.execute(
        ["git", "clone", "--filter=blob:none", "--no-checkout", _PIGWEED_REMOTE, "."],
        timeout = 600,
    )
    if clone.return_code:
        fail("Pigweed clone failed: %s%s" % (clone.stdout, clone.stderr))

    fetch = ctx.execute(
        ["git", "fetch", "--depth=1", "origin", _PIGWEED_COMMIT],
        timeout = 600,
    )
    if fetch.return_code:
        fail("Pigweed fetch failed: %s%s" % (fetch.stdout, fetch.stderr))

    checkout = ctx.execute(["git", "checkout", "--detach", "FETCH_HEAD"])
    if checkout.return_code:
        fail("Pigweed checkout failed: %s%s" % (checkout.stdout, checkout.stderr))

    for patch in ctx.attr.patches:
        result = ctx.execute(
            ["git", "apply", "--whitespace=nowarn", str(ctx.path(patch))],
            timeout = 120,
        )
        if result.return_code:
            context = ctx.execute(["git", "show", "HEAD:pw_transfer/BUILD.bazel"])
            fail("Failed applying port-owned Pigweed patch %s: %s%s\nPinned upstream pw_transfer/BUILD.bazel:\n%s" % (
                patch,
                result.stdout,
                result.stderr,
                "\n".join(context.stdout.splitlines()[0:45]),
            ))

    ctx.file("AVR_PIGWEED_REVISION", _PIGWEED_COMMIT + "\n")
    ctx.file("AVR_PIGWEED_PATCH_OWNER", "isantolin/avr_pigweed_port\n")

_pigweed_repository = repository_rule(
    implementation = _pigweed_repository_impl,
    attrs = {
        "patches": attr.label_list(
            allow_files = [".patch"],
            default = [
                Label("//patches:0000-avr-libstdcpp-headers.patch"),
                Label("//patches:0001-avr-pw-transfer-and-protobuf.patch"),
                Label("//patches:0003b-avr-pw-transfer-bazel-targets.patch"),
            ],
        ),
    },
)

def _pigweed_extension_impl(module_ctx):
    _pigweed_repository(name = "pigweed")
    return module_ctx.extension_metadata(reproducible = True)

pigweed = module_extension(implementation = _pigweed_extension_impl)
