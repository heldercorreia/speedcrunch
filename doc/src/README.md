# SpeedCrunch manual

This directory is the source for both the in-app and online manual. Edit the
RST files here. Both builds use Sphinx and read the app version from CMake.

## Build the in-app manual

Install Sphinx 7.3 or later. Run `make build-bundled` here to build the manual
under `_build-bundled`. Set CMake's `HTML_DOCS_DIR` to that directory to use
the fresh output in an app build.

From the repository root, run `doc/rebuild-manual.sh` to refresh
`doc/build_html_embedded`. The build checks that every search and context help
entry leads to a page and anchor in the manual. It generates `identifiers.json`,
`search.json`, and `manual.qrc`. A normal app build uses these prebuilt files.

The `sc_manual_html` extension formats examples, notes, and function signatures
for QTextBrowser. The app supplies the colors used by
`themes/speedcrunch/static/manual.css`.

## Build the website

Check out `speedcrunch-website-source` beside `speedcrunch` and set up its Python
environment as described in its README. Run `doc/rebuild-website.sh` from the
app checkout. The website output is in the sibling repo's `_build/html/en_US`.

Set `SPEEDCRUNCH_WEBSITE_DIR` to use a website checkout at another path.
The wrapper always uses the manual from its own app checkout.

## Update manual translations

`make update-translations` uses Sphinx, `pygettext3`, and `sphinx-intl` with
Transifex support to update the manual catalogs in `locale`. Add a new language
to `LANGUAGES` in `manual_config.py` and `MANUAL_LANGUAGES` in the Makefile.
The website's template strings have their own catalog in the website repo.
