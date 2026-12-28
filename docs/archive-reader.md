# Archive reader

## Windows SDK

Run [install-libarchive.ps1](../scripts/install-libarchive.ps1) after entering
the x64 MSVC environment and initializing the submodules. The
[source manifest](../scripts/archive-sources.json) fixes the upstream files
and SHA-256 digests. The cache is in `build/downloads/libarchive`. Each
build uses a new directory and publishes the SDK under
`build/deps/libarchive/x64-windows` only after verifying the codecs and notices.

| Input | Use and terms |
| --- | --- |
| [libarchive 3.8.12](https://github.com/libarchive/libarchive/releases/tag/v3.8.12) | BSD two-clause reader. Retain the individual file notices, including the three-clause UC Regents terms for compress. Select CC0 for the BLAKE2 files. |
| [XZ Utils 5.8.5](https://tukaani.org/xz/) | Static liblzma, 0BSD. |
| [bzip2 1.0.8](https://sourceware.org/bzip2/downloads.html) | Static library, bzip2 license. |
| [zlib 1.4](../zlib/zlib) | Static library from the pinned submodule, zlib license. |

Check the full source licenses for build tools and files outside the
libraries. The SDK retains the distribution notices in `licenses`. The
Windows build disables discovery of additional optional codec and XML
libraries. The first successful x64 build on 2026-12-28 linked only Windows
system and MSVC runtime DLLs according to `dumpbin /dependents archive.dll`.
The first two attempts exposed a backslash in a CMake prefix and a missing
MSVC regex selection. The script now uses forward slashes and selects libc.
