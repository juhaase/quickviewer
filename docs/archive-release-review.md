# Windows release review

## Release and withdrawal on 2026-12-29

[QuickViewer 1.5.0](https://github.com/juhaase/quickviewer/releases/tag/v1.5.0) was published at 08:38:12 UTC
from [e39bd46](https://github.com/juhaase/quickviewer/tree/v1.5.0).
The release includes the unsigned Windows x64 installer, matching source
with 18 submodule revisions and both SHA-256 files. All four public
downloads matched their local copies. The source ZIP was extracted and
rebuilt before upload. All 200 tests and seven native launch checks passed.

| File | SHA-256 |
| --- | --- |
| QuickViewer-1.5.0-windows-x64-setup.exe | `ea810c8f4332b76c126a9f782dc0281b798f24884fcbc48a830d8907c09569c9` |
| QuickViewer-e39bd468c74a-source.zip | `105e351d37cb96649ab3e8d3d9829cae9b0c8e41fd72b48a5d501ea0975cb07b` |

A per-user Windows upgrade from 1.4.1 preserved settings, reading history
and the catalog byte for byte. All 188 installed program files matched
the package. The Start menu shortcut targeted the new executable and
the obsolete archive DLL was gone.

With release-owner authorization, the three earlier GitHub releases were
returned to draft after the upgrade. The public release list showed only
1.5.0. All six old installer and checksum URLs returned HTTP 404. The
source tags still resolve to their original commits.

## Original inventory

The [public release inventory](phase2-releases.json) records the release
notes, source commits, asset hashes and observation time for this fork on
2026-12-28 UTC. The public feed had three installers, one SHA-256 file for
each installer and no portable archives or other release assets. All six
assets matched their GitHub digests. Each checksum also matched its installer.
The inventory covers the public releases of this fork. It excludes other
repositories, private drafts and third-party mirrors.

| Published installer | Source | Confirmed components | Release decision |
| --- | --- | --- | --- |
| 1.3.0 (withdrawn 08:39:15 UTC) | [d73c3b1](https://github.com/juhaase/quickviewer/tree/d73c3b1911b4172fa4d9cbea948d56407d8daaa4) | Static UnRAR, packaged 7-Zip 26.06 | Affected |
| 1.4.0 (withdrawn 08:39:15 UTC) | [91be6f5](https://github.com/juhaase/quickviewer/tree/91be6f5eb1c30fcc84f339fffd44b08a594226d8) | Static UnRAR, packaged 7-Zip 26.06 | Affected |
| 1.4.1 (withdrawn 08:39:14 UTC) | [da68270](https://github.com/juhaase/quickviewer/tree/da68270ddcce873a82c1f63bd2c1746b02d695ae) | Static UnRAR, packaged 7-Zip 26.06 | Affected |

The [offline check](../scripts/check-archived-releases.ps1) matches the
installer and extracted viewer to the build output, checks the link inputs
and tagged static-library configuration, and checks both notices and the
actual archive DLL in the installer. The independent 7-Zip CLI is used only
to inspect NSIS files. Run it from the repository root with the archived
builds present.

```powershell
& ./scripts/check-archived-releases.ps1 -Builds @{
    'v1.3.0' = 'build/rel130'
    'v1.4.0' = 'build/cv/src/build/v140'
    'v1.4.1' = 'build/cv/src/build/v141'
}
```

The first check in `build/phase2/releases-20261228T2323570706168Z` found
a real difference between the build and the installer. The 1.3.0 build
directory and tag contain 19.00. The [packaging step](https://github.com/juhaase/quickviewer/blob/v1.3.0/scripts/package-windows.ps1)
uses a separate `SevenZipDir`. The shipped DLL matches 26.06, as recorded
in that tag's [build notes](https://github.com/juhaase/quickviewer/blob/v1.3.0/HowToBuild.md).
The corrected check passed all three in
`build/phase2/releases-20261228T2325075552702Z`.

The private snapshot in
`build/phase2/release-source-20261228T2326003810169Z/inventory.json`
lists the three tagged source trees and all 14, 16 and 16 top-level
submodule revisions respectively. Each stored ZIP was checked against its
SHA-256 entry. Four older revisions were fetched into this evidence folder
without changing the worktrees. This preserves project history. It still
takes a separate review of externally acquired SDKs, nested dependencies
and build inputs to establish complete historical source offers.

## Release-owner follow-up

Keep the affected installers on hold. The original
[UnRAR terms](https://github.com/juhaase/quickviewer/blob/v1.4.1/unrar/unrar/license.txt)
and [7-Zip notices](https://github.com/juhaase/quickviewer/blob/v1.4.1/Qt7z/Qt7z/windll/License.txt)
explain the RAR restrictions. The project treats static linkage and the
separately loaded DLL as distribution risks under [GPLv3](../LICENSE)
sections 5 and 10. This is a release decision. A qualified licensing reviewer
should assess any exceptions and the consequences of earlier distribution,
including section 8.

The original review was read-only. The later withdrawal is recorded above.
Preserve existing source offers and keep the affected binaries unpublished.

For the replacement use the [source export and rebuild procedure](distribution.md).
Keep tagged source, build scripts, dependency sources and patches available.
GitHub's default tag ZIP omits submodule contents. A source link alone does
not verify completeness. Check the actual download and rebuild it before
relying on it to satisfy [section 6](https://opensource.org/license/gpl-3-0).
