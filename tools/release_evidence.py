#!/usr/bin/env python3
"""Run host CI or collect evidence for an already signed ESP32 release. See docs/lab/release.md."""

import argparse
import csv
import hashlib
import json
import platform
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from datetime import datetime, timezone
from importlib.metadata import PackageNotFoundError, version
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / "build/host-tests"
PARTITIONS = ROOT / "partitions.csv"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def artifact(path):
    require(path.is_file() and path.stat().st_size, f"Missing or empty artifact: {path}")
    return path


def sha256(path):
    return hashlib.sha256(artifact(path).read_bytes()).hexdigest()


def write_json(path, data):
    path.write_text(json.dumps(data, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def run(*command, capture=False, cwd=ROOT):
    result = subprocess.run(command, cwd=cwd, check=True, text=True, stdout=subprocess.PIPE if capture else None)
    if capture:
        return result.stdout.strip()


def revision(directory):
    def git(*args):
        return run("git", *args, cwd=directory, capture=True)

    require(Path(git("rev-parse", "--show-toplevel")).resolve() == directory.resolve(),
            f"Not a Git checkout: {directory}")
    return {"commit": git("rev-parse", "HEAD"), "dirty": bool(git("status", "--porcelain", "-uall"))}


def host_checks(out):
    run("cmake", "-S", "tests", "-B", HOST, f"-DPython3_EXECUTABLE={sys.executable}")
    run("cmake", "--build", HOST, "--parallel")
    registry = json.loads(run("ctest", "--test-dir", HOST, "--show-only=json-v1", capture=True))
    telemetry = {
        test["name"] for test in registry["tests"]
        if Path(test["command"][0]).name == "LevelTests"
        or re.search("telemetry|replay", test["name"], re.IGNORECASE)
    }
    require(telemetry, "No level telemetry regression registered with CTest")
    report = out / "host.xml"
    run("ctest", "--test-dir", HOST, "--no-tests=error", "--output-on-failure", "--output-junit", report)
    cases = ET.parse(artifact(report)).findall(".//testcase")
    passed = {
        case.get("name") for case in cases
        if case.get("status") == "run" and not any(case.find(tag) is not None for tag in ("failure", "error", "skipped"))
    }
    # A green CTest run alone cannot distinguish removed tests from passing ones.
    required = telemetry | {
        "Layers include only what they may depend on",
        "A batch is repeated until its delivery is confirmed",
        "Lost entries are reported before the next ones",
        "Logs are uploaded only while the flag is on",
        "Refused logs do not disturb configuration sync",
    }
    missing = required - passed
    require(not missing, f"Missing or unsuccessful architecture/telemetry checks: {sorted(missing)}")
    return {"cases": len(cases), "required_checks": sorted(required)}


def ota_slots():
    slots = {}
    with artifact(PARTITIONS).open(encoding="utf-8", newline="") as stream:
        for row in csv.reader(stream):
            if not row or row[0].strip().startswith("#"):
                continue
            _, kind, subtype, _, size = (field.strip() for field in row[:5])
            if kind != "app" or not subtype.startswith("ota_"):
                continue
            require(subtype not in slots, f"Duplicate partition: {subtype}")
            multiplier = {"K": 1024, "M": 1024 ** 2}.get(size[-1:].upper(), 1)
            slots[subtype] = int(size[:-1] if multiplier != 1 else size, 0) * multiplier
    require({"ota_0", "ota_1"} <= slots.keys() and min(slots.values()) > 0, "Invalid dual OTA layout")
    return slots


def cmake_cache(build):
    text = artifact(build / "CMakeCache.txt").read_text(encoding="utf-8")
    return dict(re.findall(r"^(\w+):\w+=(.*)$", text, flags=re.MULTILINE))


def compiler_version(build, cache):
    cmake = ".".join(cache[f"CMAKE_CACHE_{part}_VERSION"] for part in ("MAJOR", "MINOR", "PATCH"))
    info = artifact(build / "CMakeFiles" / cmake / "CMakeCXXCompiler.cmake").read_text(encoding="utf-8")
    fields = dict(re.findall(r'set\(CMAKE_CXX_COMPILER_(ID|VERSION) "([^"]+)"\)', info))
    return f"{fields['ID']} {fields['VERSION']}"


def qpcpp_supplement(build, cache, out):
    # FetchContent is outside the IDF component graph. Always ship a separate pin record.
    source = artifact(ROOT / "cmake/QpCpp.cmake").read_text(encoding="utf-8")
    pin = re.search(r"FetchContent_Declare\(\s*qpcpp\s+GIT_REPOSITORY\s+(\S+)\s+"
                    r"GIT_TAG\s+([0-9a-f]{40})\s*\)", source)
    require(pin, "Expected a full qpcpp commit in cmake/QpCpp.cmake")
    repository, commit = pin.groups()
    base = Path(cache.get("FETCHCONTENT_BASE_DIR", build / "_deps"))
    checkout = Path(cache.get("FETCHCONTENT_SOURCE_DIR_QPCPP") or base / "qpcpp-src")
    require(revision(checkout) == {"commit": commit, "dirty": False}, "Wrong or dirty qpcpp checkout")
    write_json(out / "qpcpp.json", {"name": "qpcpp", "repository": repository, "commit": commit,
                                    "source": "cmake/QpCpp.cmake", "scope": "firmware FetchContent"})


def signed_image(args, app, out):
    key = artifact(args.public_key.resolve())
    pem = key.read_bytes().strip()
    require(pem.startswith(b"-----BEGIN PUBLIC KEY-----") and b"PRIVATE KEY" not in pem,
            "Supply only the trusted PEM public key")
    image = artifact(args.signed_app or app).read_bytes()
    slots = ota_slots()
    budget = min(slots.values())
    require(len(image) <= budget, f"Signed image ({len(image)} bytes) exceeds OTA budget ({budget} bytes)")
    built = app.read_bytes()
    if image != built:
        # External espsecure signing adds only the signature and (for v2) sector padding.
        payload = image[:-68] if args.signature_version == "1" else image[:-4096]
        if args.signature_version == "2":
            built += b"\xff" * (-len(built) % 4096)
        require(payload == built, "Signed payload does not match the IDF build")
    signed = out / "cesspool-signed.bin"
    signed.write_bytes(image)
    run(sys.executable, "-m", "espsecure", "verify-signature", "--version", args.signature_version,
        "--keyfile", key, signed)
    return {"sha256": sha256(signed), "bytes": len(image), "signature_version": args.signature_version,
            "public_key_pem_sha256": sha256(key), "slots_bytes": slots, "budget_bytes": budget,
            "remaining_bytes": budget - len(image)}


def release(args, out, tools):
    build = args.build_dir.resolve()
    description = artifact(build / "project_description.json")
    project = json.loads(description.read_text(encoding="utf-8"))
    require(project["project_name"] == "cesspool" and project["target"] == "esp32c3"
            and Path(project["project_path"]).resolve() == ROOT and Path(project["build_dir"]).resolve() == build,
            "Expected this checkout's ESP32-C3 cesspool build")
    config = artifact(Path(project["config_file"]))
    settings = set(config.read_text(encoding="utf-8").splitlines())
    require("CONFIG_CESSPOOL_SIMULATOR=y" not in settings and "CONFIG_PARTITION_TABLE_CUSTOM=y" in settings
            and 'CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"' in settings,
            "Simulator or unexpected partition configuration")
    app = build / project["app_bin"]
    inputs = {"project": description, "app": app, "elf": build / project["app_elf"], "map": build / "cesspool.map",
              "sdkconfig": config, "dependencies.lock": ROOT / "dependencies.lock", "partitions.csv": PARTITIONS}
    hashes = {name: sha256(path) for name, path in inputs.items()}
    firmware = signed_image(args, app, out)
    cache = cmake_cache(build)
    require(cache["CESSPOOL_NODE"] == "master", "Expected a master firmware build")
    tools["firmware_cxx"] = compiler_version(build, cache)
    qpcpp_supplement(build, cache, out)

    sbom = out / "cesspool.spdx"
    size = out / "size.json"
    run("idf.py", "-B", build, "sbom-create", "--spdx-file", sbom)
    run("idf.py", "-B", build, "size", "--format", "json2", "--output-file", size)
    # Both IDF actions may rebuild; don't mix reports from a different build with the signed image.
    require(hashes == {name: sha256(path) for name, path in inputs.items()},
            "Build inputs or outputs changed during collection; rebuild and sign again")
    spdx = artifact(sbom).read_text(encoding="utf-8")
    require("SPDXVersion: SPDX-" in spdx and "PackageName:" in spdx, "Expected an SPDX tag/value SBOM")
    summary = json.loads(artifact(size).read_text(encoding="utf-8"))
    layout = {region["name"]: region["used"] for region in summary["layout"]}
    # Data and code share one RAM on the ESP32-C3; the report calls it DRAM.
    measurements = {"signed_flash_bytes": firmware["bytes"], "ram_bytes": layout["DRAM"]}
    require(all(type(n) is int and n > 0 for n in measurements.values()), "Invalid flash/RAM measurements")
    result = {"project_version": project["project_version"], "target": project["target"],
              "idf_revision": project["git_revision"], "inputs_sha256": hashes, "firmware": firmware,
              "measurements": measurements, "sbom": ["cesspool.spdx", "qpcpp.json"]}
    if args.baseline:
        previous = json.loads(artifact(args.baseline).read_text(encoding="utf-8"))
        require(previous["target"] == project["target"], "Baseline target mismatch")
        result["baseline_sha256"] = sha256(args.baseline)
        result["delta_bytes"] = {k: n - previous["measurements"][k] for k, n in measurements.items()}
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="mode", required=True)
    host = commands.add_parser("host", help="run all host checks including telemetry")
    package = commands.add_parser("release", help="run host checks and collect signed release evidence")
    for command in (host, package):
        command.add_argument("--out", type=Path, required=True, help="new evidence directory")
    package.add_argument("--build-dir", type=Path, default=ROOT / "build")
    package.add_argument("--public-key", type=Path, required=True, help="trusted public PEM for espsecure")
    package.add_argument("--signature-version", choices=("1", "2"), default="2")
    package.add_argument("--signed-app", type=Path, help="external signing result (default: IDF app binary)")
    package.add_argument("--baseline", type=Path, help="previous release manifest.json")
    args = parser.parse_args()

    destination = args.out.resolve()
    require(not destination.exists(), f"Output already exists: {destination}")
    destination.parent.mkdir(parents=True, exist_ok=True)
    source = revision(ROOT)
    with tempfile.TemporaryDirectory(dir=destination.parent) as temporary:
        out = Path(temporary)
        tools = {"python": platform.python_version()}
        for tool in ("git", "cmake", "ctest"):
            tools[tool] = run(tool, "--version", capture=True).splitlines()[0]
        manifest = {"source": source, "tools": tools, "host": host_checks(out)}
        tools["host_cxx"] = compiler_version(HOST, cmake_cache(HOST))
        if args.mode == "release":
            tools["idf.py"] = run("idf.py", "--version", capture=True)
            for name in ("esp-idf-sbom", "esp-idf-size", "esptool"):
                tools[name] = version(name)
            manifest.update(release(args, out, tools))
        manifest["collected_utc"] = datetime.now(timezone.utc).isoformat()
        write_json(out / "manifest.json", manifest)
        checksums = "".join(f"{sha256(path)}  {path.name}\n" for path in sorted(out.iterdir()))
        (out / "SHA256SUMS").write_text(checksums, encoding="utf-8")
        out.rename(destination)
    print(f"Evidence: {destination}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, TypeError, ET.ParseError, PackageNotFoundError,
            subprocess.CalledProcessError) as error:
        sys.exit(f"release_evidence: {error}")
