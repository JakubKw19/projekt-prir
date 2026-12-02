#pragma once

#include "compact.hpp"

#include <mpi.h>

// Wersja MPI kompakcji. Pelne wejscie i bufory wyjsciowe sa wymagane tylko
// na randze 0; pozostale rangi przekazuja nullptr. Wynik globalny jest
// skladany na randze 0, a count jest zwracany na wszystkich rangach.
// n, lo i hi sa odczytywane na randze 0 i rozglaszane do pozostalych rang.
// Wszystkie rangi musza wywolac funkcje z tym samym komunikatorem.
uint32_t compact_mpi(
    const int32_t* in,
    size_t n,
    int32_t lo,
    int32_t hi,
    int32_t* out,
    uint8_t* mask,
    uint32_t* index,
    PhaseTimes* times,
    MPI_Comm comm
);
