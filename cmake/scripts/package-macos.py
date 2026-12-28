# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later

"""Complete the macOS release bundle and check the relocated app without the build environment."""
import argparse
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import tempfile


def commands(image):
    output = subprocess.check_output(["otool", "-arch", "arm64", "-l", image], text=True)
    loads, paths = [], []
    for block in output.split("Load command ")[1:]:
        kind = re.search(r"^\s*cmd (LC_\w+)", block, re.M).group(1)
        if kind in {"LC_LOAD_DYLIB", "LC_LOAD_WEAK_DYLIB", "LC_REEXPORT_DYLIB",
                    "LC_LOAD_UPWARD_DYLIB", "LC_LAZY_LOAD_DYLIB", "LC_RPATH"}:
            value = re.search(r"^\s*(?:name|path) (.+) \(offset \d+\)", block, re.M).group(1)
            (paths if kind == "LC_RPATH" else loads).append(value)
    if "LC_UUID" not in output:
        raise ValueError(f"Missing arm64 image in {image}")
    return loads, paths


def images(contents):
    yield contents / "MacOS/sally-qt"
    yield from sorted(contents.rglob("*.so"))
    yield from sorted(contents.rglob("*.dylib"))
    for framework in sorted((contents / "Frameworks").glob("*.framework")):
        yield framework / "Versions/A" / framework.stem


def deployment_target(image):
    output = subprocess.check_output(["otool", "-arch", "arm64", "-l", image], text=True)
    for block in output.split("Load command ")[1:]:
        if re.search(r"^\s*cmd LC_BUILD_VERSION\s*$", block, re.M):
            if not re.search(r"^\s*platform\s+(?:1|macos)\s*$", block, re.M | re.I):
                raise ValueError(f"Expected a macOS image in {image}")
            field = "minos"
        elif re.search(r"^\s*cmd LC_VERSION_MIN_MACOSX\s*$", block, re.M):
            field = "version"
        else:
            continue
        match = re.search(r"^\s*" + field + r"\s+(\d+)(?:\.(\d+))?(?:\.(\d+))?\s*$", block, re.M)
        if match:
            return tuple(map(int, match.groups("0")))
    raise ValueError(f"Missing arm64 deployment target in {image}")


def minimum_system(contents, update=False):
    # The runner's Homebrew libraries can target a newer OS than the Qt kit.
    highest = max(deployment_target(image) for image in images(contents))
    if highest > (15, 0, 0):
        raise ValueError(f"Bundle exceeds the macOS 15.0 release target: {highest}")
    path = contents / "Info.plist"
    info = plistlib.loads(path.read_bytes())
    if "LSMinimumSystemVersionByArchitecture" in info:
        raise ValueError("Unexpected per-architecture system requirements")
    if update:
        info["LSMinimumSystemVersion"] = "15.0"
        path.write_bytes(plistlib.dumps(info, sort_keys=False))
    elif info.get("LSMinimumSystemVersion") != "15.0":
        raise ValueError("Expected a minimum system version of macOS 15.0")
    print("Verified arm64 deployment targets for macOS 15.0.")


def add_framework(qt, destination, name):
    # Only the runtime binary and resources belong in the versioned framework.
    source = qt / "lib" / (name + ".framework") / "Versions/A"
    target = destination / (name + ".framework")
    version = target / "Versions/A"
    version.mkdir(parents=True)
    subprocess.run(["ditto", "--arch", "arm64", source / name, version / name], check=True)
    shutil.copytree(source / "Resources", version / "Resources", symlinks=True)
    (target / "Versions/Current").symlink_to("A")
    for item in (name, "Resources"):
        (target / item).symlink_to("Versions/Current/" + item)
    return version / name


def complete(contents, qt, brotli):
    frameworks = contents / "Frameworks"
    frameworks.mkdir(exist_ok=True)
    queue = list(images(contents))
    # macdeployqt can leave @rpath dependencies unbundled and mistake QtSvg
    # for a file inside QtCore. Follow dependencies of the added images too.
    for image in queue:
        loads, paths = commands(image)
        edits = []
        for path in paths:
            if path.startswith("/"):
                edits.extend(["-delete_rpath", path])
        if image == contents / "MacOS/sally-qt" and not any(
                p in paths for p in ("@loader_path/../Frameworks", "@executable_path/../Frameworks")):
            edits.extend(["-add_rpath", "@executable_path/../Frameworks"])
        for load in loads:
            name = Path(load).name.removesuffix(".framework")
            if ".framework/" in load and re.fullmatch(r"Qt[A-Z]\w*", name):
                if not (frameworks / (name + ".framework")).exists():
                    queue.append(add_framework(qt, frameworks, name))
                canonical = f"@rpath/{name}.framework/Versions/A/{name}"
            elif name == "libbrotlicommon.1.dylib":
                if not (frameworks / name).exists():
                    shutil.copy2(brotli / "lib" / name, frameworks / name)
                    queue.append(frameworks / name)
                canonical = f"@rpath/{name}"
            else:
                continue
            if load != canonical:
                edits.extend(["-change", load, canonical])
        if edits:
            image.chmod(image.stat().st_mode | 0o200)
            subprocess.run(["install_name_tool", *edits, image], check=True)
            if image.is_relative_to(contents / "Resources/plugins"):
                subprocess.run(["codesign", "--force", "--sign", "-", image], check=True)
    minimum_system(contents, update=True)
    for framework in sorted(frameworks.glob("*.framework")):
        subprocess.run(["codesign", "--force", "--sign", "-", framework], check=True)
    subprocess.run(["codesign", "--force", "--deep", "--sign", "-", contents.parent], check=True)


def expand(value, image, contents):
    key, _, suffix = value.partition("/")
    roots = {"@loader_path": image.parent, "@executable_path": contents / "MacOS"}
    if key not in roots:
        raise ValueError(f"External path in {image}: {value}")
    result = (roots[key] / suffix).resolve()
    if not result.is_relative_to(contents):
        raise ValueError(f"Path outside the bundle in {image}: {value}")
    return result


def verify(contents):
    for platform in ("libqcocoa.dylib", "libqoffscreen.dylib"):
        if not (contents / "PlugIns/platforms" / platform).is_file():
            raise ValueError(f"Missing Qt platform plugin: {platform}")
    main = contents / "MacOS/sally-qt"
    inherited = [expand(p, main, contents) for p in commands(main)[1]]
    for image in images(contents):
        if image.is_relative_to(contents / "Resources/plugins"):
            subprocess.run(["codesign", "--verify", "--strict", image], check=True)
        loads, paths = commands(image)
        search = [expand(p, image, contents) for p in paths] + inherited
        for load in loads:
            if load.startswith(("/System/Library/", "/usr/lib/")):
                continue
            if load.startswith("@rpath/"):
                options = [(p / load[len("@rpath/"):]).resolve() for p in search]
            else:
                options = [expand(load, image, contents)]
            if not any(p.is_relative_to(contents) and p.is_file() for p in options):
                raise ValueError(f"Missing dependency of {image}: {load}")


def launch(contents):
    with tempfile.TemporaryDirectory() as home, tempfile.TemporaryFile() as log:
        env = dict(HOME=home, TMPDIR=home, PATH="/usr/bin:/bin", QT_QPA_PLATFORM="offscreen",
                   DYLD_PRINT_LIBRARIES="1")
        with subprocess.Popen([contents / "MacOS/sally-qt", "--qt-settings", "none", "--qt-panel-path", home],
                              cwd=home, env=env, stdout=log, stderr=subprocess.STDOUT) as app:
            try:
                app.wait(timeout=6)
            except subprocess.TimeoutExpired:
                app.terminate()
                try:
                    app.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    app.kill()
                    app.wait()
            else:
                log.seek(0)
                raise RuntimeError(f"Sally exited during startup ({app.returncode})\n"
                                   + log.read().decode(errors="replace")[-3000:])
        log.seek(0)
        trace = log.read().decode(errors="replace")
        for component in ("QtCore", "QtGui", "QtWidgets", "QtSvg", "QtPrintSupport"):
            if f"Sally.app/Contents/Frameworks/{component}.framework/" not in trace:
                raise RuntimeError(f"App did not load bundled {component}\n{trace[-1500:]}")
        print("Launched the extracted Sally.app with bundled Qt frameworks.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("--qt", type=Path)
    parser.add_argument("--brotli", type=Path)
    parser.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    root = args.app.resolve(strict=True) / "Contents"
    if not args.verify:
        if not args.qt or not args.brotli:
            parser.error("Supply both --qt and --brotli to complete the bundle.")
        complete(root, args.qt, args.brotli)
    verify(root)
    if args.verify:
        minimum_system(root)
        launch(root)
