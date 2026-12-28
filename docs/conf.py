import os

project = "BlueEmulator"
copyright = "2026, BlueEmulator"
author = "BlueEmulator"
release = "1.0.0"
language = "es"

extensions = [
    "breathe",
    "myst_parser",
    "sphinx_design",
    "sphinxcontrib.mermaid",
]

breathe_projects = {
    "BlueEmulator": os.path.join(os.path.dirname(__file__), "doxygen", "xml"),
}
breathe_default_project = "BlueEmulator"
breathe_default_members = ("members",)

myst_enable_extensions = [
    "colon_fence",
]
myst_fence_as_directive = ["mermaid"]

templates_path = ["_templates"]
exclude_patterns = ["_build", "doxygen", ".venv", "architecture.md", "Thumbs.db", ".DS_Store"]

html_theme = "furo"
html_title = "BlueEmulator"
html_logo = "../assets/icon.png"
html_favicon = "../assets/icon.ico"
html_static_path = ["_static"]
html_css_files = ["blue_theme.css"]
html_js_files = ["lightbox.js"]

html_theme_options = {
    "sidebar_hide_name": False,
    "navigation_with_keys": True,
    "light_css_variables": {
        "color-brand-primary": "#0A6C9D",
        "color-brand-content": "#0A6C9D",
        "color-sidebar-brand-text": "#0A6C9D",
        "sd-color-primary": "#0A6C9D",
        "sd-color-card-border-hover": "#0A6C9D",
    },
    "dark_css_variables": {
        "color-background-primary": "#111318",
        "color-background-secondary": "#151921",
        "color-background-hover": "#1D2430",
        "color-background-border": "#263242",
        "color-brand-primary": "#BFEAFF",
        "color-brand-content": "#BFEAFF",
        "color-sidebar-brand-text": "#BFEAFF",
        "color-foreground-primary": "#EAF4FC",
        "color-foreground-secondary": "#A8BDCE",
        "sd-color-primary": "#BFEAFF",
        "sd-color-card-background": "#151A23",
        "sd-color-card-border": "#263242",
        "sd-color-card-border-hover": "#BFEAFF",
    },
}
