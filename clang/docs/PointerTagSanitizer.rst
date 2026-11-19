===================
PointerTagSanitizer
===================

.. toctree::
   :hidden:

   PointerTagSanitizerOptions
   PointerTagSanitizerSecurityAnalysis

.. contents::
   :local:

Introduction
============

PointerTagSanitizer (PTSan) checks memory accesses using object identifiers
stored in pointers. Compile and link with ``-fsanitize=ptsan``. PTSan expects
mem2reg, so applications should be compiled with optimization (at least ``-O1``).

PTSan supports non-strict mode with host glibc, and strict or non-strict mode
with instrumented musl or experimental instrumented glibc. Strict mode rejects untagged pointers, fallback
identifiers, and identifier exhaustion. Non-strict mode permits these cases
for compatibility. The examples below target Linux x86-64.

Build setup
===========

The builds below use Ninja and follow the
`LLVM build requirements
<https://llvm.org/docs/GettingStarted.html#software>`_.
The default build supports C and C++ with glibc. Supplying musl sources also
builds strict and non-strict musl support alongside glibc.

.. code-block:: bash

   LLVM_SRC=/absolute/path/to/PointerTagSanitizer
   LLVM_BUILD=/absolute/path/to/ptsan-build

The supplied CMake configuration builds an optimized compiler. Dependency
libraries are built and installed under ``$LLVM_BUILD/ptsan``.
The examples assume this build's ``clang`` and ``clang++`` are on ``PATH``.
For supported compiler modes and build settings, see
:doc:`PointerTagSanitizerOptions`.

CMake generates the Clang configuration files in ``$LLVM_BUILD/bin``, alongside
``clang`` and ``clang++``. This build's compiler finds them by name with
``--config=...``. Musl configurations, such as ``ptsan-musl-strict.cfg``, are
generated when ``PTSAN_MUSL_SOURCE_DIR`` is set. These files enable PTSan and
select the matching headers and libraries. Custom dependency builds can use
their own configuration files or explicit compiler flags. By default PTSan
compiles callers for the instrumented libc identified by the target triple.
The system-glibc configs select ``-fsanitize-ptsan-use-full-wrappers``, which
requires non-strict mode. Use the matching libc toolchain for linking.
When targeting instrumented glibc, PTSan redirects calls to known glibc-private
entry points even if another application object defines the same symbol.
The instrumented runtime archives carry a ``_musl`` or ``_glibc`` suffix.
Generated configs select the matching archive for each ID mode.

Using PTSan with glibc
======================

This configuration uses the system glibc and supports non-strict mode.
PTSan wraps calls into glibc; calls without wrappers can cause segmentation
faults.

The following commands build Clang with PTSan support and the libraries needed
by C++ applications. The C++ libraries handle tagged pointers, but their own
memory accesses are not fully checked by PTSan.

.. code-block:: bash

   cmake -S "$LLVM_SRC/llvm" -B "$LLVM_BUILD" -G Ninja \
     -C "$LLVM_SRC/clang/cmake/caches/PTSan.cmake"
   ninja -C "$LLVM_BUILD"

For C-only builds, use ``ninja -C "$LLVM_BUILD" clang ptsan``.

Compile a C++ application using ptsan:

.. code-block:: bash

   clang++ --config=ptsan-glibc.cfg -O2 app.cpp -o app

The configuration also sets the runtime library search path to use the correct C++
stdlib when the application runs.

C applications can be compiled with
``clang -O2 -fsanitize=ptsan -fsanitize-ptsan-use-full-wrappers app.c -o app``.

Using PTSan with musl
=====================

Building musl with PTSan allows checks inside libc. This configuration supports
strict and non-strict mode and uses static linking.

Obtain musl 1.2.6, the version tested with PTSan:

.. code-block:: bash

   MUSL_SRC="$LLVM_BUILD/musl-src"
   git clone https://git.musl-libc.org/git/musl "$MUSL_SRC"
   git -C "$MUSL_SRC" checkout v1.2.6

The musl build requires GNU Make and Linux UAPI headers. musl's build scripts
require source and build paths without spaces.

The build uses Linux UAPI headers from ``/usr/include/x86_64-linux-gnu`` on
x86-64 or ``/usr/include/aarch64-linux-gnu`` on AArch64, plus ``/usr/include``
on both. For a different header layout, set ``PTSAN_LINUX_INCLUDE_DIRS`` to a
semicolon-separated list of include directories.

Build the compiler and the dependencies for glibc and both musl modes:

.. code-block:: bash

   cmake -S "$LLVM_SRC/llvm" -B "$LLVM_BUILD" -G Ninja \
     -C "$LLVM_SRC/clang/cmake/caches/PTSan.cmake" \
     -DPTSAN_MUSL_SOURCE_DIR="$MUSL_SRC"
   ninja -C "$LLVM_BUILD"

For C-only musl support, build ``ptsan-musl`` instead of the default target.

Choose strict or non-strict mode when compiling each application. Both
configurations use the same compiler:

.. code-block:: bash

   clang++ --config=ptsan-musl-strict.cfg -O2 app.cpp -o app

Or, for non-strict mode:

.. code-block:: bash

   clang++ --config=ptsan-musl-nonstrict.cfg -O2 app.cpp -o app

Each configuration selects its instrumented musl and C++ libraries, the musl
PTSan runtime, and static linking. The static libc++ library includes libc++abi
and libunwind.

For C applications, use ``clang`` with ``--config=ptsan-musl-strict-c.cfg`` or
``--config=ptsan-musl-nonstrict-c.cfg``.

32-bit IDs
==========

ID32 uses 32-bit allocation identifiers, providing a much larger ID space than
the default 16-bit mode, at the cost of some extra overhead and slightly less
flexibility for weird C idioms. Enable it with
the corresponding ID32 configuration, which also selects libraries built for
the ID32 pointer format:

.. code-block:: bash

   clang++ --config=ptsan-glibc-id32.cfg -O2 app.cpp -o app
   clang++ --config=ptsan-musl-id32-nonstrict.cfg -O2 app.cpp -o app
   clang++ --config=ptsan-musl-id32-strict.cfg -O2 app.cpp -o app

Use ``clang`` for C applications; C-only musl builds can use the corresponding
``-c.cfg`` variants. On x86-64, compile ID16 code with ``-mllvm -ptsan-lam``
to use LAM. LAM uses the ordinary ID16 runtime and requires no link flag.
ID32 cannot be combined with LAM.

Using PTSan with instrumented glibc (experimental)
-------------------------------------------------

This builds glibc itself with PTSan. It is separate from the default host-glibc
configuration, which intercepts an uninstrumented system libc. The checked libc
uses the existing syscall handlers and a smaller set of wrappers for native
startup, allocation and assembly boundaries.

The current implementation requires native Linux x86-64 and glibc 2.43. Install
GNU Make, GCC (for build tools and compiler support libraries), Bison 3 or newer,
and Linux UAPI headers. All outputs stay in the selected LLVM build directory.
No host libc files or upstream glibc sources are changed.

From the LLVM checkout root:

.. code-block:: console

   cmake -S llvm -B "$LLVM_BUILD" -G Ninja \
     -C clang/cmake/caches/PTSan.cmake -DPTSAN_BUILD_GLIBC=ON
   cmake --build "$LLVM_BUILD" --target ptsan-glibc
   cmake --build "$LLVM_BUILD" --target check-ptsan-glibc

CMake downloads the pinned source archive and verifies its SHA-256. To use an
existing source tree instead, set ``PTSAN_GLIBC_SOURCE_DIR``. Use
``PTSAN_LIBC_BUILD_JOBS`` to limit each libc Make invocation; this option is
shared with musl. ``PTSAN_LINUX_INCLUDE_DIRS`` can select an installed kernel
headers tree when automatic discovery is insufficient.

The ``install-ptsan-dependencies`` target installs the generated configs beside
Clang and the libraries/sysroots under ``lib/ptsan`` (honoring LLVM's library
directory suffix). Install Clang and its resource headers alongside them. The
configs remain usable when that installation prefix moves; executables should
be linked after the final prefix is chosen because the ELF interpreter path
is absolute. GCC support-library paths still refer to the selected host GCC.

The default glibc modes are ``strict``, ``id32-strict``, ``id32-nonstrict``,
``id32-strict-shared`` and ``id32-nonstrict-shared``. Set ``PTSAN_GLIBC_MODES``
to a semicolon-separated list to select these or the static ``nonstrict`` mode.
Each shared mode requires its matching static mode for math and C++ libraries.
ID16 configurations enable signed-48 decoding and require native addresses
below 2^47. This is opt-in; ordinary PTSan decoding is unchanged.

For a CMake application, use the generated toolchain file:

.. code-block:: console

   cmake -S my-app -B my-app-build \
     -DCMAKE_TOOLCHAIN_FILE="$LLVM_BUILD/bin/ptsan-glibc-id32-strict-shared.cmake"
   cmake --build my-app-build

The compiler is Clang itself. The toolchain file selects matching compile and
link settings. For a direct C invocation, keep those phases separate and put
the library response file after the application objects:

.. code-block:: console

   "$LLVM_BUILD/bin/clang" --config=ptsan-glibc-id32-strict-shared-c.cfg \
     -O2 -c app.c -o app.o
   "$LLVM_BUILD/bin/clang" --config=ptsan-glibc-id32-strict-shared-c-link.cfg \
     app.o @"$LLVM_BUILD/bin/ptsan-glibc-id32-strict-shared-c-libs.rsp" -o app

For C++, use ``ptsan-glibc-id32-strict-shared.cfg`` when compiling, and the
``-cxx-link.cfg`` and ``-cxx-libs.rsp`` files when linking. Replace
``id32-strict-shared`` with ``id32-nonstrict-shared`` for nonstrict applications,
or with a static mode for static applications. Ordinary static host-glibc links
remain unsupported by the driver.

The strict libc and C++ libraries do not require an indicator bit. Applications
that need it can add ``-mllvm -ptsan-support-indicator-bit`` to their compilation
flags and use the same ID32 strict libraries. For runtime validation, CMake
applications can set ``PTSAN_RUNTIME_VALIDATE=ON``; direct invocations must
pair ``-fsanitize-ptsan-runtime-validate`` with ``-validate-libs.rsp``.

Shared linking currently supports a non-PIE executable and checked libc loaded
at startup. The loader remains native; math, libc++, libc++abi and libunwind
remain static. Additional checked DSOs, ``dlopen``, robust mutexes and general
``rseq`` support are outside this implementation. The lit suite records
``dlopen`` and a broader strict shared C++ lifecycle failure as expected failures.
The latter also reproduces with the original build helpers; shared exception,
cancellation and main-thread exit regressions have separate passing coverage.

The benchmark harnesses accept the opt-in ``instrumented-glibc`` group:
``--modes instrumented-glibc`` for MultiSource/SPEC and
``--group instrumented-glibc`` for Fleetbench. This selects both strict and
nonstrict dynamic ID32 builds. Existing default benchmark groups
are unchanged. The PTSan CI workflow's ``glibc`` input additionally enables the
build and lit tests. Selected upstream glibc tests can be compared with
``PTSAN_GLIBC_UPSTREAM_TESTS=string/test-strcmp;stdlib/tst-strtol`` and the
``check-ptsan-glibc-upstream`` target. Those integration tests use upstream
Make rules; locale-dependent tests also need glibc's generated locale data.

Limitations
===========

PTSan checks allocation bounds, not individual fields within an allocation.
The identifier space is finite; strict mode fails on exhaustion.

Instrumented musl does not cover every kernel interface, including some
``ioctl`` requests. Bounds checks are disabled in selected low-level libc
helpers, in libunwind, and in selected libc++abi exception-handling and RTTI code.
Some TLS and late-loaded-module lifecycle cases, and within-frame stack
lifetime retirement, remain unsupported or incompletely checked.

For the threat model and a detailed discussion of security and deployment
limitations, see :doc:`PointerTagSanitizerSecurityAnalysis`.

Testing
=======

To use ``-fsanitize-ptsan-runtime-validate``, build the validation archives for
the configured libc families. This also makes them available for installation.

.. code-block:: bash

   ninja -C "$LLVM_BUILD" ptsan-validate

To build just one family, use ``ptsan-runtime-validate`` for the host runtime,
``ptsan-musl-validate`` for instrumented musl, or ``ptsan-glibc-validate``
for instrumented glibc. The regression targets build their own prerequisites.

Run the host-libc regression suite with:

.. code-block:: bash

   ninja -C "$LLVM_BUILD" check-ptsan

Run the strict musl suite and the separate non-strict regression tests with:

.. code-block:: bash

   ninja -C "$LLVM_BUILD" check-ptsan-musl

``check-ptsan-musl`` (but not ``check-ptsan``) is excluded from ``check-all``.
