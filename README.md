<picture>
  <source media="(prefers-color-scheme: dark)" srcset="logo/glicko-dark.svg">
  <img src="logo/glicko-light.svg" alt="glicko logo" width="360">
</picture>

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

Team games take two lists of players; the teams may differ in size:

```cpp
system.addTeamGame({1, 2}, {3, 4, 5}, glicko::GameResult::Player1);  // team 1 wins
```

Glicko-2 itself only knows games between two players. Team games are an
extension of this library, not part of Glickman's paper. It follows the idea of
Hua and Weng [4] to rate the team first and to share the result among its
players, but keeps the volatility of Glicko-2:

- The strength of a team is the average rating of its players; the larger team
  has no advantage.
- In a team of n players, each one contributes 1/n to the strength. The
  expected score includes the team mates, so a win beside strong partners
  counts less.
- The rating deviations of the opponents and of the team mates make a result
  count less.
- Teams of one player give the same result as a game between two players.

The results of a team do not show who contributed what: players who are only
ever seen together cannot be told apart, so the weaker ones are rated too
high. In simulations with known player strengths and changing teams the
ratings came out right. If the strengths of the players add up in the real
game instead of averaging, the order of the players was still right, but the
differences between them came out two to three times too large and the rating
deviation too small.

The player ID type is a template parameter: any copyable type with
`operator<` and `operator==` (e.g. `int`, `std::string`).

Errors throw `glicko::GlickoException`: a duplicate or unknown player, a
game of a player against itself, an empty team, a player who occurs more than
once in a team game, a tau or volatility not greater than 0, or a negative
rating deviation.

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

Open points are tracked as [issues on GitHub](https://github.com/bugariu/glicko/issues).

References
----------
1. Mark E. Glickman: *Welcome to Glicko ratings* (web page).
   <https://www.glicko.net/glicko.html>
2. Mark E. Glickman: *Example of the Glicko-2 system*. Boston University,
   revised March 22, 2022. <https://www.glicko.net/glicko/glicko2.pdf>
3. Aram Ebtekar, Paul Liu: *An Elo-like System for Massive Multiplayer
   Competitions*. arXiv:2101.00400, 2021, sections 1 and 5.1.
   <https://arxiv.org/abs/2101.00400>
4. Robert Hsuan-Fu Hua, Ruby Chiu-Hsing Weng: *A general Bayesian two-stage
   rating system for inferring teams and individuals from paired comparisons*.
   arXiv:2612.04891, 2026, section 3. <https://arxiv.org/abs/2612.04891>

License
-------
GNU General Public License, version 2 or (at your option) any later version.
The full text is in `LICENSE.md`.
