// SPDX-FileCopyrightText: Doru Julian Bugariu <julian@bugariu.eu>
// SPDX-License-Identifier: GPL-2.0-or-later

/**
 * @file
 * @brief Unit tests of the Glicko-2 rating system.
 */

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
#include <utility>
#include <vector>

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
constexpr std::string_view EMPTY_TEAM = "A team must have at least one player.";            ///< Expected message.
constexpr std::string_view REPEATED_PLAYER = "All players of a game must differ.";          ///< Expected message.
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
 * @brief Check that the values of a player are within a tolerance of the expected ones.
 *
 * @param[in]   system                  The rating system.
 * @param[in]   id                      ID of the player.
 * @param[in]   expected                Expected values.
 * @param[in]   ratingTolerance         Largest allowed difference of rating and deviation.
 * @param[in]   volatilityTolerance     Largest allowed difference of the volatility.
 * @param[in]   location                Location of the check.
 */
void checkValues(const System &system, int id, const Values &expected, double ratingTolerance,
                 double volatilityTolerance, const std::source_location &location = std::source_location::current())
{
    const Values actual = valuesOf(system, id);
    checkNear(actual.rating, expected.rating, ratingTolerance, location);
    checkNear(actual.deviation, expected.deviation, ratingTolerance, location);
    checkNear(actual.volatility, expected.volatility, volatilityTolerance, location);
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
    checkValues(system, id, expected, 0, 0, location);
}

/**
 * @brief The library reports the version of the CMake project.
 */
void testVersion()
{
    if(System::getVersion() != EXPECTED_VERSION)
    {
        fail(std::source_location::current(), std::format("wrong version: {}", System::getVersion()));
    }
}

/**
 * @brief An exception knows the file and the line where it was constructed.
 */
void testExceptionLocation()
{
    const auto here = std::source_location::current();
    const glicko::GlickoException given{"message", here};
    if(given.getFileName() != here.file_name() || given.getLine() != static_cast<int>(here.line()))
    {
        fail(here, std::format("wrong given location: {}:{}", given.getFileName(), given.getLine()));
    }

    const glicko::GlickoException current{"message"};
    const auto after = std::source_location::current();     // one line below the exception
    if(current.getFileName() != after.file_name() || current.getLine() != static_cast<int>(after.line()) - 1)
    {
        fail(after, std::format("wrong default location: {}:{}", current.getFileName(), current.getLine()));
    }

    // thrown by the library: the location is in the header
    try
    {
        System{0, TAU};
        fail(std::source_location::current(), "no exception");
    }
    catch(const glicko::GlickoException &e)
    {
        if(!e.getFileName().ends_with("glicko.h") || e.getLine() <= 0)
        {
            fail(std::source_location::current(),
                 std::format("wrong library location: {}:{}", e.getFileName(), e.getLine()));
        }
    }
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

/**
 * @brief Create five players with different values, IDs 1 to 5.
 *
 * @return The rating system with the players.
 */
System createTeamPlayers()
{
    System system{DEFAULT_VOLATILITY, TAU};
    system.createPlayer(1, 1500, 200, DEFAULT_VOLATILITY);
    system.createPlayer(2, 1400, 30, DEFAULT_VOLATILITY);
    system.createPlayer(3, 1550, 100, DEFAULT_VOLATILITY);
    system.createPlayer(4, 1700, 300, DEFAULT_VOLATILITY);
    system.createPlayer(5, 1650, 80, DEFAULT_VOLATILITY);
    return system;
}

/**
 * @brief Teams of one player give exactly the result of a game between two players.
 */
void testTeamsOfOne()
{
    for(const GameResult result : {GameResult::Player1, GameResult::Draw, GameResult::Player2})
    {
        System single = createTeamPlayers();
        single.addGame(1, 2, result);
        single.computeRatings();
        System team = createTeamPlayers();
        team.addTeamGame({1}, {2}, result);
        team.computeRatings();
        checkUnchanged(team, 1, valuesOf(single, 1));
        checkUnchanged(team, 2, valuesOf(single, 2));
    }
}

/**
 * @brief One game of two against three players gives the expected values.
 */
void testTeamGame()
{
    // from the Python implementation described at TOURNAMENTS
    constexpr std::array<Values, 5> EXPECTED{{
        {1472.228668, 194.672395, 0.059999635},
        {1399.270867, 31.737280, 0.059999659},
        {1554.853942, 100.233654, 0.059999847},
        {1741.597764, 291.800910, 0.059999838},
        {1653.130562, 80.517127, 0.059999848},
    }};
    constexpr double TOLERANCE = 1e-6;
    System system = createTeamPlayers();
    system.addTeamGame({1, 2}, {3, 4, 5}, GameResult::Player2);
    system.computeRatings();
    for(int id = 1; id <= 5; ++id)
    {
        checkValues(system, id, EXPECTED.at(id - 1), TOLERANCE, TOLERANCE);
    }
}

/**
 * @brief A win beside a stronger partner counts less.
 */
void testStrongPartner()
{
    System weak = createTeamPlayers();
    weak.addTeamGame({1, 2}, {3}, GameResult::Player1);
    weak.computeRatings();
    System strong = createTeamPlayers();
    strong.removePlayer(2);
    strong.createPlayer(2, 1800, 30, DEFAULT_VOLATILITY);
    strong.addTeamGame({1, 2}, {3}, GameResult::Player1);
    strong.computeRatings();
    if(!(strong.getRating(1) < weak.getRating(1)))
    {
        fail(std::source_location::current(), "the partner has no influence");
    }
}

/**
 * @brief Empty teams and repeated players are rejected and the game is not recorded.
 */
void testInvalidTeams()
{
    System system = createTeamPlayers();
    checkThrows([&] { system.addTeamGame({}, {1, 2}, GameResult::Draw); }, EMPTY_TEAM);
    checkThrows([&] { system.addTeamGame({1, 2}, {}, GameResult::Draw); }, EMPTY_TEAM);
    checkThrows([&] { system.addTeamGame({}, {}, GameResult::Draw); }, EMPTY_TEAM);
    checkThrows([&] { system.addTeamGame({1, 1}, {2, 3}, GameResult::Draw); }, REPEATED_PLAYER);
    checkThrows([&] { system.addTeamGame({1, 2}, {3, 3}, GameResult::Draw); }, REPEATED_PLAYER);
    checkThrows([&] { system.addTeamGame({1, 2}, {3, 1}, GameResult::Draw); }, REPEATED_PLAYER);
    system.computeRatings();
    System idle = createTeamPlayers();
    idle.computeRatings();
    for(int id = 1; id <= 5; ++id)
    {
        checkUnchanged(system, id, valuesOf(idle, id));
    }
}

/**
 * @brief Removed players no longer count for their team; a game without opponents is ignored.
 */
void testRemovedTeamPlayer()
{
    System system = createTeamPlayers();
    system.addTeamGame({1, 2}, {3, 4}, GameResult::Player1);
    System withoutTeam = system;
    system.removePlayer(4);
    system.computeRatings();
    System expected = createTeamPlayers();
    expected.addTeamGame({1, 2}, {3}, GameResult::Player1);
    expected.computeRatings();
    for(const int id : {1, 2, 3})
    {
        checkUnchanged(system, id, valuesOf(expected, id));
    }

    System withoutMate = withoutTeam;
    withoutMate.removePlayer(2);
    withoutMate.computeRatings();
    expected = createTeamPlayers();
    expected.addTeamGame({1}, {3, 4}, GameResult::Player1);
    expected.computeRatings();
    for(const int id : {1, 3, 4})
    {
        checkUnchanged(withoutMate, id, valuesOf(expected, id));
    }

    withoutTeam.removePlayer(3);
    withoutTeam.removePlayer(4);
    withoutTeam.computeRatings();
    System idle = createTeamPlayers();
    idle.computeRatings();
    checkUnchanged(withoutTeam, 1, valuesOf(idle, 1));
    checkUnchanged(withoutTeam, 2, valuesOf(idle, 2));
}

constexpr int TOURNAMENT_PLAYERS = 6;   ///< Players per tournament.
constexpr int TOURNAMENT_PERIODS = 10;  ///< Rating periods per tournament.
constexpr int GAMES_PER_PERIOD = 4;     ///< Games per rating period; some players stay idle.
constexpr int LARGEST_TEAM = 3;         ///< Most players per team in the team tournament.
constexpr std::array RESULTS{GameResult::Player1, GameResult::Draw, GameResult::Player2};   ///< Results to draw from.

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

/// Team tournament; the expected values come from the same Python implementation as above.
constexpr Tournament TEAM_TOURNAMENT{4, 0.5, {{
    {1294.704953, 113.613472, 0.059987330},
    {1318.726980, 115.332000, 0.059990447},
    {1413.059664, 110.044652, 0.059997796},
    {1255.072332, 115.341789, 0.059996131},
    {1303.984990, 74.351462, 0.059991028},
    {1492.234184, 128.648583, 0.060011878},
}}};

/**
 * @brief Draw a random number.
 *
 * Uses the raw output of std::mt19937, which the standard fixes; the standard
 * distributions differ between implementations. Draw every number into a
 * variable of its own, so that the order of the draws is defined.
 * @param[in,out]   engine  Random engine.
 * @param[in]       count   Number of possible values.
 * @return                  Number from 0 to @p count - 1.
 */
int draw(std::mt19937 &engine, int count)
{
    return static_cast<int>(engine() % static_cast<unsigned>(count));
}

/**
 * @brief Create the players of a tournament with random ratings and deviations.
 *
 * @param[in,out]   engine  Random engine.
 * @param[in]       tau     System constant tau.
 * @return                  The rating system with the players.
 */
System createTournamentPlayers(std::mt19937 &engine, double tau)
{
    System system{DEFAULT_VOLATILITY, tau};
    for(int id = 0; id < TOURNAMENT_PLAYERS; ++id)
    {
        const int rating = 1200 + draw(engine, 601);
        const int deviation = 50 + draw(engine, 301);
        system.createPlayer(id, rating, deviation, DEFAULT_VOLATILITY);
    }
    return system;
}

/**
 * @brief Check the final values of a tournament.
 *
 * @param[in]   system      The rating system after the last period.
 * @param[in]   tournament  The tournament with the expected values.
 * @param[in]   location    Location of the check.
 */
void checkTournament(const System &system, const Tournament &tournament,
                     const std::source_location &location = std::source_location::current())
{
    constexpr double RATING_TOLERANCE = 1e-5;
    // the iteration ends within CONVERGENCE_TOLERANCE of ln(sigma^2), i.e. half of it relative to sigma, in every period
    constexpr double VOLATILITY_TOLERANCE =
        TOURNAMENT_PERIODS * DEFAULT_VOLATILITY * glicko::config::CONVERGENCE_TOLERANCE / 2;
    for(int id = 0; id < TOURNAMENT_PLAYERS; ++id)
    {
        checkValues(system, id, tournament.expected.at(id), RATING_TOLERANCE, VOLATILITY_TOLERANCE, location);
    }
}

/**
 * @brief Tournaments with fixed seeds end with the expected values.
 */
void testRandomTournaments()
{
    for(const Tournament &tournament : TOURNAMENTS)
    {
        std::mt19937 engine{tournament.seed};
        System system = createTournamentPlayers(engine, tournament.tau);
        for(int period = 0; period < TOURNAMENT_PERIODS; ++period)
        {
            for(int game = 0; game < GAMES_PER_PERIOD; ++game)
            {
                const int player1 = draw(engine, TOURNAMENT_PLAYERS);
                const int player2 = (player1 + 1 + draw(engine, TOURNAMENT_PLAYERS - 1)) % TOURNAMENT_PLAYERS;
                const int result = draw(engine, static_cast<int>(RESULTS.size()));
                system.addGame(player1, player2, RESULTS.at(result));
            }
            system.computeRatings();
        }
        checkTournament(system, tournament);
    }
}

/**
 * @brief A tournament of random teams of different sizes ends with the expected values.
 */
void testRandomTeamTournament()
{
    std::mt19937 engine{TEAM_TOURNAMENT.seed};
    System system = createTournamentPlayers(engine, TEAM_TOURNAMENT.tau);
    std::vector<int> players{0, 1, 2, 3, 4, 5};
    for(int period = 0; period < TOURNAMENT_PERIODS; ++period)
    {
        for(int game = 0; game < GAMES_PER_PERIOD; ++game)
        {
            // own shuffle, std::shuffle differs between implementations
            for(int last = TOURNAMENT_PLAYERS - 1; last > 0; --last)
            {
                const int other = draw(engine, last + 1);
                std::swap(players.at(last), players.at(other));
            }
            const int size1 = 1 + draw(engine, LARGEST_TEAM);
            const int size2 = 1 + draw(engine, LARGEST_TEAM);
            const int result = draw(engine, static_cast<int>(RESULTS.size()));
            const auto middle = players.begin() + size1;
            system.addTeamGame({players.begin(), middle}, {middle, middle + size2}, RESULTS.at(result));
        }
        system.computeRatings();
    }
    checkTournament(system, TEAM_TOURNAMENT);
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
        testVersion();
        testExceptionLocation();
        testPaperExample();
        testInvalidSystem();
        testInvalidPlayer();
        testUnknownPlayer();
        testGameAgainstSelf();
        testRollback();
        testTeamsOfOne();
        testTeamGame();
        testStrongPartner();
        testInvalidTeams();
        testRemovedTeamPlayer();
        testRandomTournaments();
        testRandomTeamTournament();
    }
    catch(const std::exception &e)
    {
        fail(std::source_location::current(), std::format("unexpected exception: {}", e.what()));
    }
    std::println("{} failed checks", failureCount);
    return failureCount == 0 ? 0 : 1;
}
