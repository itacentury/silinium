# Host-Menü an die Ausgabeauflösung anpassen

## Context
Das Host-Menü (Panel, Modals, Overlay-Bar, Status) in `src/host_menu_ui.c` zeichnet über
`R_AddCmdDrawStretchPic` / `R_AddCmdDrawText` direkt in **echten Pixeln des Framebuffers**.
Alle Layout-Konstanten (`PANEL_CENTER_X 650`, `PANEL_TOP 200`, `BAR_X/Y 16`, Zeilenhöhen,
Text-Scales, `SMALL_TEXT_PX` …) sind für 1280x720 abgestimmt. Bei 1080p ist der Buffer
1920x1080: das Menü wird 1/3 kleiner und sitzt links-oben statt mittig. Ziel: dasselbe Bild
wie bei 720p, nur proportional skaliert.

## Ansatz: 720p als virtueller Layout-Raum, eine Transformation an den zwei Zeichenstellen
Das gesamte Layout bleibt in "720p-Einheiten". Nur die zwei Stellen, die wirklich zeichnen,
rechnen in echte Pixel um – damit fasst man keine der ~3000 Zeilen Layoutcode an:

- `draw_shader` (`src/host_menu_ui.c`): Clipping gegen das Reveal-Band weiterhin in
  Layout-Einheiten, danach `R_AddCmdDrawStretchPic(x*sx, top*sy, w*sx, (bottom-top)*sy, ...)`.
- `draw_text_font` (`src/host_menu_ui.c`):
  `R_AddCmdDrawText(text, ..., x*sx, y*sy, scale*sx, scale*sy, ...)` – die Funktion hat
  getrennte xScale/yScale, also funktioniert auch ein nicht-16:9-Buffer.
- Textbreiten/-höhen (`text_width_font`, `fontHeight`, `small_scale`, `text_baseline`)
  bleiben **unverändert**: `R_TextWidth * scale` ist bereits in Layout-Einheiten, weil die
  Pixel-Skalierung erst beim Zeichnen dazukommt.
- `sx = width / 1280`, `sy = height / 720` als file-static `float`s (Default 1), Konstanten
  `LAYOUT_WIDTH 1280.0f` / `LAYOUT_HEIGHT 720.0f` neben den Panel-Konstanten; Kommentar dort
  anpassen ("in 1280x720 layout units, scaled to the display in draw_shader/draw_text_font").

## Auflösung ermitteln: PS3 SDK (cellSysutil)
`sysutil/sysutil_sysparam.h`:
`cellVideoOutGetState(CELL_VIDEO_OUT_PRIMARY, 0, &state)` →
`cellVideoOutGetResolution(state.displayMode.resolutionId, &res)` → `res.width/height`.

- Die Game-Imports enthalten `cellVideoOutGetState` nicht (nur Configure, GetDeviceInfo,
  GetResolutionAvailability, …), also das Modul gegen `-lsysutil_stub` linken:
  `LDLIBS` in `build.sh` und `PPU_PRX_LDLIBS` im `Makefile`.
  (libsysutil ist vom Spiel bereits geladen; der Stub kostet nur ein paar Bytes, keine
  64-KB-Seite.)
- Einmal abfragen beim ersten Draw (dort, wo `font`/`whiteMaterial` registriert werden), in
  einer kleinen Funktion z. B. `init_display_scale()`. Fehler oder 0-Werte → bei 1/1
  bleiben + `T5WARNING`. Erfolg → `T5INFO "Display %dx%d"` loggen.
- MP-only, weil das Host-Menü MP-only ist; keine neuen Offsets nötig.

## Offenes Risiko (auf der Konsole prüfen)
Die Video-Out-Auflösung ist nicht zwingend die Größe des Buffers, in den das Spiel die 2D-UI
zeichnet (manche PS3-Spiele nutzen bei 1080p z. B. 1280x1080 oder 960x1080 mit
Hardware-Upscale). Durch getrennte sx/sy und den Log sieht man das sofort: wenn das Menü bei
1080p verzerrt/verschoben ist, die echte Buffergröße per RE holen (Aufrufer von
`cellGcmSetDisplayBuffer`, Stub `0x8C5090` laut bo1-re `imports.csv`; width/height sind dessen
Parameter 4/5) und statt cellVideoOut diesen Global lesen (`T5_...` in `offsets.h`, als
"unverified" markiert).

## Dateien
- `src/host_menu_ui.c`: `sx`/`sy`, `init_display_scale()`, Umrechnung in `draw_shader` und
  `draw_text_font`, Kommentar an den Layout-Konstanten.
- `build.sh`, `Makefile`: `-lsysutil_stub`.
- `CLAUDE.md` und `docs/code-style.md`: gelinkte Libs um `-lsysutil_stub` ergänzen.

## Verifikation
1. `./build.sh format` und `./build.sh release` (bauen ohne Fehler, keine neue 64-KB-Seite:
   Segmentgrößen vorher/nachher vergleichen).
2. Konsole, PS3 auf 720p: Log zeigt `1280x720`, Menü sieht unverändert aus.
3. Konsole, PS3 auf 1080p: Log zeigt `1920x1080`, Panel mittig, gleiche Proportionen wie 720p;
   Overlay-Bar oben links mit gleichem Abstand; Modals, Animationen (Open, Tab-Wechsel,
   Resize, Reveal-Clipping) prüfen.
4. Falls vorhanden 576p/480p (4:3) testen: Menü gestreckt aber vollständig im Bild.
5. Kein Libvoice-ENOMEM (`0x80010004`) im Log beim Matchstart.
