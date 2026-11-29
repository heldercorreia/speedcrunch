# HTML Manual
The SpeedCrunch manual and website is made using [Sphinx](http://sphinx-doc.org). It can be built either as a manual bundled
with the application, using the theme in `themes/speedcrunch` for QTextBrowser, or as the full website
with a more complete theme.

## Bundled manual theme
QTextBrowser supports only part of HTML and CSS. The `sc_manual_html` extension puts examples, notes and function
signatures in one-cell tables, because only table cells can have padding, borders and backgrounds. The style sheet in
`themes/speedcrunch/static/manual.css` writes colors as `var(--name)`. The manual window replaces each name with a color
from the app's palette and color scheme, so the manual follows the app's theme. The `:root` rule holds light colors for
web browsers.

## Important Tasks
* `build-bundled` - build all language versions of the bundled manual in the `_build-bundled` directory. This build can
  be used when building SpeedCrunch by setting the `HTML_DOCS_DIR` CMake variable to the build directory.
* `build-html` - build all language versions of the website in the `_build-html` directory.
* `update-prebuilt-manual` - update the prebuilt manual in the `build_html_embedded` directory. This is intended to be
  committed to Git and is used for default source builds.
* `update-translations` - extract translatable strings from all source files and update the .po files in the `locale` directory.

From the repository root, run `doc/rebuild-manual.sh` to refresh the prebuilt
manual. The build generates the context help lookup, the search index, and
`manual.qrc` from the Sphinx output. It checks that each generated target points
to a page and anchor in the built manual. A normal app build uses the prebuilt
files and does not need Sphinx.

## Dependencies
Building the docs requires additional dependencies:
- [Sphinx](http://sphinx-doc.org) 7.3 or later

Building the website requires:
- [the sphinx-bootstrap theme](https://pypi.org/project/sphinx-bootstrap-theme/)

Updating the translation templates requires:
- [the pygettext script shipped with Python](https://docs.python.org/3/library/gettext.html)
- [sphinx-intl](https://pypi.org/project/sphinx-intl/) with the `transifex` feature

## Adding new languages
* Add the new language to the `LANGUAGES` map at the top of `conf.py`
* Add the language to `MANUAL_LANGUAGES` and the `build-html` target in the Makefile
* Create a directory for the new language in `locale`
* Run `make update-translations` to create the translation files for the new language
