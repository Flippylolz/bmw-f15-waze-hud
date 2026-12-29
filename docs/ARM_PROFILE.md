# Compare Arm build attributes offline

Use this check to catch a compiler mismatch before attempting integration. It compares a defined subset of build attributes. It cannot certify a CPU, OS, SDK, library, firmware, digital signature, installation or recovery method. Leave ENET disconnected.

## Compare a private reference

From the complete source checkout, use Python 3.9 or later and the five values from the [backup guide](PREFLIGHT.md#compare-the-three-original-zips). Never publish the inputs or the resulting private report.

```sh
python3 -I -B tools/arm_reference.py "$transfer" "$expected" --originals "$core" "$layouts" "$theme"
```

The check repeats the [survey](PREFLIGHT.md#check-restoration-evidence) in memory. It requires the expected application references, the three original ZIPs, at least one linked ELF file and a match for **every** distinct ELF path. No code from the archives is extracted, loaded or executed. Only an aggregate count and profile appear on success. A failure leaves the reference unconfirmed. Verify the archive survey first. An unfamiliar attribute format requires separate review.

To compare a fresh [Arm bench build](ARM.md) against all the same reference files, add `--pair` and point to a local directory containing the two products. Use a trusted build and approved reference inputs.

```sh
make check-freestanding
python3 -I -B tools/arm_reference.py "$transfer" "$expected" --originals "$core" "$layouts" "$theme" --pair build/portable
```

`ARM_PAIR_MATCH` requires both libraries to pass their separate product checks. Every reference image and both products must declare 4 KiB alignment for each load segment and a file-backed SysV hash table. At least one reference image must request an interpreter, and all interpreter requests must use the documented QNX name. The products are passive libraries and require no interpreter of their own. An unsupported layout, ambiguous evidence or incomplete input produces `ARM_REFERENCE_UNCONFIRMED`. The comparison never grants permission to install or restore anything.

## What counts as a match

The [reader](../tools/arm_profile.py) recognizes a narrow subset of [Arm’s ELF specification](https://github.com/ARM-software/abi-aa/blob/main/aaelf32/aaelf32.rst#elf-header) and [Arm build attributes](https://github.com/ARM-software/abi-aa/blob/main/addenda32/addenda32.rst). It checks the following facts.

| Field | Required value |
| --- | --- |
| ELF | Little-endian, 32-bit Arm, version 1, EABI version 5. Verify objects separately from executables or shared objects. |
| File attributes | A single `aeabi` subsection with file scope. Architecture tag 6 is 10 (Armv7). Profile tag 7 is 65 (A). |
| C types | `wchar_t` tag 18 is 4. Enum tag 26 is 2. Both describe 32-bit storage. |
| Floating-point parameters | Base AAPCS. Tag 28 is zero or omitted with defaults in force. A hard-float header flag or incompatible parameter tag fails the check. |

Base AAPCS describes **how arguments cross a function boundary**. Both software floating point and hardware floating point with the base calling convention can match. The check makes no claim about the floating-point instructions or optional CPU extensions a particular target supports. Relocatable objects can have equal header flags while using different parameter conventions. Check each object as well as the final link.

Stripped metadata, overrides, tags outside the supported subset, noncanonical encodings and conflicting evidence all return unconfirmed. A valid toolchain can produce a file outside this narrow format. This tool is a compatibility check for known builds, never an authenticity or executable integrity check.

### Identify the requested runtime loader

The `interpreters` field counts linked images that declare a `PT_INTERP` entry. The `ldqnx2` field counts exact requests for the [documented QNX runtime linker](https://www.qnx.com/developers/docs/6.6.0.update/com.qnx.doc.neutrino.building/topic/config_Shared_libraries.html). The tool compares the name in memory. It never follows it. A shared library or static executable may have no interpreter.

Compare both counts with the provider’s link results and ask the provider to explain any differences. These are observations only. An Arm match can coexist with a different loader. The linker name cannot distinguish a specific QNX release. Check the [Arm distribution](https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_technotes/QNX_for_ARMv7_Cortex_Processors.html), CPU features, runtime library versions and packaging on the matched bench.

## Compare the provider build

The [source kit](BACKGROUND_KIT.md#check-a-provider-toolchain) checks the selected ABI on the real compiled objects and linked tests. In a trusted build directory you can also check individual files.

```sh
python3 -I -B tools/arm_profile.py --objects "$c_object" "$cpp_object"
python3 -I -B tools/arm_profile.py --images "$linked_test"
```

Success exits 0. Unconfirmed exits 2. The object and image tools report the first failed argument by one-based position and omit paths. Position zero means the mode or file list was missing or invalid. Keep profiles and toolchains separate. Never load a Linux test on QNX.

### Check the conservative instruction profile

The kit uses `--d16` for provider builds. This flag goes before `--objects` or `--images`. Leave it off when surveying existing reference software that may contain several instruction profiles.

In addition to the base checks, the filter accepts a declared VFPv3-D16 instruction set or no declared floating-point instruction set (tag 10 = 4 or 0). Tag 44 must be 0 or 1. The filter rejects nonzero declarations for WMMX, SIMD, WMMX parameters, unaligned memory access, half-precision extensions, MP extensions and virtualization. Missing optional attributes use the defaults in [Arm’s addenda](https://github.com/ARM-software/abi-aa/blob/main/addenda32/addenda32.rst). This is a conservative build choice. It does not identify a processor or audit machine instructions. For example, a compiler can enable Thumb hardware divide without emitting tag 44. The provider layout probes also reject the division feature macros when `F15_REQUIRE_D16` or `F15_REQUIRE_QNX` is defined. Keep the same target flags for probes and real sources. The provider still needs to confirm the exact hardware, libraries, toolchain and supported distribution.

The [QNX Armv7 guide](https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_technotes/QNX_for_ARMv7_Cortex_Processors.html) documents a compiler generation, base parameter convention and D16 configuration worth testing. Use the actual provider compiler and verify [driver option forwarding](https://www.qnx.com/developers/docs/6.5.0SP1/neutrino/utilities/q/qcc.html). Compiling `tests/provider_layout.h` after the real adapter headers catches changes such as a four-byte packing rule even when the structure sizes remain unchanged. The assertions use the [Arm procedure call standard](https://github.com/ARM-software/abi-aa/blob/main/aapcs32/aapcs32.rst).

### Reproduce the checks

- `make check-arm` compiles the freestanding interfaces and exercises 24 C99 and C++98 settings. The four Armv7-A base convention probes with 32-bit enums must pass. Wrong architecture, short enums and hard-float arguments must be rejected. Four additional tests compare packing rules in both languages. Ten more compile floating-point and alignment variants. Two match the conservative profile and eight must fail that check while still passing base checks. Twelve Arm and Thumb compiler probes check for hardware divide independently of the object tags.
- `make check-arm-base-link` builds seven static Linux clients in a separate folder. The C++98 [callback test](../tests/provider_abi.cpp) uses the C linker and crosses a 32-bit clock boundary. It checks full tickets, the prior and next pictures, dismissal of a stale callback and return to the previous suspended release.
- `make check-arm-link` retains the seventeen Linux hard-float tests as a separate portability check. `make check-arm-run` runs both sets locally with an existing [ARM Linux Docker builder](VERIFICATION.md#arm-compatibility). No private archives enter the test context.

The base client fixture uses generic Armv7-A, strict alignment and VFPv3-D16. The separate hard-float fixture exercises another calling convention. Neither identifies a physical processor.

### Legacy GNU rehearsal on ARM Linux

A separate run built the released source kit using [GCC and G++ 4.4.2](https://ftp.gnu.org/gnu/gcc/gcc-4.4.2/) targeting `arm-linux-gnueabi`. The source archives were checked against [GNU’s published checksums](https://gcc.gnu.org/pub/gcc/releases/gcc-4.4.2/sha512.sum). The cross build used updated host identification scripts, an ARM Linux sysroot and static linking. With this toolchain already configured, the equivalent check from a freshly extracted kit is

```sh
flags="-march=armv7-a -marm -mfloat-abi=softfp -mfpu=vfpv3-d16"
make arm-link-check CC="arm-linux-gnueabi-gcc $flags" \
    CXX="arm-linux-gnueabi-g++ $flags" AR=arm-linux-gnueabi-ar \
    FP_FLAGS=-fno-fast-math LDFLAGS="-static -Wl,--no-undefined"
```

GNU 4.4.2 rejected `-ffp-contract=off`. The alternative [math option](https://gcc.gnu.org/onlinedocs/gcc-4.4.2/gcc/Optimize-Options.html) was limited to this Linux test. Do not assume it guarantees identical arithmetic on other targets. The two portable turn clients each matched the [reference pixel sequence](BACKGROUND_KIT.md#compare-every-turn-pixel). All seven linked programs ran in an isolated ARM Linux test environment. Standard CI exercises Clang and Zig. The legacy GNU run was separate. None of these compilers or executables ships in the kit. The [vehicle recovery plan](VEHICLE_RECOVERY.md) still requires a provider, verified target compatibility and independent recovery on matching hardware.
