#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DOCS_DIR="$ROOT_DIR/docs"

DOXYGEN_BIN=""
if command -v doxygen >/dev/null 2>&1; then
  DOXYGEN_BIN="$(command -v doxygen)"
elif [ -x "$ROOT_DIR/.tools/doxygen/bin/doxygen" ]; then
  DOXYGEN_BIN="$ROOT_DIR/.tools/doxygen/bin/doxygen"
else
  echo "ERROR: doxygen no encontrado en PATH ni en .tools/doxygen/bin/doxygen" >&2
  exit 1
fi

SPHINX_BIN=""
if [ -x "$DOCS_DIR/.venv/bin/sphinx-build" ]; then
  SPHINX_BIN="$DOCS_DIR/.venv/bin/sphinx-build"
elif command -v sphinx-build >/dev/null 2>&1; then
  SPHINX_BIN="$(command -v sphinx-build)"
else
  echo "ERROR: sphinx-build no encontrado (crea docs/.venv con sphinx, breathe y furo)" >&2
  exit 1
fi

echo "[1/2] Generando XML de Doxygen..."
(cd "$DOCS_DIR" && "$DOXYGEN_BIN" Doxyfile)

echo "[2/2] Generando HTML con Sphinx + Breathe..."
"$SPHINX_BIN" -W -b html "$DOCS_DIR" "$DOCS_DIR/_build/html"
touch "$DOCS_DIR/_build/html/.nojekyll"

echo "Documentacion lista en: $DOCS_DIR/_build/html/index.html"
