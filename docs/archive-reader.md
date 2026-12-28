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

## Private compatibility baseline

The [test setup](../scripts/prepare-archive-fixtures.ps1) pins a
[SharpCompress test corpus](https://github.com/adamhathcock/sharpcompress/tree/a4f65fdd1c4c8eae0b397293c786ae574d1fc780/tests/TestArchives)
and its MIT notice by commit and [SHA-256](../scripts/archive-test-sources.json).
It copies the test archives into a new test directory. Only the original
JPEG is used to generate CAB and TAR fixtures. Test inputs stay outside
the application and installer. Windows tar and makecab are test tools.
The six-part solid example named `Rar.multi.solid` is actually RAR5.

The original readers at `408aaf2` were exercised locally with the extended
loader tests. See `p2/runs/20261228T2343157846896Z` and the more specific
`20261228T2344005412213Z` in the same directory. The private control run
`20261228T2345006849110Z` marks these failures as expected for the old code.

| Input | Observation with the old readers |
| --- | --- |
| RAR4 and RAR5 including solid, Unicode CBR | The JPEG bytes, pixels and size match. A directory named `jpg` also appears as a page. |
| Split RAR4 and RAR5 | Five copies of the same file name and an empty result. The split solid RAR5 sample works. |
| CAB, TAR, 7z/CB7, ZIP/CBZ | Normal pages work, including Deflate64 and reverse order in a solid 7z. |
| Compressed TAR, split 7z | No pages in tar.gz, tar.bz2 or tar.xz. The reader rejects the first 7z part. |
| Encrypted RAR4, RAR5 and 7z | No page data returned. No password support. |
| TAR containing a CBZ | Listed as a nested archive. Opening embedded books recursively is outside the existing interface. |
