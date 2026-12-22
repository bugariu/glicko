/******************************************************************************//**
 * @file
 * @brief Unit tests of the Glicko-2 rating system.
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
#include <cmath>
#include <cstdint>
#include <exception>
#include <format>
#include <limits>
#include <print>
#include <random>
#include <source_location>
#include <string_view>

namespace
{
using glicko::GameResult;
using System = glicko::Glicko<int>;             ///< Rating system under test.

constexpr double DEFAULT_VOLATILITY = 0.06;     ///< Volatility of new players.
constexpr double TAU = 0.5;                     ///< System constant tau, as in Glickman's example.
constexpr double EXACT = 1e-9;                  ///< Tolerance for values that only pass the scale conversion.
constexpr double NOT_A_NUMBER = std::numeric_limits<double>::quiet_NaN();   ///< Invalid argument.

constexpr std::string_view BAD_VOLATILITY = "Volatility must be greater than 0.";           ///< Expected message.
constexpr std::string_view BAD_TAU = "Tau must be greater than 0.";                         ///< Expected message.
constexpr std::string_view BAD_DEVIATION = "Rating deviation must not be negative.";        ///< Expected message.
constexpr std::string_view DUPLICATE_PLAYER = "Player with this ID already exists.";        ///< Expected message.
constexpr std::string_view UNKNOWN_PLAYER = "Player with this ID does not exist.";          ///< Expected message.
constexpr std::string_view SAME_PLAYER = "Both players of a game must differ.";             ///< Expected message.
constexpr std::string_view NOT_FINITE =
    "Rating computation did not yield finite values; ratings are unchanged.";               ///< Expected message.

int failureCount = 0;   ///< Number of failed checks so far.

/**
 * @brief Rating, deviation and volatility of one player.
 */
struct Values
{
    double  rating;         ///< Rating (Glicko scale).
    double  deviation;      ///< Rating deviation (Glicko scale).
    double  volatility;     ///< Rating volatility.
};

/**
 * @brief Report a failed check and count it.
 *
 * @param[in]   location    Location of the check.
 * @param[in]   message     What went wrong.
 */
void fail(const std::source_location &location, std::string_view message)
{
    ++failureCount;
    std::println("{}:{}: {}", location.file_name(), location.line(), message);
}

/**
 * @brief Check that a value is within a tolerance of the expected one.
 *
 * NaN always fails.
 * @param[in]   actual      Actual value.
 * @param[in]   expected    Expected value.
 * @param[in]   tolerance   Largest allowed difference.
 * @param[in]   location    Location of the check.
 */
void checkNear(double actual, double expected, double tolerance,
               const std::source_location &location = std::source_location::current())
{
    // negated comparison, so that NaN fails too
    if(!(std::abs(actual - expected) <= tolerance))
    {
        fail(location, std::format("got {:.9f}, expected {:.9f} +- {}", actual, expected, tolerance));
    }
}

/**
 * @brief Check that a call throws a GlickoException with the expected message.
 *
 * The message tells which of several checks has thrown. Other exceptions are passed on.
 * @tparam      CALL        Type of the callable.
 * @param[in]   call        The call to check.
 * @param[in]   message     Expected message.
 * @param[in]   location    Location of the check.
 */
template <typename CALL>
void checkThrows(CALL call, std::string_view message,
                 const std::source_location &location = std::source_location::current())
{
    try
    {
        call();
    }
    catch(const glicko::GlickoException &e)
    {
        if(e.what() != message)
        {
            fail(location, std::format("wrong exception: {}", e.what()));
        }
        return;
    }
    fail(location, std::format("no exception, expected: {}", message));
}

/**
 * @brief Get all values of one player.
 *
 * @param[in]   system  The rating system.
 * @param[in]   id      ID of the player.
 * @return              Current values of the player.
 * @throws glicko::GlickoException if no player with this ID exists.
 */
Values valuesOf(const System &system, int id)
{
    return {system.getRating(id), system.getDeviation(id), system.getVolatility(id)};
}

/**
 * @brief Check that a player has exactly the expected values.
 *
 * @param[in]   system      The rating system.
 * @param[in]   id          ID of the player.
 * @param[in]   expected    Expected values.
 * @param[in]   location    Location of the check.
 */
void checkUnchanged(const System &system, int id, const Values &expected,
                    const std::source_location &location = std::source_location::current())
{
    const Values actual = valuesOf(system, id);
    checkNear(actual.rating, expected.rating, 0, location);
    checkNear(actual.deviation, expected.deviation, 0, location);
    checkNear(actual.volatility, expected.volatility, 0, location);
}

/**
 * @brief Glickman's example: one win and two losses against rated opponents.
 */
void testPaperExample()
{
    System system{DEFAULT_VOLATILITY, TAU};
    system.createPlayer(1, 1500, 200, DEFAULT_VOLATILITY);
    system.createPlayer(2, 1400, 30, DEFAULT_VOLATILITY);
    system.createPlayer(3, 1550, 100, DEFAULT_VOLATILITY);
    system.createPlayer(4, 1700, 300, DEFAULT_VOLATILITY);
    system.addGame(1, 2, GameResult::Player1);
    system.addGame(1, 3, GameResult::Player2);
    // player 1 of the example as second player of the game
    system.addGame(4, 1, GameResult::Player1);
    system.computeRatings();

    // half a unit of the last given digit
    checkNear(system.getRating(1), 1464.05, 0.005);
    checkNear(system.getDeviation(1), 151.52, 0.005);
    checkNear(system.getVolatility(1), 0.059996, 0.0000005);
}

/**
 * @brief The constructor rejects a volatility or tau that is not greater than 0.
 */
void testInvalidSystem()
{
    for(const double invalid : {0.0, -0.1, NOT_A_NUMBER})
    {
        checkThrows([&] { System{invalid, TAU}; }, BAD_VOLATILITY);
        checkThrows([&] { System{DEFAULT_VOLATILITY, invalid}; }, BAD_TAU);
    }
}

/**
 * @brief createPlayer() rejects duplicates and invalid values and then changes nothing.
 */
void testInvalidPlayer()
{
    System system{DEFAULT_VOLATILITY, TAU};
    system.createPlayer(1, 1400, 30, 0.05);
    const Values before = valuesOf(system, 1);
    checkThrows([&] { system.createPlayer(1); }, DUPLICATE_PLAYER);
    checkThrows([&] { system.createPlayer(1, 1600, 50, 0.07); }, DUPLICATE_PLAYER);
    checkUnchanged(system, 1, before);

    for(const double invalid : {-1.0, NOT_A_NUMBER})
    {
        checkThrows([&] { system.createPlayer(2, 1500, invalid, DEFAULT_VOLATILITY); }, BAD_DEVIATION);
    }
    for(const double invalid : {0.0, -0.1, NOT_A_NUMBER})
    {
        checkThrows([&] { system.createPlayer(2, 1500, 350, invalid); }, BAD_VOLATILITY);
    }
    checkThrows([&] { static_cast<void>(system.getRating(2)); }, UNKNOWN_PLAYER);

    // a deviation of 0 is the smallest valid one
    system.createPlayer(2, 1500, 0, DEFAULT_VOLATILITY);
    checkNear(system.getDeviation(2), 0, EXACT);
}

/**
 * @brief Every access to an unknown player throws, also after its removal.
 */
void testUnknownPlayer()
{
    System system{DEFAULT_VOLATILITY, TAU};
    system.createPlayer(1);
    system.removePlayer(1);
    for(const int unknown : {1, 2})
    {
        checkThrows([&] { system.removePlayer(unknown); }, UNKNOWN_PLAYER);
        checkThrows([&] { static_cast<void>(system.getRating(unknown)); }, UNKNOWN_PLAYER);
        checkThrows([&] { static_cast<void>(system.getDeviation(unknown)); }, UNKNOWN_PLAYER);
        checkThrows([&] { static_cast<void>(system.getVolatility(unknown)); }, UNKNOWN_PLAYER);
    }
}

/**
 * @brief A game of a player against itself is rejected and not recorded.
 */
void testGameAgainstSelf()
{
    System system{DEFAULT_VOLATILITY, TAU};
    system.createPlayer(1);
    checkThrows([&] { system.addGame(1, 1, GameResult::Draw); }, SAME_PLAYER);
    system.computeRatings();
    // a recorded game would lower the deviation
    checkNear(system.getRating(1), glicko::config::INITIAL_RATING, EXACT);
    if(!(system.getDeviation(1) > glicko::config::INITIAL_DEVIATION))
    {
        fail(std::source_location::current(), "the rejected game was rated");
    }
}

/**
 * @brief Results that are not finite leave the ratings unchanged and keep the games.
 */
void testRollback()
{
    constexpr double EXTREME_RATING = 1e6;  // expected score rounds to 1, so v becomes infinite
    System system{DEFAULT_VOLATILITY, TAU};
    // players 1 and 4 enclose the extreme ones, so that new values exist before and after the failure
    system.createPlayer(1, 1500, 200, DEFAULT_VOLATILITY);
    system.createPlayer(2, EXTREME_RATING, 50, DEFAULT_VOLATILITY);
    system.createPlayer(3, 1500, 50, DEFAULT_VOLATILITY);
    system.createPlayer(4, 1600, 100, DEFAULT_VOLATILITY);
    system.addGame(1, 4, GameResult::Player1);
    system.addGame(2, 3, GameResult::Player2);
    const std::array before{valuesOf(system, 1), valuesOf(system, 2), valuesOf(system, 3), valuesOf(system, 4)};

    // the second call fails only if the games were kept
    for(int attempt = 0; attempt < 2; ++attempt)
    {
        checkThrows([&] { system.computeRatings(); }, NOT_FINITE);
        for(int id = 1; id <= 4; ++id)
        {
            checkUnchanged(system, id, before.at(id - 1));
        }
    }

    // without its opponent player 1 is idle: a stale new rating would show up here
    System withoutOpponent = system;
    withoutOpponent.removePlayer(2);
    withoutOpponent.removePlayer(4);
    withoutOpponent.computeRatings();
    checkNear(withoutOpponent.getRating(1), before.at(0).rating, 0);
    checkNear(withoutOpponent.getVolatility(1), before.at(0).volatility, 0);

    // without the extreme player the kept game 1-4 is rated as in a fresh system
    system.removePlayer(2);
    system.computeRatings();
    System fresh{DEFAULT_VOLATILITY, TAU};
    fresh.createPlayer(1, 1500, 200, DEFAULT_VOLATILITY);
    fresh.createPlayer(4, 1600, 100, DEFAULT_VOLATILITY);
    fresh.addGame(1, 4, GameResult::Player1);
    fresh.computeRatings();
    checkUnchanged(system, 1, valuesOf(fresh, 1));
    checkUnchanged(system, 4, valuesOf(fresh, 4));
}

constexpr int TOURNAMENT_PLAYERS = 6;   ///< Players per tournament.
constexpr int TOURNAMENT_PERIODS = 10;  ///< Rating periods per tournament.
constexpr int GAMES_PER_PERIOD = 4;     ///< Games per rating period; some players stay idle.

/**
 * @brief A random tournament and its expected final values.
 */
struct Tournament
{
    std::uint32_t                           seed;       ///< Seed of the random engine.
    double                                  tau;        ///< System constant tau.
    std::array<Values, TOURNAMENT_PLAYERS>  expected;   ///< Final values of the players, by ID.
};

/// The expected values come from a separate Python implementation of the paper
/// (step 5 solved by bisection), not from this library.
constexpr std::array TOURNAMENTS{
    Tournament{1, 0.3, {{
        {1598.949081, 96.100777, 0.059995706},
        {1556.337153, 96.240769, 0.059994559},
        {1482.770222, 57.569438, 0.060001003},
        {1506.549839, 86.288599, 0.059992336},
        {1497.073390, 86.255311, 0.059994836},
        {1563.535254, 76.624827, 0.059993276},
    }}},
    Tournament{2, 0.5, {{
        {1281.345783, 82.142400, 0.059992868},
        {1377.971729, 85.029936, 0.059987897},
        {1441.185587, 95.014500, 0.059978885},
        {1312.286360, 68.886962, 0.059991037},
        {1383.675962, 100.903989, 0.059982505},
        {1221.327219, 96.239095, 0.059983505},
    }}},
    Tournament{3, 1.2, {{
        {1385.880537, 103.753209, 0.059950479},
        {1290.081464, 77.152156, 0.060039039},
        {1426.860106, 94.672904, 0.059863153},
        {1265.347084, 69.713470, 0.059902615},
        {1572.451379, 101.617638, 0.059940531},
        {1520.595536, 84.893070, 0.059917090},
    }}},
};

/**
 * @brief Tournaments with fixed seeds end with the expected values.
 *
 * Uses the raw output of std::mt19937, which the standard fixes; the standard
 * distributions differ between implementations. Every number is drawn into a
 * variable of its own, so that the order of the draws is defined.
 */
void testRandomTournaments()
{
    constexpr double RATING_TOLERANCE = 1e-5;
    // the iteration ends within CONVERGENCE_TOLERANCE of ln(sigma^2), i.e. half of it relative to sigma, in every period
    constexpr double VOLATILITY_TOLERANCE =
        TOURNAMENT_PERIODS * DEFAULT_VOLATILITY * glicko::config::CONVERGENCE_TOLERANCE / 2;
    constexpr std::array RESULTS{GameResult::Player1, GameResult::Draw, GameResult::Player2};

    for(const Tournament &tournament : TOURNAMENTS)
    {
        std::mt19937 engine{tournament.seed};
        // random number from 0 to count - 1
        const auto draw = [&engine](int count) { return static_cast<int>(engine() % static_cast<unsigned>(count)); };

        System system{DEFAULT_VOLATILITY, tournament.tau};
        for(int id = 0; id < TOURNAMENT_PLAYERS; ++id)
        {
            const int rating = 1200 + draw(601);
            const int deviation = 50 + draw(301);
            system.createPlayer(id, rating, deviation, DEFAULT_VOLATILITY);
        }
        for(int period = 0; period < TOURNAMENT_PERIODS; ++period)
        {
            for(int game = 0; game < GAMES_PER_PERIOD; ++game)
            {
                const int player1 = draw(TOURNAMENT_PLAYERS);
                const int player2 = (player1 + 1 + draw(TOURNAMENT_PLAYERS - 1)) % TOURNAMENT_PLAYERS;
                const int result = draw(static_cast<int>(RESULTS.size()));
                system.addGame(player1, player2, RESULTS.at(result));
            }
            system.computeRatings();
        }
        for(int id = 0; id < TOURNAMENT_PLAYERS; ++id)
        {
            const Values &expected = tournament.expected.at(id);
            checkNear(system.getRating(id), expected.rating, RATING_TOLERANCE);
            checkNear(system.getDeviation(id), expected.deviation, RATING_TOLERANCE);
            checkNear(system.getVolatility(id), expected.volatility, VOLATILITY_TOLERANCE);
        }
    }
}
} // namespace

/**
 * @brief Run all tests.
 *
 * @return 0 if every check passed, otherwise 1.
 */
int main()
{
    try
    {
        testPaperExample();
        testInvalidSystem();
        testInvalidPlayer();
        testUnknownPlayer();
        testGameAgainstSelf();
        testRollback();
        testRandomTournaments();
    }
    catch(const std::exception &e)
    {
        fail(std::source_location::current(), std::format("unexpected exception: {}", e.what()));
    }
    std::println("{} failed checks", failureCount);
    return failureCount == 0 ? 0 : 1;
}
