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
| [unarr 1.2.1](https://github.com/selmf/unarr/releases/tag/v1.2.1) | LGPLv3 shared fallback for solid RAR4 only. Its AUTHORS file identifies public domain CRC and LZMA SDK components. Its 7z reader is disabled. |
| [XZ Utils 5.8.5](https://tukaani.org/xz/) | Static liblzma, 0BSD. |
| [bzip2 1.0.8](https://sourceware.org/bzip2/downloads.html) | Static library, bzip2 license. |
| [zlib 1.4](../zlib/zlib) | Static library from the pinned submodule plus the Deflate64 decoder in `contrib/infback9`, zlib license. |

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
JPEG is used to generate the CAB, TAR, AR, CPIO, ISO and stored LHA
fixtures. The LHA header is specific to the pinned JPEG. Regenerate its
length, CRC and header sum if that input changes. The numbered ZIP and 7z
parts come from the [generated page sets](verification.md). Test inputs
stay outside the application and installer. Windows tar and makecab are
test tools.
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

A private comparison of the remaining suffixes used the `b02d3ce`
test driver source with twelve additional data rows and the earlier
`build/p2` libraries. See `build/phase2/archive-extended-20261229T0259`
for the input hashes and `driver/compare.xml`. AR, CPIO, ISO, LHA and LZH
passed on the old libraries. TAR with LZMA or compress, TGZ, TBZ, TBZ2
and TXZ returned no JPEG. The old reader rejected the first numbered ZIP
part. In `build/p2final/runs/20261229T0305555575996Z` all 32 compatibility
cases passed. Together with the original ZIP and solid 7z cases the
suite exercises all 24 advertised archive suffixes. The LHA and LZH
cases use stored data. Other LHA compression methods remain unverified.

## Replacement reader

[FileLoaderArchive](../fileloader/fileloaderarchive.cpp) uses one catalog of
regular members. Last duplicate wins for both metadata and data. Pages use
forward slashes internally and the viewer accepts saved names with native
separators. Non-image members are skipped. A nested book is listed separately.
Encrypted pages are unavailable and the viewer never prompts for passwords.

Reads reopen the book at its directory entry, so the index can survive a
rename without holding a file handle open. The 7z cache option streams image
data into a private, automatically removed temporary file. The file stays
with the loader across thread transfers. Thumbnail scans bypass that cache.
On cache failure the reader can still reopen the original file. Only the
first part of a numbered book is listed.

- Libarchive handles the advertised formats, including CAB and compressed TAR.
  For ZIP method 9 the bundled zlib Deflate64 decoder starts at the payload
  offset reported by libarchive. Unmarked ZIP names use the Windows OEM code
  page. UTF-8 ZIP names keep their Unicode spelling.
- Libarchive reports that solid RAR4 is unavailable. The [unarr](https://github.com/selmf/unarr)
  fallback handles single-volume solid RAR4. The fallback library remains
  replaceable. Split solid RAR4 is unverified. The solid multi-volume test
  exercises RAR5. The first volume and its numbered neighbors must be together.
- The [suffix list](../fileloader/fileloader.cpp) is explicit. Incidental
  formats of the old runtime, such as installer and disk container formats
  outside that list, are no longer autodetected. No editing or repacking
  functionality is provided.

The first new compile (`p2la/runs/20261228T2352002081021Z`) caught a Windows
macro collision. The rebuild (`20261228T2352365284608Z`) passed every case
above without expected failures. The viewer also verified decoded pixels
and catalog covers for CBR, solid RAR4/5, CAB and compressed TAR. Additional
tests cover simultaneous cached and uncached 7z readers, source removal
after opening, out-of-order access, cache ownership, and part filtering.
The follow-up `20261228T2358000715350Z` passed both viewer sessions and
the loader, codec and single-instance suites.

## Package checks

On 2026-12-29 UTC, [the archive gate](../scripts/archive-checks.ps1) rejected
the earlier private build and its DLL folder. The first replacement installer
passed the staged tests (`p2la/runs/20261229T0004470445758Z`) and seven
launches from its extracted payload (`package-checks/20261229T0004187673467Z`).
The [isolated file test](../scripts/test-viewer-files.ps1) passed clean
installation, upgrades of each of the three [affected releases](archive-release-review.md)
and file removal (`file-checks/20261229T0004284629034Z`). The production file
macros removed the earlier runtime and four obsolete notices. Personal
data survived. The [remaining installer checks](verification.md) need
a disposable, interactive Windows system. No published assets changed.
