#!/usr/bin/env python3
"""Produce AVR GCC .su frame reports and VCG call graphs from Bazel inputs."""

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

SOURCE_SUFFIXES = {".c", ".cc", ".cpp"}
CALL_RETURN_ADDRESS_BYTES = 3
STACK_PATTERN = re.compile(
    r"(?P<size>\d+)\s+bytes\s+\((?P<kind>static|dynamic)(?:,\s*(?P<qualifier>[^)]+))?\)"
)
NODE_PATTERN = re.compile(r"\bnode:\s*\{(.*?)\}", re.DOTALL)
EDGE_PATTERN = re.compile(r"\bedge:\s*\{(.*?)\}", re.DOTALL)


def parse_args():
    parser = argparse.ArgumentParser()
    parser.add_argument("--export-root", required=True)
    parser.add_argument("--core-manifest", required=True)
    parser.add_argument("--avr-gcc", required=True)
    parser.add_argument("--avr-gxx", required=True)
    parser.add_argument("--output", required=True)
    parser.add_argument("--sketch", action="append", default=[])
    return parser.parse_args()


def run(command, env, cwd):
    command = [str(item) for item in command]
    print("+ " + " ".join(command), file=sys.stderr, flush=True)
    try:
        result = subprocess.run(
            command,
            check=True,
            cwd=cwd,
            env=env,
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
        )
    except subprocess.CalledProcessError as error:
        if error.stdout:
            print(error.stdout, file=sys.stderr, flush=True)
        raise
    if result.stdout:
        print(result.stdout, file=sys.stderr, flush=True)


def core_relative_path(record):
    short_path = record["short_path"].replace("\\", "/")
    workspace = record.get("workspace", "")
    if not workspace:
        return Path(short_path)
    prefix = "../" + workspace + "/"
    if not short_path.startswith(prefix):
        raise ValueError("Unexpected Arduino core short_path: " + short_path)
    return Path(short_path[len(prefix):])


def stage_core(manifest, data_root):
    core_root = data_root / "packages/arduino/hardware/avr/1.8.8"
    for record in json.loads(Path(manifest).read_text(encoding="utf-8")):
        source = Path(record["path"])
        destination = core_root / core_relative_path(record)
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, destination)
    for name in (
        "platform.txt", "boards.txt", "cores/arduino/Arduino.h",
        "variants/mega/pins_arduino.h",
    ):
        if not (core_root / name).is_file():
            raise FileNotFoundError("Pinned ArduinoCore-avr is missing " + name)
    return core_root


def collect_sources(export_root, core_root, sketches):
    roots = [
        export_root / "PigweedAVR/src",
        export_root / "Nanopb/src",
        core_root / "cores/arduino",
        core_root / "variants/mega",
        core_root / "libraries",
    ]
    sources = {}
    for root in roots:
        if not root.is_dir():
            continue
        for path in root.rglob("*"):
            if path.is_file() and path.suffix.lower() in SOURCE_SUFFIXES:
                resolved = path.resolve()
                try:
                    display = path.relative_to(export_root).as_posix()
                except ValueError:
                    display = path.relative_to(core_root).as_posix()
                sources[str(resolved)] = {
                    "path": resolved,
                    "display": display,
                    "kind": "c" if path.suffix.lower() == ".c" else "c++",
                }
    for sketch in sketches:
        path = Path(sketch).resolve()
        if not path.is_file():
            raise FileNotFoundError("Missing sketch input " + str(path))
        sources[str(path)] = {
            "path": path,
            "display": "sketches/" + path.name,
            "kind": "sketch",
        }
    return sorted(sources.values(), key=lambda item: item["display"])


def include_dirs(export_root, core_root):
    candidates = [
        export_root / "PigweedAVR/gcc15/include",
        export_root / "PigweedAVR/src",
        export_root / "Nanopb/src",
        core_root / "cores/arduino",
        core_root / "variants/mega",
    ]
    libraries = core_root / "libraries"
    if libraries.is_dir():
        candidates.extend(sorted(path for path in libraries.rglob("src") if path.is_dir()))
    return [path for path in candidates if path.is_dir()]


def unescape(value):
    return value.replace("\\n", "\n").replace("\\t", "\t").replace('\\"', '"').replace("\\\\", "\\")


def attr(block, name):
    match = re.search(r'\b' + re.escape(name) + r'\s*:\s*"((?:\\.|[^"])*)"', block)
    return unescape(match.group(1)) if match else ""


def parse_vcg(path):
    nodes = {}
    edges = []
    text = path.read_text(encoding="utf-8", errors="replace")
    for block in NODE_PATTERN.findall(text):
        key = attr(block, "title")
        label = attr(block, "label")
        if not key:
            continue
        lines = label.splitlines()
        usage = STACK_PATTERN.search(label)
        frame = int(usage.group("size")) if usage else None
        kind = usage.group("kind") if usage else "unknown"
        qualifier = usage.group("qualifier") if usage else ""
        record = {
            "key": key,
            "function": lines[0] if lines else key,
            "frame_bytes": frame,
            "kind": kind,
            "qualifier": qualifier or "",
        }
        current = nodes.get(key)
        if current is None or (frame is not None and (current["frame_bytes"] is None or frame > current["frame_bytes"])):
            nodes[key] = record
    for block in EDGE_PATTERN.findall(text):
        source = attr(block, "sourcename")
        target = attr(block, "targetname")
        if source and target:
            edges.append((source, target))
    return nodes, edges


def parse_su(path):
    records = []
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        fields = line.rsplit("\t", 2)
        if len(fields) != 3:
            continue
        location, size, kind = fields
        match = re.match(r"^(.*?):(\d+):(\d+):(.+)$", location)
        if match:
            records.append({
                "location": location,
                "function": match.group(4),
                "frame_bytes": int(size),
                "kind": kind,
            })
    return records


def analyze(nodes, edges):
    # GCC emits a call graph per translation unit. The same cross-TU edge may
    # therefore appear more than once; normalize before every graph operation.
    unique_edges = sorted(set(edges))
    adjacency = {key: set() for key in nodes}
    unresolved = set()
    for source, target in unique_edges:
        if source not in nodes:
            unresolved.add((source, target, "missing caller node"))
        elif target not in nodes or nodes[target]["frame_bytes"] is None:
            reason = "indirect call" if "__indirect_call" in target else "external or unmeasured callee"
            unresolved.add((source, target, reason))
        else:
            adjacency[source].add(target)

    # Topologically order the measured call graph before calculating paths.
    # The previous recursive DFS memoized results that depended on the active
    # recursion stack; on cyclic graphs this could cache a truncated path and
    # later reuse it as if it were complete. Refuse to publish a numeric path
    # when a cycle exists instead of presenting an understated value.
    indegree = {key: 0 for key in nodes}
    for source, targets in adjacency.items():
        for target in targets:
            indegree[target] += 1
    ready = sorted(key for key, degree in indegree.items() if degree == 0)
    topological = []
    while ready:
        key = ready.pop(0)
        topological.append(key)
        for child in sorted(adjacency[key]):
            indegree[child] -= 1
            if indegree[child] == 0:
                ready.append(child)
                ready.sort()

    cycle_dependent = sorted(key for key, degree in indegree.items() if degree > 0)
    if cycle_dependent:
        maximum = None
        maximum_path = []
    else:
        best_from = {}
        for key in reversed(topological):
            frame = nodes[key]["frame_bytes"] or 0
            best_bytes = frame
            best_path = [key]
            for child in sorted(adjacency[key]):
                child_bytes, child_path = best_from[child]
                candidate = frame + CALL_RETURN_ADDRESS_BYTES + child_bytes
                if candidate > best_bytes:
                    best_bytes = candidate
                    best_path = [key] + child_path
            best_from[key] = (best_bytes, best_path)
        maximum, maximum_path = max(
            (best_from[key] for key in nodes),
            key=lambda item: item[0],
            default=(0, []),
        )

    dynamic = [
        {"function": node["function"], "key": key, "qualifier": node["qualifier"]}
        for key, node in nodes.items() if node["kind"] == "dynamic"
    ]
    missing = [
        {"function": node["function"], "key": key}
        for key, node in nodes.items() if node["frame_bytes"] is None
    ]
    unresolved_records = [
        {"source": source, "target": target, "reason": reason}
        for source, target, reason in sorted(unresolved)
    ]
    return {
        "maximum_known_path_bytes": maximum,
        "maximum_known_path": [
            {
                "function": nodes[key]["function"],
                "frame_bytes": nodes[key]["frame_bytes"],
                "call_return_address_bytes_from_parent": 0 if index == 0 else CALL_RETURN_ADDRESS_BYTES,
            }
            for index, key in enumerate(maximum_path)
        ],
        "call_return_address_bytes": CALL_RETURN_ADDRESS_BYTES,
        "unresolved_calls": unresolved_records,
        "recursive_or_cyclic_nodes": cycle_dependent,
        "dynamic_stack_functions": dynamic,
        "functions_without_stack_metadata": missing,
        "complete_call_graph_upper_bound": not unresolved and not cycle_dependent and not dynamic and not missing,
        "function_count": len(nodes),
        "edge_count": len(unique_edges),
    }

def main():
    args = parse_args()
    export_root = Path(args.export_root).resolve()
    avr_gcc = Path(args.avr_gcc).resolve()
    avr_gxx = Path(args.avr_gxx).resolve()
    output = Path(args.output)
    output.mkdir(parents=True, exist_ok=True)
    for tool in (avr_gcc, avr_gxx):
        if not tool.is_file() or not os.access(tool, os.X_OK):
            raise FileNotFoundError("Pinned AVR compiler unavailable: " + str(tool))

    with tempfile.TemporaryDirectory(prefix="avr-stack-usage-") as temporary:
        work = Path(temporary)
        core = stage_core(args.core_manifest, work / "data")
        includes = include_dirs(export_root, core)
        sources = collect_sources(export_root, core, args.sketch)
        if not sources:
            raise RuntimeError("No AVR C/C++ translation units found in declared Bazel inputs.")

        graphs = output / "callgraph"
        stack_dir = output / "stack-usage"
        graphs.mkdir(parents=True, exist_ok=True)
        stack_dir.mkdir(parents=True, exist_ok=True)
        all_nodes = {}
        all_edges = []
        stack_records = []
        translation_units = []

        flags = [
            "-mmcu=atmega2560",
            "-DF_CPU=16000000UL",
            "-Os",
            "-ffunction-sections",
            "-fdata-sections",
            "-Wno-conversion",
            "-fno-lto",
            "-fno-inline",
            "-fcallgraph-info=su",
            "-fstack-usage",
            "-DPW_RPC_USE_GLOBAL_MUTEX=0",
            "-DPW_RPC_DYNAMIC_ALLOCATION=0",
            "-DPW_RPC_ENCODING_BUFFER_SIZE_BYTES=256",
            "-DPW_TRANSFER_COOPERATIVE=1",
            "-DPW_TRANSFER_COOPERATIVE_QUEUE_CAPACITY=2",
            "-DPW_TRANSFER_COOPERATIVE_CHUNK_BUFFER_SIZE=32",
        ]
        for include in includes:
            flags.extend(["-I", str(include)])

        for index, source in enumerate(sources):
            digest = hashlib.sha256(source["display"].encode("utf-8")).hexdigest()[:16]
            obj_dir = work / digest
            obj_dir.mkdir()
            obj = obj_dir / (digest + ".o")
            compiler = avr_gcc if source["kind"] == "c" else avr_gxx
            command_flags = list(flags)
            if source["kind"] == "c":
                command_flags.extend(["-std=gnu11"])
            else:
                command_flags.extend([
                    "-std=gnu++20",
                    "-fno-exceptions",
                    "-fno-rtti",
                    "-fno-threadsafe-statics",
                    "-fno-use-cxa-atexit",
                ])
                if source["kind"] == "sketch":
                    command_flags.extend(["-x", "c++", "-include", "Arduino.h"])
            env = {
                "PATH": str(Path(compiler).parent) + os.pathsep + "/usr/bin:/bin",
                "HOME": str(work),
                "TMPDIR": str(work),
                "LC_ALL": "C",
            }
            run([compiler, *command_flags, "-c", source["path"], "-o", obj], env, work)

            ci_file = obj.with_suffix(".ci")
            su_file = obj.with_suffix(".su")
            if not ci_file.is_file() or not su_file.is_file():
                raise FileNotFoundError("AVR GCC failed to emit .ci/.su metadata for " + source["display"])
            ci_dest = graphs / (digest + ".ci")
            su_dest = stack_dir / (digest + ".su")
            shutil.copyfile(ci_file, ci_dest)
            shutil.copyfile(su_file, su_dest)

            nodes, edges = parse_vcg(ci_file)
            for key, node in nodes.items():
                current = all_nodes.get(key)
                if current is None or (node["frame_bytes"] is not None and (current["frame_bytes"] is None or node["frame_bytes"] > current["frame_bytes"])):
                    all_nodes[key] = node
            all_edges.extend(edges)
            records = parse_su(su_file)
            stack_records.extend(records)
            translation_units.append({
                "source": source["display"],
                "language": source["kind"],
                "callgraph": "callgraph/" + ci_dest.name,
                "stack_usage": "stack-usage/" + su_dest.name,
                "function_records": len(records),
            })
            print("[%d/%d] %s" % (index + 1, len(sources), source["display"]), file=sys.stderr, flush=True)

        analysis = analyze(all_nodes, all_edges)
        report = {
            "mcu": "ATmega2560",
            "compiler": "Bazel-pinned AVR GCC 15.2.0",
            "optimization": "-Os",
            "lto": False,
            "inlining": False,
            "stack_flags": ["-fstack-usage", "-fcallgraph-info=su"],
            "translation_unit_count": len(translation_units),
            "stack_record_count": len(stack_records),
            "analysis": analysis,
            "translation_units": translation_units,
            "stack_records": stack_records,
            "limitations": [
                "This is a separate -Os, non-LTO, no-inlining analysis build, not the final linked ELF.",
                "Indirect and unresolved external calls, recursion, and dynamic stack frames prevent a complete upper bound when present.",
                "Interrupt entry and interrupt nesting are not included.",
                "Three-byte return-address overhead is included for each known nested AVR call edge.",
                "The maximum known path is not a proven whole-firmware bound when unresolved edges or dynamic frames remain.",
            ],
        }
        (output / "stack_usage.json").write_text(
            json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8"
        )

        lines = [
            "# AVR static stack-usage report",
            "",
            "- MCU: ATmega2560",
            "- Compiler: Bazel-pinned AVR GCC 15.2.0",
            "- Flags: -Os -fno-lto -fno-inline -fcallgraph-info=su -fstack-usage",
            "- Translation units: %d" % len(translation_units),
            "- Function .su records: %d" % len(stack_records),
            "- Call-graph functions: %d" % analysis["function_count"],
            "- Call edges: %d" % analysis["edge_count"],
            "- Maximum known call path: %s" % (
                "unavailable (recursive/cyclic graph)"
                if analysis["maximum_known_path_bytes"] is None
                else "%d bytes" % analysis["maximum_known_path_bytes"]
            ),
            "- Complete call-graph upper bound: %s" % ("yes" if analysis["complete_call_graph_upper_bound"] else "no"),
            "",
            "## Maximum known path",
            "",
            "| Function | Frame bytes | Parent return address |",
            "|---|---:|---:|",
        ]
        for item in analysis["maximum_known_path"]:
            lines.append("| %s | %s | %s |" % (
                item["function"],
                item["frame_bytes"],
                item["call_return_address_bytes_from_parent"],
            ))
        lines.extend([
            "",
            "## Incompleteness indicators",
            "",
            "- Unresolved calls: %d" % len(analysis["unresolved_calls"]),
            "- Recursive/cyclic nodes: %d" % len(analysis["recursive_or_cyclic_nodes"]),
            "- Dynamic stack functions: %d" % len(analysis["dynamic_stack_functions"]),
            "- Functions without stack metadata: %d" % len(analysis["functions_without_stack_metadata"]),
            "",
            "The known path is not a proven whole-firmware upper bound when any incompleteness indicator is non-zero. ISR entry/nesting and external library call chains need separate accounting.",
            "",
            "Raw GCC .ci call graphs are in callgraph/ and .su frame reports are in stack-usage/. Full data is in stack_usage.json.",
        ])
        (output / "stack_usage.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
        print(
            "AVR stack analysis: %d translation units, %s maximum known path, complete=%s"
            % (
                len(translation_units),
                "unavailable" if analysis["maximum_known_path_bytes"] is None else str(analysis["maximum_known_path_bytes"]) + " bytes",
                analysis["complete_call_graph_upper_bound"],
            ),
            file=sys.stderr,
            flush=True,
        )


if __name__ == "__main__":
    main()
