# O05 — Kompakcja i skan prefiksowy

Potok: maska 0/1, skan prefiksowy, przeniesienie zachowanych rekordów do zwartej tablicy. Kolejność zachowanych elementów zostaje.

Stan:

| Część | Stan |
| --- | --- |
| Opis prostymi słowami | [docs/opis.md](docs/opis.md) |
| Plan (szczegóły) | [docs/plan.md](docs/plan.md) |
| Wersja referencyjna (sekwencyjna) | gotowa |
| Wersja OpenMP | gotowa |
| Wersja MPI | gotowa |
| CUDA, pomiary, raport | opisane w planie, jeszcze bez kodu |

Referencja filtruje `int32_t` predykatem przedziału domkniętego `[lo, hi]`. Zwraca liczbę dopasowań i tablicę wynikową. Liczy osobno czas maski, skanu i scattera. Alokacja jest poza pomiarem.

## Budowanie

Windows, Visual Studio:

```powershell
.\build.ps1
```

Linux albo macOS:

```bash
make test
```

CMake:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/compact_ref
```

Do budowania CMake wymagany jest OpenMP. Po wykryciu MPI CMake dodaje również target `compact_mpi`; bez MPI pozostałe targety nadal się budują. Warianty równoległe uruchomisz tak:

```bash
./build/compact_omp
mpiexec -n 4 ./build/compact_mpi
```

W PowerShellu, przy generatorze Visual Studio, zainstaluj MS-MPI Runtime i SDK, a następnie zbuduj i uruchom MPI osobno:

```powershell
cmake -S . -B build
cmake --build build --config Release --target compact_mpi
mpiexec -n 4 .\build\Release\compact_mpi.exe
```

Uruchamianie pozostałych programów nie wymaga `mpiexec`: `.\build\Release\compact_ref.exe` i `.\build\Release\compact_omp.exe`. Szczegóły instalacji MPI opisano w [opisie projektu](docs/opis.md#budowanie-i-uruchamianie-mpi-w-windows).
W `compact_mpi` pełne wejście i wynik znajdują się na randze 0; rozmiar danych jest ograniczony do `INT_MAX` z powodu liczników `MPI_Scatterv`/`MPI_Gatherv`.
