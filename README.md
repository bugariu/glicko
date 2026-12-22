glicko
======

About
-----
glicko is a header-only C++23 implementation of the Glicko-2 rating system
by Mark E. Glickman [1]. It follows the steps of the paper "Example of the
Glicko-2 system" in its revision of March 22, 2022 [2].

Ratings are given and returned on the Glicko scale (a new player starts at
1500 with a rating deviation of 350 [2]); the library converts them to the
Glicko-2 scale internally.

Usage
-----
```cpp
#include "glicko.h"

glicko::Glicko<int> system{0.06, 0.5};  // default volatility, system constant tau
system.createPlayer(1);                 // 1500 ± 350
system.createPlayer(2, 1400, 30, 0.06); // own rating, deviation and volatility
system.addGame(1, 2, glicko::GameResult::Player1);
system.computeRatings();                // ends the rating period
double rating = system.getRating(1);
```

The player ID type is a template parameter: any copyable type with
`operator<` and `operator==` (e.g. `int`, `std::string`).

Errors throw `glicko::GlickoException`: a duplicate or unknown player, a
game of a player against itself, a tau or volatility not greater than 0, or
a negative rating deviation.

Glickman calls a tau between 0.3 and 1.2 reasonable [2]. With a large tau and
very improbable results, the algorithm itself can drive a player's
volatility to huge values within a few rating periods (in tests up to
10^7), until the computation yields no finite numbers. `computeRatings()`
then throws, changes no player and keeps the games of the period.

Players can also raise their volatility on purpose by alternating very
strong and very weak results ("farming" volatility), so that later wins
count for more; this was exploited in Pokémon Go [3]. This library does not
guard against it.

Requirements
------------
- CMake 3.28 or newer
- a C++23 compiler (tested with GCC 15 and Clang 21)
- optional: Doxygen (and Graphviz `dot`) for the API documentation

Building
--------
```sh
cmake -S . -B build -G Ninja
cmake --build build
./build/glicko_demo
ctest --test-dir build --output-on-failure
```

`ctest` runs the unit tests in `test/`; they need no test framework.

Compiler warnings break the build; pass `--compile-no-warning-as-error` to
`cmake` to turn that off.

The API documentation is built with `cmake --build build --target doc` and
lands in `build/html/index.html`. Undocumented code fails this target.

Using the library
-----------------
The CMake target `glicko::glicko` carries the include paths and the C++23
requirement:

```cmake
add_subdirectory(glicko)
target_link_libraries(my_app PRIVATE glicko::glicko)
```

Development
-----------
Development follows [GitHub flow](https://docs.github.com/en/get-started/using-github/github-flow):
`master` is the only long-lived branch; every change is made on a short-lived
branch, merged into `master` by pull request, and the branch is deleted
afterwards. Releases are tagged on `master` with the version number
(e.g. `0.3.2`).

References
----------
1. Mark E. Glickman: *Welcome to Glicko ratings* (web page).
   <https://www.glicko.net/glicko.html>
2. Mark E. Glickman: *Example of the Glicko-2 system*. Boston University,
   revised March 22, 2022. <https://www.glicko.net/glicko/glicko2.pdf>
3. Aram Ebtekar, Paul Liu: *An Elo-like System for Massive Multiplayer
   Competitions*. arXiv:2101.00400, 2021, sections 1 and 5.1.
   <https://arxiv.org/abs/2101.00400>

License
-------
GNU General Public License, version 2 or (at your option) any later version.
The full text is in `LICENSE.md`.
