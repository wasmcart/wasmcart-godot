import os
import sys
from typing import TYPE_CHECKING

from SCons.Util import WhereIs

from methods import get_compiler_version, print_error, print_info
from platform_methods import validate_arch

if TYPE_CHECKING:
    from SCons.Script.SConscript import SConsEnvironment


def get_name():
    return "Wasmcart"


def can_build():
    return WhereIs("emcc") is not None


def get_tools(env: "SConsEnvironment"):
    return ["cc", "c++", "ar", "link", "textfile", "zip"]


def get_opts():
    from SCons.Variables import BoolVariable

    return [
        ("initial_memory", "Initial WASM memory (in MiB)", 256),
        ("stack_size", "WASM stack size (in KiB)", 1024),
    ]


def get_doc_classes():
    return []


def get_doc_path():
    return "doc_classes"


def get_flags():
    return {
        "arch": "wasm32",
        "target": "template_release",
        "builtin_pcre2_with_jit": False,
        "vulkan": False,
        "module_raycast_enabled": False,
        "module_text_server_adv_enabled": False,
        "module_mono_enabled": False,
        "optimize": "size",
        "threads": False,  # No pthreads in standalone WASM
        "disable_exceptions": False,  # -fwasm-exceptions needs this off for longjmp support
    }


def configure(env: "SConsEnvironment"):
    # Validate arch.
    supported_arches = ["wasm32"]
    validate_arch(env["arch"], get_name(), supported_arches)

    try:
        env["initial_memory"] = int(env["initial_memory"])
    except Exception:
        print_error("Initial memory must be a valid integer")
        sys.exit(255)

    ## Copy env variables.
    env["ENV"] = os.environ

    # LTO
    if env["lto"] == "auto":
        env["lto"] = "thin"

    if env["lto"] != "none":
        if env["lto"] == "thin":
            env.Append(CCFLAGS=["-flto=thin"])
            env.Append(LINKFLAGS=["-flto=thin"])
        else:
            env.Append(CCFLAGS=["-flto"])
            env.Append(LINKFLAGS=["-flto"])

    env["CC"] = "emcc"
    env["CXX"] = "em++"
    env["AR"] = "emar"
    env["RANLIB"] = "emranlib"

    # Use TempFileMunge since some AR invocations are too long for cmd.exe.
    env["ARCOM_POSIX"] = env["ARCOM"].replace("$TARGET", "$TARGET.posix").replace("$SOURCES", "$SOURCES.posix")
    env["ARCOM"] = "${TEMPFILE('$ARCOM_POSIX','$ARCOMSTR')}"

    env["OBJPREFIX"] = ""
    env["OBJSUFFIX"] = ".o"
    env["PROGPREFIX"] = ""
    env["PROGSUFFIX"] = ""
    env["LIBPREFIX"] = "lib"
    env["LIBSUFFIX"] = ".a"
    env["LIBPREFIXES"] = ["$LIBPREFIX"]
    env["LIBSUFFIXES"] = ["$LIBSUFFIX"]

    # Get version info for checks below.
    cc_version = get_compiler_version(env)
    cc_semver = (cc_version["major"], cc_version["minor"], cc_version["patch"])

    if cc_semver < (3, 1, 62):
        print_error("The minimum emscripten version to build Godot is 3.1.62, detected: %s.%s.%s" % cc_semver)
        sys.exit(255)

    env.Prepend(CPPPATH=["#platform/wasmcart"])

    # Platform defines — we keep UNIX_ENABLED for OS_Unix base class
    env.Append(CPPDEFINES=["WASMCART_ENABLED", "UNIX_ENABLED", "UNIX_SOCKET_UNAVAILABLE",
                            "MBEDTLS_NO_PLATFORM_ENTROPY", "MBEDTLS_ENTROPY_HARDWARE_ALT",
                            "UNIX_GET_ENTROPY"])

    # Enable GLES3 Compatibility renderer
    if env["opengl3"]:
        env.AppendUnique(CPPDEFINES=["GLES3_ENABLED"])

    # Force long jump mode to 'wasm' with standard (non-legacy) exception instructions
    env.Append(CCFLAGS=["-sSUPPORT_LONGJMP='wasm'", "-sWASM_LEGACY_EXCEPTIONS=0"])
    env.Append(LINKFLAGS=["-sSUPPORT_LONGJMP='wasm'", "-sWASM_LEGACY_EXCEPTIONS=0"])

    # Wasmcart: standalone WASM, no JS glue, no entry point
    env.Append(LINKFLAGS=[
        "-sSTANDALONE_WASM=1",
        "--no-entry",
        "-sALLOW_MEMORY_GROWTH=1",
        "-sINITIAL_MEMORY=%sMB" % env["initial_memory"],
        "-s%s=%sKB" % ("STACK_SIZE", env["stack_size"]),
        "-sERROR_ON_UNDEFINED_SYMBOLS=0",
        "-fwasm-exceptions",
        "-sEXPORTED_FUNCTIONS=_wc_get_info,_wc_init,_wc_render",
    ])

    # Also need wasm-exceptions for compile
    env.Append(CCFLAGS=["-fwasm-exceptions"])

    # WebGL ABI: emscripten provides GLES2/3 headers and resolves GL symbols
    env.Append(CCFLAGS=["-sUSE_WEBGL2=1"])
    env.Append(LINKFLAGS=["-sUSE_WEBGL2=1"])

    # Allow increasing memory buffer size during runtime.
    env.Append(LINKFLAGS=["-sALLOW_MEMORY_GROWTH=1"])
