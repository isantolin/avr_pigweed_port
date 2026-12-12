load("@pigweed//pw_build:python.bzl", "pw_py_test")


def avr_simavr_probe_test(
        name,
        firmware_runfile,
        expected_marker,
        timeout_sec = 120,
        size = None,
        timeout = None):
    optional_args = {}
    if size != None:
        optional_args["size"] = size
    if timeout != None:
        optional_args["timeout"] = timeout

    pw_py_test(
        name = name,
        srcs = ["//tools:ci/run_simavr_probe_test.py"],
        main = "//tools:ci/run_simavr_probe_test.py",
        data = [
            firmware_runfile,
            "//tools/pw_emu_avr:simavr_pty_runner",
            "//:pigweed_tcp.json",
            "//tools/pw_emu_avr:targets.json",
        ],
        env = {
            "PW_EMU_AVR_RUNNER": "$(rootpath //tools/pw_emu_avr:simavr_pty_runner)",
            "PW_EMU_AVR_CONFIG": "$(rootpath //:pigweed_tcp.json)",
            "AVR_PROBE_FIRMWARE": "$(rootpath %s)" % firmware_runfile,
            "AVR_EXPECTED_MARKER": expected_marker,
            "AVR_PROBE_TIMEOUT_SEC": str(timeout_sec),
        },
        deps = ["//tools/pw_emu_avr:pw_emu_avr_py"],
        **optional_args
    )
