# Contribution for multilingual

Unless otherwise noted, QuickViewer Developer Team has created it.

The file whose author name is specified is the copyrighted work of the author, but when they contribute to the project, they are deemed to have agreed to be redistributed under the same conditions as the license of this project.

- quickviewer_el.qm, quickviewer_el.ts
    - written by "geogeo.gr" <geogeo.gr@gmail.com>
- quickviewer_zh.qm, quickviewer_zh.ts
    - rewritten by "mcoder2014" <mcoder2014@sina.com>
- qt_el.qm
    - It is part of the Qt SDK, but since it is not included in the current SDK, it is included in this source tree.
    - http://code.qt.io/cgit/qt/qttranslations.git/commit/?id=44647ef2cd1908279f4a1142b7cbe43caede544d

This fork uses AI-assisted translations. The original credits above apply
to the inherited material. The small `qt_pt_PT.ts` catalog supplies the
standard dialog buttons missing from the Qt 6 widget translations for Portugal.

## How to translate for a local build

The translation catalogs and [languages.ini](languages.ini) live in this
directory. To add a language to your own build, copy an existing
`quickviewer_*.ts` catalog, edit it in Qt Linguist and add the corresponding
language entry to `languages.ini`. Run `lrelease -fail-on-unfinished` on
the edited catalog and keep its `.qm` file alongside the source for local builds.

The [Windows packaging script](../../scripts/package-windows.ps1) runs
Qt's `lcheck --check-finished` and `lrelease -fail-on-unfinished` on each
catalog. It packages the compiled files, `languages.ini` and the matching
Qt widget translations.
