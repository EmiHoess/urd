import argparse
import csv
import io
import math
import os
from pathlib import Path
from shutil import which
from statistics import median
import subprocess
import sys
import tempfile


def link_edg_runtime(source, directory, environment):
    runtime = directory / "edg/lib/edg-init.lib"
    obj = directory / "memzero.obj"
    augmented = directory / "augmented.lib"
    env = dict(os.environ, **environment)
    compiler = which("cl.exe", path=env["PATH"])
    librarian = which("lib.exe", path=env["PATH"])
    if not compiler or not librarian or not source.is_file():
        return False
    compile_args = [compiler, "/nologo", "/TP", "/c", "/MD", "/O2", "/Gy",
                    "/DABI_COMPATIBILITY_VERSION=99999", "/DCHECKING=0",
                    "/D__EDG_RUNTIME_USES_NAMESPACES=1", "/DEXCEPTION_HANDLING=0",
                    "/D__EDG_DELTA_TYPE=int", "/Fo" + str(obj), source.resolve()]
    if subprocess.run(compile_args, env=env, cwd=directory).returncode:
        return False
    if subprocess.run([librarian, "/nologo", "/out:" + str(augmented), runtime, obj], env=env).returncode:
        return False
    augmented.replace(runtime)
    return True


def build(args, directory):
    sys.path.insert(0, str(args.profiles.resolve()))
    import run as profiles

    compiler, family, prefix, environment = profiles.toolchain(args.tool, directory)
    if args.edg_runtime_source and not link_edg_runtime(args.edg_runtime_source, directory, environment):
        return None
    flag = "/I" if family == "cl" else "-I"
    prefix.append(flag + str(args.include.resolve()))
    if family == "cl":
        prefix += ["/Zc:preprocessor", "/bigobj"]
    executable = directory / ("native_ranges.exe" if profiles.WINDOWS else "native_ranges")
    source = Path(__file__).with_name("native_ranges.cpp").resolve()
    spec = dict(compiler=compiler, family=family, prefix=prefix, environment=environment,
                source=str(source), executable=str(executable), cwd=str(directory),
                host=profiles.HOST, standard=args.standard)
    request = directory / "input.mare"
    request.write_text("pub let input = " + profiles.mare(spec) + "\n", encoding="utf-8")
    bau = profiles.BAU / "bin" / ("bau.exe" if profiles.WINDOWS else "bau-linux")
    command = [bau, "execute", profiles.ROOT / "project.mare", "--action", "build",
               "--runtime", "scripting-v1", "--input-file", request, "--command-policy",
               profiles.ROOT / "policy.mare", "--report", directory / "report.mare"]
    if profiles.WINDOWS:
        command += ["--runtime-limits", profiles.ROOT / "limits.mare"]
    with tempfile.TemporaryDirectory() as journal:
        command += ["--journal", Path(journal) / "build.marej"]
        result = subprocess.run(command, cwd=directory)
    return (executable, dict(os.environ, **environment)) if result.returncode == 0 else None


def collect(executable, environment, trials):
    identity = subprocess.run([executable, "--identity"], capture_output=True, text=True, env=environment)
    if identity.returncode:
        return None
    groups = {}
    expected = {}
    for trial in range(trials):
        order = "reverse" if trial % 2 else "forward"
        result = subprocess.run([executable, order], stdout=subprocess.PIPE, text=True, env=environment)
        if result.returncode:
            return None
        records = list(csv.DictReader(io.StringIO(result.stdout)))
        seen = set()
        for row in records:
            key = row["layout"], row["path"], row["kernel"]
            position = (*key, int(row["pass"]))
            if position in seen or not 1 <= position[-1] <= 7:
                return None
            seen.add(position)
            updates = int(row["updates"])
            measurement = float(row["ns_per_update"])
            if (int(row["checksum"]) != 8 * updates or expected.setdefault(key[:2], updates) != updates
                    or not math.isfinite(measurement) or measurement <= 0):
                return None
            row.update(compiler=identity.stdout.strip(), trial=trial + 1, order=order)
            groups.setdefault(key, []).append(row)
        if len(seen) != 65 * 7:
            return None
    if len(groups) != 65 or any(len(rows) != trials * 7 for rows in groups.values()):
        return None
    return groups


def report(groups, path):
    medians = {}
    for key, rows in groups.items():
        samples = {}
        for row in rows:
            samples.setdefault(row["trial"], []).append(float(row["ns_per_update"]))
        medians[key] = {trial: median(times) for trial, times in samples.items()}
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", newline="", dir=path.parent,
                                     delete=False) as stream:
        fields = [*next(iter(groups.values()))[0], "trial_median_ns", "median_ns", "hand_over_kernel"]
        writer = csv.DictWriter(stream, fieldnames=fields)
        writer.writeheader()
        for (layout, name, kernel), rows in groups.items():
            times = medians[layout, name, kernel]
            baseline = medians[layout, name, "hand"]
            speedup = median(baseline[t] / times[t] for t in times)
            for row in rows:
                writer.writerow(dict(row, trial_median_ns=times[row["trial"]],
                                     median_ns=median(times.values()), hand_over_kernel=speedup))
    Path(stream.name).replace(path)


def main():
    parser = argparse.ArgumentParser()
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--executable", type=Path)
    source.add_argument("--tool", choices=["clang-p2996", "msvc44", "edg", "gcc16"])
    parser.add_argument("--profiles", type=Path,
                        default=Path(__file__).resolve().parents[2] / "layout-bench")
    parser.add_argument("--include", type=Path)
    parser.add_argument("--edg-runtime-source", type=Path)
    parser.add_argument("--standard", choices=["23", "26"], default="23")
    parser.add_argument("--trials", type=int, default=4)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    if args.edg_runtime_source and (os.name != "nt" or args.tool != "edg"):
        parser.error("--edg-runtime-source selects the Windows EDG vendor memzero.c")
    if args.trials < 1 or (args.tool and not args.include):
        parser.error("supply a positive trial count and an installed include directory for --tool")
    with tempfile.TemporaryDirectory() as work:
        binary = (args.executable.resolve(), None) if args.executable else build(args, Path(work))
        groups = collect(*binary, args.trials) if binary else None
        if not groups:
            print("Benchmark execution or validation failed", file=sys.stderr)
            return 1
        report(groups, args.output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
