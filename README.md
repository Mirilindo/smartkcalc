<!--
- SPDX-FileCopyrightText: None
- SPDX-License-Identifier: CC0-1.0
-->

# <img src="logo.png" width="40"/> SmartKCalc

Community fork of [KCalc](https://apps.kde.org/kcalc), KDE's scientific calculator, reworked so
that no key has to be hunted for.

![SmartKCalc in light and dark schemes](screenshot.png)

## What is different

**A keypad you read instead of search.** Keys are coloured by role, on four tiers, and the tier
is carried by two independent signals: *brightness* says how much a key belongs to the number
field, *hue* says what the key does.

| | | |
|---|---|---|
| **Actions** | `AC` `C` `=` | the only saturated keys — and clear is never the same colour as equals |
| **Numbers** | digits, decimal separator | the brightest surface and the largest mass |
| **Operators** | `+` `−` `×` `÷` | one single hue, so they are found as a group |
| **Everything else** | functions, memory, statistics, logic | the quietest keys: a soft tint per family, with a shade of its own for trigonometry, logarithms, powers, `i` and statistics data entry |

In base 16 the hex digits `A`–`F` wear the digit colour, since that is what they are.
Every role stays independently configurable in *Settings → Colours*, and a
colour you pick is kept in both light and dark schemes.

**Light and dark, following the desktop.** The scheme is read from the palette the window is
actually painted with, so it is right whether or not the desktop announces a preference, and it
follows a theme change while the application is running. Each key's label colour is computed
from the contrast of its own fill, so a colour picked by hand stays readable either way.

**Thousands grouped while you type,** not only in the result — `1234567` becomes `1 234 567` as
it is entered, for every number in the expression, leaving decimals and exponents alone. The
result follows `LC_NUMERIC`, so it reads `1,234,567.89` in an en_US locale and `1 234 567,89`
in a French one. In Science mode it follows the SI instead, with groups of three on *both* sides
of the decimal marker: `1 234 567.891 234`.

**A display that says what is set.** It is dark in both schemes, and it is where the angle unit
and the numeral system are chosen. In numeral system mode it also shows the value in the other
bases. It keeps the same size from one mode to the next. After `=`, the result stays on display,
below the calculation it comes from.

**Keys that tell their state.** `Shift` lights up while it is on, and `Hyp` lights up together with
the keys it acts on. The `)` key shows how many parentheses are still open.
`MR` and `MC` are greyed out while the memory is empty. Clicking the result copies it.

**A rearranged Simple keypad:** parentheses, clear and result keys placed for a more familiar
reach, and consistent column and row spacing.

**Corrected calculations.** The calculator engine is the one of KCalc, with fixes: more digits
are kept than the display shows, a calculation goes on from the exact result after `=`, and powers,
percentages and the numeral systems follow the usual conventions. The
[release notes](https://github.com/Mirilindo/smartkcalc/releases) give the details.

Everything else is upstream KCalc.

## Install

```bash
cd packaging && makepkg -si     # Arch-based distributions
```

Or build it in place:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/bin/smartkcalc
```

Runtime dependencies: `qt6-base`, `kcoreaddons`, `kcrash`, `kcolorscheme`, `kconfig`,
`kconfigwidgets`, `kguiaddons`, `ki18n`, `kiconthemes`, `knotifications`, `kxmlgui`, `gmp`,
`mpfr`, `libmpc`. To build you also need `cmake`, `ninja`, `extra-cmake-modules`, `kdoctools`
and `qt6-tools`.

SmartKCalc installs alongside an existing KCalc without conflicting with it: different binary
name, different application id, and its own `smartkcalcrc` configuration file.

## Credits

SmartKCalc is a fork of KCalc, licensed GPL-2.0-or-later like the original. All credit for the
calculator engine, the scientific, statistical and logic functionality, and the translations
goes to the KCalc authors and the KDE community — see the in-app *About* dialog for the full
author list. The keypad layout and the colour work in this fork are by
[mirilindo](https://github.com/mirilindo).

KDE® is a registered trademark of KDE e.V. SmartKCalc is an independent project, not affiliated
with or endorsed by KDE.

## Links

* [Code repository](https://github.com/mirilindo/smartkcalc)
* [Issues](https://github.com/mirilindo/smartkcalc/issues)
* [Upstream KCalc](https://apps.kde.org/kcalc) · [upstream repository](https://invent.kde.org/utilities/kcalc)
