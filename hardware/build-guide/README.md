# Ridgeline reader build guide

Step-by-step build instructions for the dirt bike glucose reader (Heltec Vision Master E290 in the printed case), with colour-coded wiring diagrams.

Open [`index.html`](index.html) in any browser. It is one self-contained file (inline SVG, no external assets), so it also works offline and prints cleanly.

It covers, in build order: parts, tools, wiring (overall, power and battery, hold-up, display, button and battery sense), assembly into the case, flashing, first power-on checks and troubleshooting.

Every pin and part comes from [`firmware/dirtbike-reader/src/board.h`](../../firmware/dirtbike-reader/src/board.h), [`hardware/holdup/README.md`](../holdup/README.md) and [`hardware/enclosure/README.md`](../enclosure/README.md). Where those files do not say (a wire gauge, a header pin), the guide marks it **CONFIRM**. If you change a pin in `board.h` or a part in those READMEs, update the guide too.
