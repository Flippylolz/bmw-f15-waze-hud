# Compare Arm build attributes offline

Use this check to catch a compiler mismatch before attempting integration. It compares a defined subset of build attributes. It cannot certify a CPU, OS, SDK, library, firmware, digital signature, installation or recovery method. Leave ENET disconnected.

## Compare a private reference

From the complete source checkout, use Python 3.9 or later and the five values from the [backup guide](PREFLIGHT.md#compare-the-three-original-zips). Never publish the inputs or the resulting private report.

```sh
python3 -I -B tools/arm_reference.py "$transfer" "$expected" --originals "$core" "$layouts" "$theme"
```

The check repeats the [survey](PREFLIGHT.md#check-restoration-evidence) in memory. It requires the expected application references, the three original ZIPs, at least one linked ELF file and a match for **every** distinct ELF path. No code from the archives is extracted, loaded or executed. Only an aggregate count and profile appear on success. A failure leaves the reference unconfirmed. Verify the archive survey first. An unfamiliar attribute format requires separate review.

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

### Reproduce the checks

- `make check-arm` compiles the freestanding interfaces and exercises 24 C99 and C++98 settings. The four Armv7-A base convention probes with 32-bit enums must pass. Wrong architecture, short enums and hard-float arguments must be rejected.
- `make check-arm-base-link` builds seven static Linux clients in a separate folder. The C++98 [callback test](../tests/provider_abi.cpp) uses the C linker and crosses a 32-bit clock boundary. It checks full tickets, the prior and next pictures, dismissal of a stale callback and return to the previous suspended release.
- `make check-arm-link` retains the seventeen Linux hard-float tests as a separate portability check. `make check-arm-run` runs both sets locally with an existing [ARM Linux Docker builder](VERIFICATION.md#arm-compatibility). No private archives enter the test context.

Both Linux builds use a representative compiler CPU setting. That choice cannot identify a physical processor. The [vehicle recovery plan](VEHICLE_RECOVERY.md) still requires a provider, verified target compatibility and independent recovery on matching hardware.
