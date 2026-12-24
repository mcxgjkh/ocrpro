# Design handoff

Use this folder as a drop-in `docs/design/` package in `mcxgjkh/ocrpro`.

- `mobile.html`: self-contained Android/mobile prototype, 12 switchable screens.
- `desktop.html`: self-contained Windows/desktop prototype, 3-column 1440 × 900 workbench.
- `design-tokens.json`: shared token values for Android Compose and Windows XAML.
- `DESIGN_NOTES.md`: interaction specification, feature disposition, and native mapping notes.

Recommended implementation order:

1. Implement shared semantic colors, typography, spacing and radii from `design-tokens.json`.
2. Implement navigation and screen structure (mobile stack + top-level tabs; desktop three-column grid).
3. Connect existing OCR/model/export state to the visual components without changing engine or ODM behavior.
4. Wire state and failure paths, particularly low-confidence confirmation, autosave failure, partial task cancellation, model license gating and export completion.
5. Verify actual Android device sizes and Windows desktop scaling after native integration.

The HTML prototypes intentionally use representative sample content and do not connect to the native engine.
