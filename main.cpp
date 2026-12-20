/******************************************************************************//**
 * @file
 * @brief Demo program: four players, three rounds of games.
 *
 * @copyright Copyright (C) by Doru Julian Bugariu
 * julian@bugariu.eu
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the
 * Free Software Foundation
 * 51 Franklin Street, Fifth Floor
 * Boston, MA 02110-1301, USA
 * http://www.fsf.org/about/contact.html
 *********************************************************************************/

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
void PrintPlayers(const glicko::Glicko<int> &system)
{
    for(const int id : PLAYERS)
    {
        std::println("{} {:.2f} {:.2f} {:.6f}", id, system.GetRating(id), system.GetDeviation(id),
                     system.GetVolatility(id));
    }
}
} // namespace

/**
 * @brief Run the demo: create four players, play three rounds, print the ratings before and after.
 *
 * @return 0.
 */
int main()
{
    glicko::Glicko<int> system{DEFAULT_VOLATILITY, TAU};

    for(const int id : PLAYERS)
    {
        system.CreatePlayer(id);
    }
    PrintPlayers(system);

    // round 1
    system.AddGame(1, 2, glicko::GameResult::Player1);
    system.AddGame(3, 4, glicko::GameResult::Player2);
    system.ComputeRatings();

    // round 2
    system.AddGame(1, 3, glicko::GameResult::Player1);
    system.AddGame(2, 4, glicko::GameResult::Player2);
    system.ComputeRatings();

    // round 3
    system.AddGame(1, 4, glicko::GameResult::Player1);
    system.AddGame(2, 3, glicko::GameResult::Player2);
    system.ComputeRatings();

    PrintPlayers(system);
}
