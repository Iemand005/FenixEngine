#!/usr/bin/env python3
"""Usage: package.py <build dir> <output dir>. Writes <output dir>/FenixEngine."""
import shlex, shutil, subprocess, sys
from pathlib import Path

engine = Path(__file__).resolve().parents[2]
build = Path(sys.argv[1]).resolve()
out = Path(sys.argv[2]).resolve() / "FenixEngine"
HEADERS = {".h", ".hpp", ".inl"}

def copy(src, dst):
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)

def copy_headers(root, dst):
    for f in root.rglob("*"):
        if f.suffix in HEADERS and f.is_file():
            copy(f, dst / f.relative_to(root))

def include_dir(value):
    """Map an include directory to its path inside the package."""
    p = (build / value).resolve()
    if p.is_relative_to(build):
        rel = Path("gen") / p.relative_to(build)
        copy_headers(p, out / rel)
    else:
        rel = p.relative_to(engine)  # fails loudly if it is outside the engine
    return f"FenixEngine/{rel}"

def library(value):
    p = (build / value).resolve()
    dst = out / "lib" / p.name
    if dst.exists() and dst.read_bytes() != p.read_bytes():
        sys.exit(f"two different files are called {p.name}")
    copy(p, dst)
    return f"FenixEngine/lib/{p.name}"

def rewrite(args):
    result, it = [], iter(args)
    for a in it:
        if a in ("-o", "-MF", "-MT", "-MQ", "-c"):
            next(it)
        elif a in ("-MD", "-MMD") or a.endswith(".o"):
            pass
        elif a in ("-I", "-isystem"):
            result += [a, include_dir(next(it))]
        elif a.startswith("-I"):
            result.append("-I" + include_dir(a[2:]))
        elif a.startswith("--js-library="):
            result.append("--js-library=" + library(a.split("=", 1)[1]))
        elif a.endswith(".a"):
            result.append(library(a))
        else:
            result.append(a)
    return result

shutil.rmtree(out, ignore_errors=True)
commands = subprocess.check_output(
    ["ninja", "-C", str(build), "-t", "commands", "probe"], text=True).splitlines()

def command(marker):
    line = next(l for l in reversed(commands) if marker in l)
    args = shlex.split(line)
    start = next(i for i, a in enumerate(args) if Path(a).name in ("em++", "emcc"))
    end = args.index("&&", start) if "&&" in args[start:] else len(args)
    return args[start + 1:end]

for name, marker in (("compile.rsp", "probe.cpp.o -c"), ("link.rsp", "-o probe.html")):
    flags = rewrite(command(marker))
    out.mkdir(parents=True, exist_ok=True)
    (out / name).write_text(shlex.join(flags) + "\n")

for top in ("src", "include", "external/SDL/include", "external/glm/glm", "external/imgui",
            "external/JoltPhysics/Jolt", "external/miniaudio", "external/cgltf"):
    copy_headers(engine / top, out / top)
