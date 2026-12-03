# Session log

## 2026-12-03 — day 0: survey

- Decision: fresh 6.18 port instead of forward-porting the 6.6 tree
  (reasons in `AGENTS.md`).
- Repo scaffolded from the astro-linux618 layout; base pinned to v6.18.58.
- Stock source `gemian/gemini-linux-kernel-3.18` partial-cloned to
  `~/Build/ref/gemini-linux-kernel-3.18` (`8cfe659`); board =
  `aeon6797_6m_n`.
- Mainline vs stock `mt6797.dtsi`: 25 of mainline's 26 addressed nodes
  match stock addresses; stock has 220 (`docs/hardware-map.md`).
- 6.6 delta inventoried (`docs/old-port-inventory.md`).
- Nothing read from or written to the device.
