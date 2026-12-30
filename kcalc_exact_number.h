/*
    SPDX-FileCopyrightText: 2026 mirilindo
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include "knumber.h"

// A number of the input line that stands for more digits than it shows: a result, or the memory.
// The positions are those of its first digit, and of what follows the last one, without the
// digit grouping (see KCalcNumberFormatter::stripGrouping()).
struct KCalcExactNumber {
    int start;
    int end;
    KNumber value;
};
