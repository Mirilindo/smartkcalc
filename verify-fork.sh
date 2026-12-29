#!/usr/bin/env bash
#
# SPDX-FileCopyrightText: 2026 mirilindo
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Verification pass over everything this fork changes on top of KCalc.
#
# It exists because the unit tests cannot see most of what goes wrong here. A unit test proves
# that KCalcButton restores the right label; it cannot prove that kcalc.cpp still calls the
# function that makes it so. Several bugs this fork shipped were exactly that shape -- correct
# machinery, wrong or missing call site -- and a grep is the only thing that catches them.
#
# So: autotests for behaviour, this script for the call sites, the build, the package and the
# metadata. Each check says what it guards, so a failure is actionable without archaeology.
#
# Usage:  ./verify-fork.sh [--quick]
#           --quick   skip the from-scratch build and the packaging dry run (seconds, not a minute)
#
# Exit code is the number of failed checks, 0 when everything passes.

set -u -o pipefail

readonly SRC_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
readonly WORK_DIR="$(mktemp -d)"
readonly APP_ID="io.github.mirilindo.smartkcalc"
trap 'rm -rf "$WORK_DIR"' EXIT

QUICK=0
[[ "${1:-}" == "--quick" ]] && QUICK=1

PASS=0
FAIL=0
SKIP=0

section() { printf '\n\033[1m== %s\033[0m\n' "$1"; }
ok()      { printf '  \033[32mok\033[0m    %s\n' "$1"; PASS=$((PASS + 1)); }
bad()     { printf '  \033[31mFAIL\033[0m  %s\n' "$1"; [[ -n "${2:-}" ]] && printf '        %s\n' "$2"; FAIL=$((FAIL + 1)); }
skip()    { printf '  \033[33mskip\033[0m  %s\n' "$1"; SKIP=$((SKIP + 1)); }

# expect_grep <pattern> <file> <what it proves> <what breaks without it>
expect_grep() {
    local pattern=$1 file=$2 what=$3 guards=$4
    if grep -qE "$pattern" "$SRC_DIR/$file"; then
        ok "$what"
    else
        bad "$what" "$guards"
    fi
}

# forbid_grep <pattern> <files...> -- fails if the pattern is found
forbid_grep() {
    local pattern=$1 what=$2 guards=$3
    shift 3
    local hits
    hits=$(cd "$SRC_DIR" && grep -nE "$pattern" "$@" 2>/dev/null || true)
    if [[ -z "$hits" ]]; then
        ok "$what"
    else
        bad "$what" "$guards"$'\n'"        $(echo "$hits" | head -3 | tr '\n' '|')"
    fi
}

# ---------------------------------------------------------------------------------------------
section "Safety: the upstream remote must stay unpushable"
# Not paranoia: the whole fork is a set of changes KDE would refuse, and the push URL was broken
# on purpose so the mistake is mechanically impossible rather than merely documented.
push_url=$(cd "$SRC_DIR" && git remote get-url --push upstream 2>/dev/null || echo "")
if [[ "$push_url" == *"DISABLED"* ]]; then
    ok "git push upstream is disabled ($push_url)"
elif [[ -z "$push_url" ]]; then
    # A skip here once hid a clone where KDE was still "origin" with a live push URL: on a
    # safety check, "could not tell" has to read as a failure.
    bad "no upstream remote configured" \
        "is KDE still named origin? git remote rename origin upstream && git remote set-url --push upstream DISABLED_no_push_to_kde"
else
    bad "git push upstream is LIVE: $push_url" "this fork must never be pushed to invent.kde.org"
fi

# ---------------------------------------------------------------------------------------------
section "Safety: what the public history carries"
# .git/ is not synchronised between machines, so identity and history are per clone: each one
# has to be checked where it is, before anything is pushed from it.
readonly PUBLIC_EMAIL="294908613+Mirilindo@users.noreply.github.com"
fork_base=$(cd "$SRC_DIR" && git merge-base HEAD upstream/master 2>/dev/null || echo "")
if [[ -z "$fork_base" ]]; then
    bad "cannot find where the fork starts (no upstream/master)" "git fetch upstream"
else
    # One exception: a fix cherry-picked from KDE (git cherry-pick -x) keeps its author, whose
    # address is already public there. The commit it names has to exist upstream, same author.
    foreign=$(cd "$SRC_DIR" && git log "$fork_base..HEAD" --format='%H %ae %ce' | while read -r commit author committer; do
        [[ "$committer" == "$PUBLIC_EMAIL" ]] || echo "$committer"
        [[ "$author" == "$PUBLIC_EMAIL" ]] && continue
        origin=$(git log -1 --format=%B "$commit" | sed -n 's/^(cherry picked from commit \([0-9a-f]\{40\}\))$/\1/p' | tail -1)
        if [[ -n "$origin" ]] && git merge-base --is-ancestor "$origin" upstream/master 2>/dev/null \
           && [[ "$(git log -1 --format=%ae "$origin")" == "$author" ]]; then
            continue
        fi
        echo "$author"
    done | sort -u)
    if [[ -z "$foreign" ]]; then
        ok "every fork commit is signed with the GitHub noreply address (KDE cherry-picks keep their author)"
    else
        bad "fork commits carry another address: $(echo "$foreign" | tr '\n' ' ')" \
            "an email in a pushed history is permanent; rewrite before pushing"
    fi
    if (cd "$SRC_DIR" && git log "$fork_base..HEAD" --format='%B' | grep -q '^Claude-Session:'); then
        bad "commit messages carry Claude-Session trailers" "they link to a private conversation"
    else
        ok "no Claude-Session trailer in the fork's commit messages"
    fi
    if (cd "$SRC_DIR" && git log "$fork_base..HEAD" --format='%h' -- CLAUDE.md | grep -q .); then
        bad "CLAUDE.md appears in the fork's history" "the development notes are private"
    else
        ok "CLAUDE.md is not in the fork's history"
    fi
fi

# ---------------------------------------------------------------------------------------------
section "Call sites the unit tests cannot reach"

expect_grep 'pbPeriod->addMode\(ModeNormal' kcalc.cpp \
    "the decimal key sets its NORMAL-mode label, not just its text" \
    "with setText() the label recorded by kcalc.ui ('.') wins, and one Ctrl press relabels the key for good"

expect_grep 'case QEvent::PaletteChange' kcalc.cpp \
    "the palette change that carries the NEW colours is handled" \
    "ApplicationPaletteChange alone arrives while palette() still returns the old colours: the dark scheme would never be detected"

expect_grep 'setTextColor\(' kcalc.cpp \
    "setColors() pushes a computed label colour into the keys" \
    "KCalcButton paints its own label, so the stylesheet's color: never reaches it and every label falls back to black"

expect_grep 'QSignalBlocker' kcalc_input_display.cpp \
    "the regrouping splice blocks its own signals" \
    "without it every regrouping keystroke runs a full parse and evaluation twice"

expect_grep 'InputGroupSeparator' kcalc_number_format.cpp \
    "the typed expression is grouped with the parser-safe separator" \
    "a locale separator in the input line is read as a decimal point: 1,234 becomes 1.234"

expect_grep 'for \(int i = 0; i < 16; \+\+i\)' kcalc.cpp \
    "the hex digits A-F take the digit colour" \
    "A-F fall back to a function-key tint, so digits of base 16 no longer read as digits"

expect_grep 'roleColor\(RoleFunction\)' kcalc.cpp \
    "the advanced keys are coloured by family" \
    "the science, statistics and numeral modes go back to one grey for the whole left pad"

expect_grep 'stringToTokenQueue\(rawInput' kcalc.cpp \
    "the input is parsed without its grouping spaces" \
    "the parser reads a grouping space as two adjacent numbers, which the engine multiplies: 12 345.6x3 gives 12 441.6"

forbid_grep 'QLocale\(\)\.groupSeparator\(\)' \
    "no raw locale group separator outside the formatter" \
    "it must go through displayGroupSeparator(), so the input path can never pick it up by accident" \
    kcalc.cpp kcalc_display.cpp kcalc_input_display.cpp

forbid_grep 'X-DocPath' \
    "the desktop file does not point at a manual" \
    "X-DocPath=kcalc/index.html sends Help to upstream's manual, which documents the keypad this fork changes" \
    "$APP_ID.desktop"

# ---------------------------------------------------------------------------------------------
section "Identity: the fork must not borrow KCalc's"

if grep -q "^Icon=$APP_ID$" "$SRC_DIR/$APP_ID.desktop"; then
    ok "the desktop file asks for the fork's own icon"
else
    bad "the desktop file does not ask for Icon=$APP_ID" \
        "a generic theme name makes SmartKCalc and KCalc indistinguishable in a launcher"
fi

# The window's app_id comes from the desktop file name, and KAboutData DERIVES it when it is
# not set -- from the homepage's domain reversed, which gave "com.github.smartkcalc": a name no
# .desktop carries, so the window was tied to no application at all (no icon, no pinning).
if grep -q "setDesktopFileName(QStringLiteral(\"$APP_ID\"))" "$SRC_DIR/kcalc.cpp"; then
    ok "the app declares its desktop file name (the window's app_id)"
else
    bad "kcalc.cpp does not call setDesktopFileName(\"$APP_ID\")" \
        "without it KAboutData derives one from the homepage domain and the app_id matches no .desktop"
fi

# The title bar icon is set in code, independently of the desktop file checked above.
if grep -q "setWindowIcon" "$SRC_DIR/kcalc.cpp" \
   && ! grep -q "QStringLiteral(\"accessories-calculator\")" "$SRC_DIR/kcalc.cpp"; then
    ok "the window icon is the fork's own, not the generic theme one"
else
    bad "kcalc.cpp still asks the theme for \"accessories-calculator\"" \
        "that is KCalc's icon: it put KCalc's logo in SmartKCalc's title bar"
fi

# Run straight from build/ on both machines, so the theme lookup often fails: the icon has to
# be carried in the binary too.
if grep -q "icons/io.github.mirilindo.smartkcalc" "$SRC_DIR/kcalc.qrc"; then
    ok "the icon is embedded in the binary as a fallback"
else
    bad "kcalc.qrc does not embed the icon" \
        "QIcon::fromTheme() only finds it once installed; uninstalled runs would have no icon"
fi

if grep -q 'ecm_install_icons' "$SRC_DIR/CMakeLists.txt" && ! grep -q 'if *( *INSTALL_ICONS *)' "$SRC_DIR/CMakeLists.txt"; then
    ok "icons are installed unconditionally"
else
    bad "icon installation is still optional" \
        "no theme carries an application id, so an optional install means no icon at all"
fi

# GTK recognises an SVG by its first bytes only: a comment before <svg> hid the icon from rofi.
if head -c 200 "$SRC_DIR/icons/sc-apps-$APP_ID.svg" | grep -q '<svg'; then
    ok "the SVG icon starts with <svg>, where GTK looks for it"
else
    bad "the SVG icon does not start with <svg>" "GTK applications (rofi) cannot load it; move the comment inside <svg>"
fi

# The PNGs are rendered from the SVG. A hand-edited one drifts silently, and only shows up at
# the size nobody looked at.
if command -v rsvg-convert >/dev/null 2>&1; then
    svg="$SRC_DIR/icons/sc-apps-$APP_ID.svg"
    drift=""
    for size in 16 22 32 48 64 128 256; do
        png="$SRC_DIR/icons/${size}-apps-$APP_ID.png"
        [[ -f "$png" ]] || { drift="$drift ${size}px:missing"; continue; }
        rsvg-convert -w "$size" -h "$size" "$svg" -o "$WORK_DIR/ref_$size.png"
        cmp -s "$png" "$WORK_DIR/ref_$size.png" || drift="$drift ${size}px"
    done
    if [[ -z "$drift" ]]; then
        ok "the 7 PNG icons match the SVG they are rendered from"
    else
        bad "icon PNGs differ from the SVG:$drift" "regenerate them, never edit a raster by hand"
    fi
else
    skip "rsvg-convert absent: cannot check the icons against their SVG"
fi

# ---------------------------------------------------------------------------------------------
section "Formatting"
if command -v clang-format >/dev/null 2>&1; then
    unformatted=""
    while IFS= read -r f; do
        [[ -f "$SRC_DIR/$f" ]] || continue
        clang-format --dry-run --Werror "$SRC_DIR/$f" >/dev/null 2>&1 || unformatted="$unformatted $f"
    done < <(cd "$SRC_DIR" && git ls-files '*.cpp' '*.h')
    if [[ -z "$unformatted" ]]; then
        ok "every source file matches .clang-format"
    else
        bad "not formatted:$unformatted" "run clang-format -i on them"
    fi
else
    skip "clang-format absent"
fi

# ---------------------------------------------------------------------------------------------
section "Build and tests"
if [[ $QUICK -eq 1 ]]; then
    skip "from-scratch build (--quick)"
else
    build_log="$WORK_DIR/build.log"
    if cmake -S "$SRC_DIR" -B "$WORK_DIR/build" -G Ninja -DCMAKE_BUILD_TYPE=Release >"$WORK_DIR/cmake.log" 2>&1 \
       && cmake --build "$WORK_DIR/build" >"$build_log" 2>&1; then
        ok "clean build from scratch"
        warnings=$(grep -c "warning:" "$build_log" || true)
        if [[ "$warnings" -eq 0 ]]; then
            ok "no compiler warnings"
        else
            bad "$warnings compiler warnings" "$(grep -m3 'warning:' "$build_log")"
        fi
        if (cd "$WORK_DIR/build" && QT_QPA_PLATFORM=offscreen ctest --output-on-failure >"$WORK_DIR/ctest.log" 2>&1); then
            # ctest prints "100% tests passed, 0 tests failed out of 9" -- take the line, not a
            # sub-pattern: the leading "100%" defeats the obvious [0-9]+ anchor.
            ok "ctest: $(grep -E 'tests passed' "$WORK_DIR/ctest.log" | head -1 | tr -s ' ')"
        else
            bad "ctest failed" "$(grep -E 'FAILED|Failed' "$WORK_DIR/ctest.log" | head -3)"
        fi
    else
        bad "build failed" "$(tail -5 "$build_log" 2>/dev/null || tail -5 "$WORK_DIR/cmake.log")"
    fi
fi

# ---------------------------------------------------------------------------------------------
section "Package: must coexist with the official KCalc"
if [[ $QUICK -eq 1 || ! -d "$WORK_DIR/build" ]]; then
    skip "install dry run (--quick or no build)"
else
    DESTDIR="$WORK_DIR/destdir" cmake --install "$WORK_DIR/build" >/dev/null 2>&1
    conflicts=""
    while IFS= read -r f; do
        owner=$(pacman -Qqo "$f" 2>/dev/null || true)
        # An installed copy of the fork owns these very files: an upgrade, not a conflict.
        [[ -n "$owner" && "$owner" != smartkcalc && "$owner" != smartkcalc-git ]] && conflicts="$conflicts\n        $f <- $owner"
    done < <(find "$WORK_DIR/destdir" \( -type f -o -type l \) | sed "s|$WORK_DIR/destdir||")
    if [[ -z "$conflicts" ]]; then
        ok "$(find "$WORK_DIR/destdir" \( -type f -o -type l \) | wc -l) installed files, none owned by another package"
    else
        bad "file conflicts with installed packages" "$(printf "$conflicts")"
    fi

    desktop="$WORK_DIR/destdir/usr/share/applications/$APP_ID.desktop"
    if command -v desktop-file-validate >/dev/null 2>&1; then
        if out=$(desktop-file-validate "$desktop" 2>&1) && [[ -z "$out" ]]; then
            ok "desktop-file-validate clean"
        else
            bad "desktop file invalid" "$out"
        fi
    else
        skip "desktop-file-validate absent"
    fi

    appdata="$WORK_DIR/destdir/usr/share/metainfo/$APP_ID.appdata.xml"
    if command -v appstreamcli >/dev/null 2>&1; then
        out=$(appstreamcli validate "$appdata" 2>&1 || true)
        # url-not-reachable is expected until the repository is public, and is not a defect.
        real=$(echo "$out" | grep -E '^[EW]:' | grep -v 'url-not-reachable' || true)
        if [[ -z "$real" ]]; then
            ok "appstream valid (only the expected unreachable-URL warnings)"
        else
            bad "appstream issues" "$real"
        fi
    else
        skip "appstreamcli absent"
    fi
fi

# ---------------------------------------------------------------------------------------------
section "Inventory of what differs from upstream KCalc"
if (cd "$SRC_DIR" && git rev-parse --verify -q refs/remotes/upstream/master >/dev/null); then
    base=$(cd "$SRC_DIR" && git merge-base HEAD refs/remotes/upstream/master)
    printf '  base: %s\n' "$(cd "$SRC_DIR" && git log -1 --format='%h %ad' --date=short "$base")"
    (cd "$SRC_DIR" && git diff --stat "$base"..HEAD | tail -25 | sed 's/^/  /')
    ok "diff against upstream computed"
else
    skip "no refs/remotes/upstream/master: run git fetch upstream"
fi

# ---------------------------------------------------------------------------------------------
printf '\n\033[1m== Summary ==\033[0m\n'
printf '  %d passed, %d failed, %d skipped\n' "$PASS" "$FAIL" "$SKIP"
exit "$FAIL"
