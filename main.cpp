// SPDX-FileCopyrightText: Doru Julian Bugariu <julian@bugariu.eu>
// SPDX-License-Identifier: GPL-2.0-or-later

/**
 * @file
 * @brief Demo program: four players, three rounds of games and one round of team games.
 */

#include "glicko.h"

#include <array>
#include <print>

namespace
{
constexpr double DEFAULT_VOLATILITY = 0.06;         ///< Volatility of new players, as suggested by Glickman.
constexpr double TAU = 0.5;                         ///< System constant tau, as in Glickman's example.
constexpr std::array PLAYERS{1, 2, 3, 4};           ///< IDs of the demo players.

/**
 * @brief Print ID, rating, deviation and volatility of every demo player.
 *
 * @param[in]   system  The rating system.
 */
void printPlayers(const glicko::Glicko<int> &system)
{
    for(const int id : PLAYERS)
    {
        std::println("{} {:.2f} {:.2f} {:.6f}", id, system.getRating(id), system.getDeviation(id),
                     system.getVolatility(id));
    }
}
} // namespace

/**
 * @brief Run the demo: create four players, play three rounds and a team round, print the ratings before and after.
 *
 * @return 0.
 */
int main()
{
    glicko::Glicko<int> system{DEFAULT_VOLATILITY, TAU};

    for(const int id : PLAYERS)
    {
        system.createPlayer(id);
    }
    printPlayers(system);

    // round 1
    system.addGame(1, 2, glicko::GameResult::Player1);
    system.addGame(3, 4, glicko::GameResult::Player2);
    system.computeRatings();

    // round 2
    system.addGame(1, 3, glicko::GameResult::Player1);
    system.addGame(2, 4, glicko::GameResult::Player2);
    system.computeRatings();

    // round 3
    system.addGame(1, 4, glicko::GameResult::Player1);
    system.addGame(2, 3, glicko::GameResult::Player2);
    system.computeRatings();

    // round 4: the best and the worst player against the other two
    system.addTeamGame({1, 2}, {3, 4}, glicko::GameResult::Player2);
    system.computeRatings();

    printPlayers(system);
}
