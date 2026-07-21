<!--
- SPDX-FileCopyrightText: None
- SPDX-License-Identifier: CC0-1.0
-->

# <img src="logo.png" width="40"/> SmartKCalc

Community fork of [KCalc](https://apps.kde.org/kcalc) (KDE's scientific calculator), with:

- A rearranged Simple mode keypad (parentheses, clear, and result keys moved for a more
  familiar layout; consistent column and row spacing).
- Buttons color-coded by role (clear/result, operators, basic functions, advanced/scientific
  functions), each color independently configurable in Settings > Colors.

All calculator functionality (arithmetic, trigonometry, logic operations, statistics, numeral
systems) is unchanged from upstream KCalc. See [CLAUDE.md](CLAUDE.md) for the detailed list of
changes and the reasoning behind them.

## Build

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/bin/smartkcalc
```

## Credits

SmartKCalc is a fork of KCalc, licensed GPL-2.0-or-later like the original. All credit for the
calculator engine, scientific/statistical/logic functionality, and translations goes to the
KCalc authors and the KDE community — see the in-app "About" dialog for the full author list.
The keypad layout and color scheme in this fork are by [mirilindo](https://github.com/mirilindo).

## Links
* [Code repository](https://github.com/mirilindo/smartkcalc)
* [Issues](https://github.com/mirilindo/smartkcalc/issues)
* [Upstream KCalc](https://apps.kde.org/kcalc) / [upstream repository](https://invent.kde.org/utilities/kcalc)
