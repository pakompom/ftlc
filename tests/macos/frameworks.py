import shutil
import subprocess

from separate_support import Program


test_sdk_integers = Program("member.cpp", "main.cpp")


def test_block_calls(compiler, work):
    # Exchange escaping Blocks in both directions. The native host invokes
    # and releases the C++ captures on a foreign thread.
    subprocess.run(["clang", "-fblocks", "-dynamiclib", "native.c", "-o", "libprovide.dylib"], cwd=work, check=True)
    sources = ["main.cpp", "call.cpp", "dispatch.c"]
    for mode in ([], ["--separate"]):
        inputs = ["-fblocks", "-O3", *sources]
        if mode:
            # Saved objects must retain the libSystem dependency on their own.
            subprocess.run([compiler, *mode, "-c", *inputs], cwd=work, check=True)
            inputs = ["main.o", "call.o", "dispatch.o"]
        subprocess.run([compiler, *mode, *inputs, "-L.", "-lprovide", "-o", "app"], cwd=work, check=True)
        subprocess.run(["./app"], cwd=work, check=True)


def test_coretext(compiler, work):
    # Exercise a data import (kCTFontURLAttribute) and pass a URL from
    # CoreText to CoreFoundation without touching a window or the font file.
    shutil.copyfile(work / "font.c", work / "font.cpp")
    for source in ("font.c", "font.cpp"):
        subprocess.run([compiler, "--separate", "-w", "-O2", source, "-framework", "CoreText",
                        "-framework", "CoreFoundation", "-o", "font"], cwd=work, check=True)
        subprocess.run(["./font"], cwd=work, check=True)

    result = subprocess.run([compiler, "--separate", "-w", "-c", "block.cpp"],
                            cwd=work, text=True, capture_output=True)
    assert result.returncode and "Darwin block" in result.stderr, result.stderr


def test_dylib_allocations(compiler, work):
    # A private malloc zone lets us verify that free released the storage
    # without examining a dangling pointer or relying on address reuse.
    sdk = subprocess.check_output(["xcrun", "--show-sdk-path"], text=True).strip()
    subprocess.run(["clang", "-dynamiclib", "zone.c", "-o", work / "libzone.dylib"], cwd=work, check=True)
    subprocess.run([compiler, "--separate", "-O3", "-I" + sdk + "/usr/include/libxml2", "heaps.c",
                    "-L.", "-lzone", "-lxml2", "-o", "heaps"], cwd=work, check=True)
    subprocess.run(["./heaps"], cwd=work, check=True)


def test_framework(compiler, work):
    def run(*cmd):
        subprocess.run(cmd, cwd=work, check=True)

    # The SDK's OpenGL stub re-exports libGL. Taking the address exercises
    # that path without requiring an active graphics context or a window.
    root = work / "Frameworks" / "Point.framework"
    (root / "Headers").mkdir(parents=True)
    (root / "Headers" / "Point.h").write_text('extern "C" int point(int);\n')
    (work / "point.c").write_text("int point(int value) { return value*6; }\n")
    run("clang", "-dynamiclib", "point.c", "-Wl,-install_name,@rpath/Point.framework/Point",
        "-o", root / "Point")
    for mode in (["-FFrameworks", "-framework", "Point"],
                 ["--separate", "-iframework", "Frameworks", root / "Point"]):
        run(compiler, *mode, "-w", "app.cpp",
            "-Wl,-framework,OpenGL", "-lz", "-Wl,-rpath,@loader_path/Frameworks", "-o", "app")
        run("./app")
