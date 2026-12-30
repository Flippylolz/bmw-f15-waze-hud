# F15 Arm bench kit

**Offline testing only. Vehicle installation remains blocked.** This kit contains two passive libraries. It has no application entry point, update script, activation flag, vehicle transport or firmware. Keep the files on the test host. The extension design leaves iDrive, its menus and its startup sequence in place.

| Product | Public interface | Independent check |
| --- | --- | --- |
| `libf15_guidance.so.1` | Five dispatch functions and four update functions | C99 and C++98 clients exercise handoff, withdrawal, qualification and recovery. Selecting a package leaves it off. |
| `libf15_restore.so.1` | `f15_update_same` and `f15_update_restore` | A separate process checks and restores a suspended selection without loading the guidance library. It has no dispatcher or forward selector. |

The provider owns durable storage, independent authorization, display priority and expiry. The restore library changes the provider's **optional package selection** through callbacks. Recovering a head unit that cannot boot requires a separate, verified service procedure.

## Build and verify

Use a trusted checkout, GNU Make, Python 3.9 or later, Clang with Arm target support, a host C++14 compiler and Zig 0.15.2 for LLD and the Linux test callers. The actual library sources use C99 and C++98. Use fresh build directories for different compilers. `HOST_CC` and `HOST_CXX` must be native host compilers, even when `CC` and `CXX` refer to a cross-toolchain. Use `HOST_AR` and `HOST_LDFLAGS` for the native reference clients.

```sh
make check-freestanding
make arm-kit
python3 -I -B tools/background_kit.py --arm --check build/f15-arm-bench-DIGEST.zip
```

Run the last two commands from the full repository. Replace `DIGEST` with the first 16 hexadecimal characters printed by `make arm-kit`. The packager reads an explicit source list, builds in an empty temporary directory and rechecks the linked files before adding them to the ZIP. Each build includes both notices and licenses. No backup, phone capture, target SDK or external runtime goes into it.

The check rebuilds from that checkout and compares every ZIP byte without opening or executing the supplied archive. Use the same compiler versions and inputs. A different toolchain can produce different bytes. Verify the full SHA-256 against a trusted record before extracting a received kit. The internal `SHA256SUMS` list detects changes. A publisher signature and provider approval are separate requirements.

`make background-kit` still produces only source. Either extracted folder can run `make check-freestanding`. The optional bench ZIP adds `QUALIFICATION.json`, the two `lib/` files and updated checksums. The record binds each product to its role and the source ZIP digest. The kit has its own identity, `f15-arm-bench`. It is unsigned and has no catalogue entry.

## Verify the shipped pair

Start in a fresh extraction of a locally built and independently verified Arm ZIP. Before using any extracted tool, check the original archive from the trusted full checkout as above. Save the **full** lowercase ZIP SHA-256 as `ARM_KIT_SHA256` outside the kit. Also retain the recovery library's SHA-256 separately while the build is known good. Keep the approved checksums and test utilities available if the guidance module later disappears. A short filename, mutable manifest or two hashes recomputed from suspect files cannot replace that record.

```sh
make check-arm-kit ARM_KIT_SHA256="$ARM_KIT_SHA256"
```

The verifier recomputes the original source ZIP, both product hashes, qualification record, checksums and complete bench ZIP in memory. It compares with the external digest. It rejects changes to either product, unexpected files in source, tool, test or library directories, and changed records. Keep host build products outside these directories. The project tests deliberately change bytes that leave the ELF checks intact.

## What the checks prove

1. **Build.** [Clang](https://clang.llvm.org/docs/CrossCompilation.html) compiles for Armv7-A, little-endian EABI5, base floating-point arguments and full-width enums. Disable optional division, floating-point instructions and unaligned accesses for this target. [LLD](https://lld.llvm.org/) emits position-independent shared libraries with 4 KiB segment alignment and SysV symbol hashes.
2. **Link.** `tools/arm_library.py` checks the permitted exports, symbol lookup, compiler attributes and load segments. Reject dependencies, imports, unresolved references, dynamic relocations, constructors, executable stacks and writable executable segments. This inspects metadata. It cannot certify arbitrary instruction bytes, authority or QNX operation.
3. **Rendering.** A host generator converts the existing stroke lettering into read-only integer spans. The host compares 1,500 complete label surfaces and all 6,000 complete 286 × 150 BGRA cards with the established digest. The tests cover ordinary turns and U-turns in both directions at 1 through 1,500 metres. This tests the renderer. The camera-free card reader supports a narrower set of layouts.
4. **Caller link.** Seven Linux test programs link against the newly built libraries. CI also runs native selection, recovery and restart processes using six handoffs bound to the newly built guidance digest. This default check executes no Arm code.

## Optional Linux execution

Only run binaries produced locally from a trusted checkout. Use a local Docker engine with Armv7 Linux execution and a trusted Linux armel glibc 2.34 or newer sysroot. Supply regular `lib/ld-linux.so.3` and `lib/libc.so.6` files from that runtime. Linker stubs do not implement a loader.

```sh
make run-freestanding ARM_SYSROOT="$LOCAL_ARMEL_ROOT"
```

The runner uses disposable, unprivileged scratch filesystems without networking or host mounts. It checks both library hashes before and after the test. The host packs a verified 1,029,600,000-byte reference stream by deduplicating columns. The Arm process compares all four channels of every pixel through the public dispatch API. It runs the 6,000-case sweep three times. One pass takes maneuver reports. The other passes compare two synthetic 1280 × 200 layouts, one dark gray and one black, against independently supplied turn and distance fields. Each image pass uses two observations for every cue. A second test rejects repeated conflicting directions and distances, checks a 30 m to 20 m change on the same step, and cancels without waiting for another picture. These are generated examples. Live Waze updates behind other apps still need independent testing.

Six synthetic records cross into a second process. Each uses the candidate's actual SHA-256 and starts from either an empty or a populated prior slot. The cases cover an acknowledged selection, a lost first acknowledgment and a lost final acknowledgment. Recovery runs without the guidance binary. A third process gets only the restored records and must refuse stale retries. It rejects a record without separate permission, restores the exact prior choice when authorized, keeps the extension off and rejects a repeat. Only the test fixture uses raw same-ABI records. A real provider must authenticate and persist its own change records.

To exercise the exact extracted pair, use this separate command in the verified Arm ZIP. The `-oracle` directory must be new. It holds a native renderer and a temporary reference stream, with no Arm rebuild. Cross-check both product files before and after the test. The next command exercises only the independently pinned rescue library, even with no guidance binary. Use an intact trusted test harness.

```sh
make run-arm-kit D=trial ARM_KIT_SHA256="$ARM_KIT_SHA256" ARM_SYSROOT="$LOCAL_ARMEL_ROOT"
make run-arm-restore ARM_RESTORE_SHA256="$ARM_RESTORE_SHA256" ARM_SYSROOT="$LOCAL_ARMEL_ROOT"
```

## Provider link check

In a fresh verified Arm kit, the provider can supply its authorized, target-configured QNX Neutrino compilers. Use a new directory name on every attempt. This command runs host-side compilation and link checks only.

```sh
make qnx-shared-check D=provider CC="$PROVIDER_CC" CXX="$PROVIDER_CXX" ARM_KIT_SHA256="$ARM_KIT_SHA256"
```

The probes require actual QNX compiler definitions and the selected layouts. The linker receives private copies of both verified libraries in `provider-qnx`. The provider, dispatch and recovery clients must import exactly 9, 5 and 2 functions respectively. `tools/arm_clients.py` checks their dynamic metadata, including the selected [QNX runtime loader](https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_building/config.html), expected library names and call slots. The kit and the staged inputs are compared again after the link. A host or Linux cross-compiler cannot qualify QNX. An unsupported profile requires investigation with the provider.

Run the independent check with only a trusted C compiler, intact test sources and the rescue digest saved separately. It stages the rescue library alone and checks the caller for both required imports. The guidance library can be absent. A match here concerns the recovery file alone.

```sh
make qnx-restore-check D=independent CC="$PROVIDER_CC" ARM_RESTORE_SHA256="$ARM_RESTORE_SHA256"
```

For the other object and static checks, see the “Check a provider toolchain” section of `README.md` in the extraction. Our legacy **Linux** GCC 4.4.2 trial used `FP_FLAGS=-fno-fast-math` because that version rejected `-ffp-contract=off`. Confirm any floating-point flags with the provider before a target build. The shared link probe requires no floating-point renderer compilation.

### Route options through qcc

The default `QNX_DRIVER=gcc` uses GCC-style arguments. For a provider using the [QNX 6.5 compiler driver](https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_utilities/q/qcc.html), add `QNX_DRIVER=qcc` to each of the four provider checks. The provider still selects both commands and the matching target. Check the installed target list with `qcc -V`. For example, on a host that lists the [Armv7 little-endian configuration](https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_technotes/QNX_for_ARMv7_Cortex_Processors.html) and uses that target for this unit, preview the commands in the verified extracted kit with

```sh
make -n qnx-shared-check QNX_DRIVER=qcc D=provider \
    CC="qcc -Vgcc_ntoarmv7le" CXX="QCC -Vgcc_ntoarmv7le" ARM_KIT_SHA256="$ARM_KIT_SHA256"
make -n qnx-restore-check QNX_DRIVER=qcc D=independent \
    CC="qcc -Vgcc_ntoarmv7le" ARM_RESTORE_SHA256="$ARM_RESTORE_SHA256"
```

A dry run prints recipes. It makes no claim about the target or digests. Remove `-n` only for the actual host-side qualification with trusted inputs. Keep the same target on compiler and linker commands. The profile forwards [C99](https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_prog/posix_conformance.html), C++98 and warning switches through `-Wc,` and selects C++ for the shared C test source with `-xc++`. Versioned library paths go directly to the linker via `-Wl,` after the objects. Use a simple directory name without spaces or commas. The C driver links all callers without C++ exceptions. No library search path is added.

The release tests check both command layouts with GNU Make. They have not run a QNX compiler, linker or loader. The separate object and static checks still require an appropriate archiver and a provider-reviewed `FP_FLAGS` value. Legacy compilers may reject contraction flags. The shared and recovery probes compile no floating-point renderer and do not use `FP_FLAGS`.

### Test a client that starts with neither library

This test answers a question that a normally linked caller cannot. Can a fresh lab process start when both optional files are absent, open guidance only on demand, release it and open recovery independently?

Use the **matching** reviewed extraction. Verify its entire ZIP against an independently trusted SHA-256 before running any tool in it. The two test files and compiler inputs are covered by that digest. Earlier kits without this caller require their original checks. Run the following in the root of `f15-arm-bench`. The first command only prints the two compiler invocations. The second requires a configured, licensed SDK for `gcc_ntoarmv7le` and a new absolute output filename in a trusted, existing directory outside the kit.

Set `QCC_VERSION` to a version reported by the provider’s `qcc -V`, or omit `--qcc-version` and its value from both commands to use the configured SDK default.

```sh
python3 -I -B tests/loader_cycle.py . "$ARM_KIT_SHA256" --qnx-plan --qcc-version "$QCC_VERSION"
python3 -I -B tests/loader_cycle.py . "$ARM_KIT_SHA256" --qnx-link "$LAB_CLIENT_OUTPUT" --qcc-version "$QCC_VERSION"
```

On a configured provider host, `--qcc-version` accepts a three-part GCC version from that SDK’s [qcc target listing](https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_utilities/q/qcc.html). The same version is selected at compile and link time. Omitting it uses the SDK default. Record the actual compiler, target, linker and SDK configuration with the results. An explicit `QCC_CONF_PATH` is preserved when it names an existing absolute directory and rejected otherwise. These settings apply only to the QNX path. An argument plan or synthetic ELF fixture cannot establish SDK or runtime compatibility.

The test uses the [QNX feature macro](https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_prog/devel.html) and the [dynamic C runtime](https://www.qnx.com/developers/docs/6.5.0SP1.update/com.qnx.doc.neutrino_lib_ref/d/dlopen.html). The compiler must declare the expected target, layouts and Arm profile. The linked test must declare the QNX interpreter and only `libc.so.3`. It must reference all five loader functions with no direct F15 imports or embedded library search directory. The output is saved as **non-executable link evidence** with a readback hash. No target is contacted. The Linux equivalent uses Zig and an optional trusted Arm Linux sysroot.

Only a provider controlling an isolated, unprivileged bench can qualify the resulting client. Require a private, read-only test directory below the filesystem root. Verify all hashes independently, including the test client. The C program checks loader behavior and symbol origin. It cannot authenticate files on disk. A clean process with the `empty` argument must report `EMPTY_ROOT_PASS` with neither file present. For the second process, supply the verified pair at their original relative names under `lib/`. Use no arguments. Require `LIFECYCLE_PASS` with 36 dispatch suites, 36 restores, 36 denials, 36 stale refusals, 108 positive residency probes and 108 lifecycle close checks. Each probe balances its own additional reference.

An unsupported loader behavior, missing symbol, retained object or failed check means the test is inconclusive for that host. Keep the optional extension off. Even a successful test concerns the isolated process. It cannot establish physical memory reclamation, live CarPlay access or recovery after power loss. QNX execution remains unverified.

## What remains on the target

A matching QNX bench must establish that both artifacts can be loaded independently, the caller layouts agree, a separate Waze source is fresh behind other apps, the display owner honors factory priority and expiry, and the previous selection survives a failed update and restart. Preserve BMW speed, road signs, warnings, camera, media controls, navigation and all factory menu rows. Suppress optional guidance whenever ownership or safety is uncertain.

Keep the provider's independent recovery and tested backup available even when CarPlay and the optional application cannot start. Follow [the supervised trial contract](PILOT.md). No vehicle installation time can be inferred from these builds.
