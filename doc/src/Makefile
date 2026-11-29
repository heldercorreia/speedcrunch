SPHINX_BUILD := sphinx-build
SPHINX_INTL := sphinx-intl
PYGETTEXT := pygettext3
PYTHON := python3
MANUAL_LANGUAGES := en_US

default: build-bundled

update-prebuilt-manual: build-bundled
	rm -rf ../build_html_embedded
	cp -r _build-bundled ../build_html_embedded

update-translations: locale/pot
	$(SPHINX_INTL) update
	$(SPHINX_INTL) update-txconfig-resources

build-html: \
	_build-html/en_US

build-bundled:
	rm -rf _build-bundled
	set -e; for lang in $(MANUAL_LANGUAGES); do \
		$(SPHINX_BUILD) -W -b scmanual -t sc_bundled_docs -D language=$$lang \
			-d _build-doctrees-bundled/$$lang . _build-bundled/$$lang; \
	done
	$(PYTHON) extensions/sc_manual_indexes.py _build-bundled $(MANUAL_LANGUAGES)

_build-html/%:
	$(SPHINX_BUILD) -b html -Dlanguage=$* . $@

locale/pot:
	$(SPHINX_BUILD) -b gettext . $@
	$(PYGETTEXT) -d extra-doc-strings -p $@ extensions/*.py

.PHONY: default update-prebuilt-manual update-translations build-bundled build-html
