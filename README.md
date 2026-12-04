# ArabicLib — native Kindle app (GTK2, like KinAMP)

Full-screen app, no KOReader. Search the Arabic catalog on an Arabic/English
on-screen keyboard, open a book, download PDF/EPUB/DOC… into the Kindle library.
Starts from the home screen (booklet) or KUAL, same way as KinAMP.

**Status:** version 0.1 source. Logic and screens are tested on a PC with a fake
GTK and a fake wget (`make test`). It has NOT been compiled against the real GTK
headers or run on a Kindle yet — that is the next step.

## What it does / does not do yet
| | |
|---|---|
| Search title/author text (Arabic spelling folded: أ إ آ→ا, ى→ي, ة→ه, tashkeel ignored) | yes |
| Source filter, browse all, paging (7 per page) | yes |
| Book page → file formats → download (wget, `.part` file, HTML-error and file-type check) | yes |
| Catalog | the 22,987 books of your plugin index (Saaid, DarulKutub, 30 Waqfeya) |
| Islamport browsing, category tree, catalog update/crawl | not yet (next) |

## 0. Catalog
`catalog/index.txt` (2.5 MB) is not in this repository: copy it from the plugin package
(`arabiclibrary.koplugin/catalog_pack/index.txt`) into `ArabicLib/catalog/` on the Kindle.

## 1. Build (pick one)
**GitHub (easiest):** upload this folder to a repository → Actions → `build-kindle` →
Run workflow → download the artifact `ArabicLib-kindle`. It is already laid out for the Kindle.

**Docker on a PC:** `./build_docker.sh` → `build/arabiclib` (armhf, runs under QEMU).

**On the device or any armhf box with `libgtk2.0-dev`:** `make kindle`.

The build prints the highest `GLIBC_` version it needs. Your Kindle's KinAMP-gst needs 2.34,
so anything up to 2.34 is fine; tell me if it says 2.35 or more.

## 2. Install (USB)
```
kindle/ArabicLib/   ->  /mnt/us/ArabicLib      (+ the built `arabiclib` file and catalog/index.txt)
kindle/documents/ArabicLib.sh -> /mnt/us/documents/ArabicLib.sh   (home-screen icon, like KinAMP)
```
Tap "Arabic Library" in the library (or run `/mnt/us/ArabicLib/startarabiclib.sh` from KUAL/ssh).
Downloads go to `/mnt/us/documents/Downloads/Items01` (change in `config.txt`).

## 3. If it fails, send me
* `/mnt/us/ArabicLib/arabiclib.log`  (loader errors such as "libXYZ not found" appear here)
* the compiler output (first 30 lines)

Debug from ssh: `cd /mnt/us/ArabicLib && ./arabiclib`.

## Files
`src/core.c` catalog, search, scrapers, file helpers (portable) · `src/net.c` wget jobs ·
`src/ui.c` GTK screens + keyboard · `tests/` PC tests · `gtk_stub/` header stubs for `make check`.

Only long-standing GTK 2 calls are used, mostly ones KinAMP itself imports, so the
Kindle's GTK provides them. Font: `Sans 15`; change with env `ARABICLIB_FONT`.
