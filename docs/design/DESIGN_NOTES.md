# OCR Pro · Fieldnote UI refresh

> Deliverables: `mobile.html` + `desktop.html` are self-contained interactive HTML prototypes. `design-tokens.json` is the cross-platform source of truth for colors, spacing, typography, radii, layout, iconography and motion.

## 1. Design direction

**Fieldnote — calm paper surfaces + pine-green actions.** The redesign intentionally replaces Graphite Editorial rather than extending its palette. The interface should feel like a precise writing tool, not a generic AI dashboard: warm neutral canvas, clean white work surfaces, restrained green for primary actions, and warm amber only for machine uncertainty or caution.

- **Hierarchy:** document name → page context → editing content → secondary actions.
- **Color semantics:** green = action/confirmed/installed; amber = low confidence or caution; red = error only. Do not use low-confidence yellow for selected rows.
- **Brand typography:** keep a restrained editorial serif only for the `OCR Pro` wordmark. Use the system sans family for controls and content. Prefer the repository's existing Source Serif 4 font if it remains bundled; fall back to Georgia / Iowan Old Style. UI fallback: Segoe UI Variable (Windows), Roboto / Noto Sans SC (Android).
- **Density:** mobile is one task per screen with a bottom tab bar only on top-level destinations. Desktop is a three-column workbench: library/navigation, page preview, text inspector.

## 2. Prototype pages and flows

### Mobile · 390 × 844 dp

The `画面` selector above the device is a prototype navigator. The three primary tabs remain **文档 / 模型 / 设置**. Detail screens are pushed over the tab root and expose a back affordance.

| Screen | Main purpose | Key interaction |
|---|---|---|
| 01 首页 | One clear start action and recent work | Import → source picker |
| 02 全部文档 | Filter and select local documents | Select rows; search; bulk action state |
| 03 搜索 | Search names and recognized text | Live filter and recent keyword chips |
| 04 导入来源 | Camera, photos, PDF, file browser | File-picker stubs route to import confirmation |
| 05 导入确认 | Review selected files and recognition settings | Remove item; choose language/model/mode; start |
| 06 识别任务 | Per-file/per-page progress and errors | Background continue; cancel confirmation; logs |
| 07 编辑器·文本 | Edit recognized text and review uncertain spans | Inline text editing; confirm low confidence; locate source |
| 08 编辑器·原图 | Original image with recognition boxes | Page strip, zoom affordance, source-to-text mapping cue |
| 09 页面总览 | Navigate multi-page documents | Select page; return to editor; export |
| 10 模型中心 | Current model, installed/optional models, imports | Install/download/import/switch affordances; license dialog |
| 11 设置 | Appearance, offline-first, autosave, diagnostics | Theme toggle; local diagnostics/about/license dialogs |
| 12 导出成功 | File destination, open/share and return | Open/share stubs; return to editor |

Export settings use a mobile bottom sheet from the editor rather than another full navigation destination. About, diagnostics, model-license and cancel-task confirmations are dialogs over the current screen.

### Desktop · 1440 × 900 px

The desktop app stays a genuine three-column workbench rather than stretching a phone layout:

- **Left (252 px):** library navigation, live search, recent document list and current model readiness.
- **Center (flexible):** welcome empty state, page preview, page overview, model center or settings. Page preview owns zoom and paging.
- **Right (380 px):** contextual inspector. In the editor it becomes the text-editing surface with confidence review; elsewhere it shows contextual help/privacy/workflow guidance.
- **Top bar (64 px):** open/import/batch/save/overview/undo/redo/confirm/export/model/theme actions.

At narrower widths, the inspector collapses before the library; below tablet width the library collapses to a compact navigation state. The prototype demonstrates the full desktop canvas and responsive fallback, not native window chrome.

## 3. Important interaction rules

1. **Import:** use one source chooser for camera, multi-image, PDF and system file picker. Do not present four equally prominent import paths on the home screen.
2. **Recognition:** show progress at both file and page level. Keep completed pages if a task is canceled or partially fails; provide retry and local diagnostics.
3. **Editor:** page strip is horizontally scrollable and stable by page identity, not display index. Page overview is the escape hatch for large documents. Text/original/overview are explicit modes of the same document context.
4. **Confidence:** machine low-confidence highlighting is yellow and has an explicit “确认” action. User-created highlight/markup must remain a separate data type. Confirmation removes the machine warning without overwriting the original recognition text.
5. **Source mapping:** selecting a text block can locate its source region; selecting a source detection box can return to the matching text. Keep source coordinates and zoom state independent of text editing.
6. **Saving:** always expose `保存中 / 已保存 / 保存失败`. Failed saves must retain the current editor state and offer retry; do not close the document silently.
7. **Export:** mobile uses a bottom sheet, desktop a dialog/flyout. Keep the three existing export intents distinct: editable DOCX, text PDF and source-faithful searchable PDF. Report success only after the destination write completes. Offer Open / Share / Back after success.
8. **Models:** distinguish installed, current, optional, downloading, failed-checksum and unavailable-by-license states. Never hide the reason a model cannot be selected.
9. **Privacy:** show offline-first/local processing as a concise status, not a large explanatory paragraph on every page. Diagnostic logs remain local and require a deliberate copy/share action.
10. **Keyboard:** retain Ctrl+O, Ctrl+S, Ctrl+Z, Ctrl+Y, Ctrl+F, Ctrl+E, Esc and PageUp/PageDown on desktop. Focus order must follow the three-column reading order.

## 4. What to keep, change, consolidate or retire

### Keep (capabilities are important)

- Image, camera and PDF input, including batch import.
- Per-page recognition progress, background continuation and cancellation.
- Chinese / English / mixed-language model selection and model installation/import/download.
- Editable recognized text, original-image view, page thumbnails/overview, source-region mapping, zoom and pan.
- Yellow low-confidence review, explicit confirmation, original recognition text preservation, undo/redo and autosave.
- Editable DOCX, text PDF and source-faithful searchable PDF export, plus open/share after success.
- Local-only diagnostic logs, privacy-first defaults, about and third-party/model license information.

### Change (same capability, clearer experience)

- Replace the home screen's competing large CTA + four equal tiles with one dominant **导入文档** action and a smaller source chooser. Camera/gallery/PDF remain available inside the chooser.
- Consolidate import entry points into the same staged flow: source → file review → recognition configuration → task.
- Put document search within the library and keep a dedicated search screen for full-text search; do not duplicate permanent search actions across every page.
- Keep mobile editor navigation in one consistent page context: horizontal page strip + Text / Original / Overview modes. Do not let many thumbnails squeeze the text canvas.
- Present export formats as explicit options with a destination step; do not expose export as a bare toolbar action with unclear output behavior.
- Group settings by Appearance, Recognition & Storage, Support. Keep advanced logs and license text one level deeper.
- In model center, show current model first, then grouped installed and optional models; every card needs language, version, size/source, license state and install status.
- On Windows, reserve the right column for editing and confidence review; use the center for source preview. Keep library/search on the left.

### Retire from the UI (not from the engine)

- Retire duplicate/competing launch tiles that lead to separate flows for image, camera and PDF; they become source choices in one import step.
- Retire long, static explanatory copy from primary screens; move detailed explanations to contextual help, model cards and dialogs.
- Retire decorative dashboard metrics or fake “AI” badges that do not correspond to measurable local state.
- Retire any export success message that appears before the SAF/file write has actually completed.
- Do **not** remove OCR engines, model formats, export formats, diagnostics, or license controls merely to simplify the interface.

## 5. Icon, font and motion decisions

- **Icons:** Lucide-style 1.8 px outline strokes, rounded joins, mostly 14–22 px. Use filled/solid icons only for selected states if needed. The prototypes use inline SVG symbols, so no icon CDN or font package is required.
- **Font:** `Source Serif 4` only for the wordmark; it is already referenced by the current Stage 6 design report. System sans for all UI. Android fallback: Roboto / Noto Sans SC. Windows fallback: Segoe UI Variable / Segoe UI / Microsoft YaHei UI. The HTML does not download fonts, so it opens offline; if Source Serif 4 is not installed, the browser uses a serif fallback.
- **Motion:** 140 ms for icon/button feedback, 180 ms for page changes, 220 ms for sheets/dialogs. Use opacity + 4–8 px translation, never large spring/bounce motion. Honor reduced-motion preferences in native implementation.

## 6. State coverage

Both prototypes expose global selectors for **light/dark**, **normal**, **empty**, **loading**, **error**, **selected item** and **model not installed**. The state selector is for review/demo; it does not imply the underlying OCR engine is running. Specific states are illustrated in document lists, model cards, task progress and dialogs. Mobile additionally includes a failed document-library load state and task cancellation confirmation.

## 7. Native implementation mapping

- **Compose:** map color tokens to `ColorScheme` + semantic extension properties (`lowConfidence`, `warm`, `success`); use continuous/smooth corner shapes only where the device implementation supports them, but preserve the stated radii. Use `WindowSizeClass`, `LazyRow` for page strip, `LazyVerticalGrid` for overview, `ModalBottomSheet` for export, and a single navigation back stack for details/dialogs.
- **WinUI 3 / XAML:** map tokens to `ThemeDictionaries`; use `Grid` columns `252px / * / 380px` with `GridSplitter`; keep the middle source preview scroll/zoom container and right text editor independent. Use `InfoBar`/inline status for task and save failures, `ContentDialog` for about/license/diagnostics and a `MenuFlyout` or `ContentDialog` for export.
- **Shared rule:** token semantics and interaction states should match across platforms; exact control geometry can adapt to platform conventions.

## 8. Prototype limits

These HTML files are visual/interaction prototypes only. File pickers are browser stubs; OCR recognition, model downloads, SAF export, native system share, autosave persistence and real diagnostics are not connected. Sample document text, progress percentages and model states are demonstration data. The prototypes intentionally contain no external CDN dependencies and can be opened directly from disk.
