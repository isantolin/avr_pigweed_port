#!/usr/bin/env python3
"""Compile Arduino Mega consumers with Bazel-declared tools and source inputs."""

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


def parse_args():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", required=True)
    parser.add_argument("--export-root", required=True)
    parser.add_argument("--core-manifest", required=True)
    parser.add_argument("--avr-gxx", required=True)
    parser.add_argument("--avr-size", required=True)
    parser.add_argument("--output", required=True)
    parser.add_argument("--sketch", action="append", default=[])
    parser.add_argument("--probe", action="append", default=[])
    return parser.parse_args()


def run(command, env, capture=False):
    command = [str(part) for part in command]
    print("+ " + " ".join(command), file=sys.stderr, flush=True)
    try:
        result = subprocess.run(
            command,
            check=True,
            env=env,
            text=True,
            stdout=subprocess.PIPE if capture else None,
            stderr=subprocess.STDOUT if capture else None,
        )
    except subprocess.CalledProcessError as error:
        if error.stdout:
            print(error.stdout, file=sys.stderr, flush=True)
        raise
    return result.stdout if capture else ""


def repository_relative(entry):
    short_path = entry["short_path"].replace("\\", "/")
    workspace = entry.get("workspace", "")
    if not workspace:
        return Path(short_path)
    prefix = "../" + workspace + "/"
    if not short_path.startswith(prefix):
        raise ValueError("Unexpected Arduino core short_path: " + short_path)
    return Path(short_path[len(prefix):])


def stage_core(manifest_path, data_root):
    core_root = data_root / "packages" / "arduino" / "hardware" / "avr" / "1.8.8"
    entries = json.loads(Path(manifest_path).read_text(encoding="utf-8"))
    for entry in entries:
        source = Path(entry["path"])
        relative = repository_relative(entry)
        destination = core_root / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, destination)
    for required in (
        "platform.txt",
        "boards.txt",
        "cores/arduino/Arduino.h",
        "variants/mega/pins_arduino.h",
    ):
        if not (core_root / required).is_file():
            raise FileNotFoundError("Pinned ArduinoCore-avr lacks " + required)
    return core_root


def stage_libraries(export_root, user_root):
    libraries = user_root / "libraries"
    libraries.mkdir(parents=True, exist_ok=True)
    for name in ("PigweedAVR", "Nanopb"):
        source = export_root / name
        if not source.is_dir():
            raise FileNotFoundError("Arduino export is missing " + str(source))
        shutil.copytree(source, libraries / name)
    return libraries


def compile_probes(probes, avr_gxx, export_root, env):
    include_dirs = (
        export_root / "PigweedAVR" / "gcc15" / "include",
        export_root / "PigweedAVR" / "src",
        export_root / "Nanopb" / "src",
    )
    for include in include_dirs:
        if not include.is_dir():
            raise FileNotFoundError("Missing exported include directory " + str(include))
    flags = [
        "-mmcu=atmega2560",
        "-DF_CPU=16000000UL",
        "-std=gnu++20",
        "-DPW_RPC_USE_GLOBAL_MUTEX=0",
        "-DPW_RPC_DYNAMIC_ALLOCATION=0",
        "-DPW_TRANSFER_COOPERATIVE=1",
        "-DPW_TRANSFER_COOPERATIVE_QUEUE_CAPACITY=2",
        "-DPW_TRANSFER_COOPERATIVE_CHUNK_BUFFER_SIZE=32",
        "-fsyntax-only",
    ]
    flags.extend("-I" + str(include) for include in include_dirs)
    for probe in probes:
        run([avr_gxx, *flags, probe], env)


def compile_sketches(sketches, cli, cli_config, avr_gxx, avr_size,
                     libraries, export_root, output_root, env):
    extra_flags = " ".join([
        "-std=gnu++20",
        "-I" + str(export_root / "PigweedAVR" / "gcc15" / "include"),
        "-I" + str(export_root / "Nanopb" / "src"),
        "-DPW_RPC_USE_GLOBAL_MUTEX=0",
        "-DPW_RPC_DYNAMIC_ALLOCATION=0",
        "-DPW_TRANSFER_COOPERATIVE=1",
        "-DPW_TRANSFER_COOPERATIVE_QUEUE_CAPACITY=2",
        "-DPW_TRANSFER_COOPERATIVE_CHUNK_BUFFER_SIZE=32",
    ])
    for sketch in sketches:
        sketch_path = Path(sketch)
        project = sketch_path.stem
        with tempfile.TemporaryDirectory(prefix="arduino-mega-") as temporary:
            temporary_root = Path(temporary)
            sketch_root = temporary_root / project
            sketch_root.mkdir()
            shutil.copyfile(sketch_path, sketch_root / (project + ".ino"))
            build_root = temporary_root / "build"
            build_root.mkdir()
            command = [
                cli,
                "--config-file", cli_config,
                "compile",
                "--fqbn", "arduino:avr:mega",
                "--build-property", "compiler.path=" + str(Path(avr_gxx).parent) + os.sep,
                "--build-property", "compiler.cpp.extra_flags=" + extra_flags,
                "--libraries", libraries,
                "--build-path", build_root,
                str(sketch_root),
            ]
            run(command, env)
            elf_files = sorted(build_root.glob("*.elf"))
            if len(elf_files) != 1:
                raise FileNotFoundError(
                    "Expected one ELF for " + project + ", found " +
                    ", ".join(str(path) for path in elf_files)
                )
            size = run(
                [avr_size, "-A", elf_files[0]],
                env,
                capture=True,
            )
            destination = output_root / project
            destination.mkdir(parents=True, exist_ok=True)
            for pattern in ("*.elf", "*.hex", "*.map"):
                for artifact in build_root.glob(pattern):
                    shutil.copy2(artifact, destination / artifact.name)
            (destination / "size.txt").write_text(size, encoding="utf-8")


def main():
    args = parse_args()
    cli = Path(args.cli).resolve()
    avr_gxx = Path(args.avr_gxx).resolve()
    avr_size = Path(args.avr_size).resolve()
    export_root = Path(args.export_root).resolve()
    output = Path(args.output)
    output.mkdir(parents=True, exist_ok=True)
    for executable in (cli, avr_gxx, avr_size):
        if not executable.is_file() or not os.access(executable, os.X_OK):
            raise FileNotFoundError("Bazel executable unavailable: " + str(executable))

    with tempfile.TemporaryDirectory(prefix="arduino-bazel-consumer-") as temporary:
        temp_root = Path(temporary)
        data_root, user_root, downloads_root = (
            temp_root / "data", temp_root / "user", temp_root / "downloads"
        )
        home_root, tmp_root = temp_root / "home", temp_root / "tmp"
        for path in (data_root, user_root, downloads_root, home_root, tmp_root):
            path.mkdir()
        config_file = temp_root / "arduino-cli.yaml"
        config_file.write_text(
            json.dumps(
                {
                    "directories": {
                        "data": str(data_root),
                        "user": str(user_root),
                        "downloads": str(downloads_root),
                    }
                },
                indent=2,
            ) + "\n",
            encoding="utf-8",
        )
        env = {
            "PATH": str(avr_gxx.parent) + os.pathsep + "/usr/bin:/bin",
            "HOME": str(home_root),
            "TMPDIR": str(tmp_root),
            "PYTHONNOUSERSITE": "1",
            "LANG": "C.UTF-8",
        }
        stage_core(args.core_manifest, data_root)
        libraries = stage_libraries(export_root, user_root)
        compile_probes(args.probe, avr_gxx, export_root, env)
        compile_sketches(
            args.sketch, cli, config_file, avr_gxx, avr_size,
            libraries, export_root, output, env,
        )


if __name__ == "__main__":
    main()
