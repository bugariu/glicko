// SPDX-FileCopyrightText: Doru Julian Bugariu <julian@bugariu.eu>
// SPDX-License-Identifier: GPL-2.0-or-later

/**
 * @file
 * @brief The Glicko-2 rating system.
 *
 * Implements the algorithm described by Mark E. Glickman in
 * "Example of the Glicko-2 system", revision of March 22, 2022
 * (https://www.glicko.net/glicko/glicko2.pdf).
 */

#ifndef GLICKO_GLICKO_H
#define GLICKO_GLICKO_H

#include "glicko_version.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <set>
#include <source_location>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/**
 * @brief Glicko-2 rating system.
 */
namespace glicko
{

/**
 * @brief Constants of the rating system.
 */
namespace config
{
inline constexpr double GLICKO_CONSTANT = 173.7178;           ///< Scale factor between the Glicko and the Glicko-2 scale.
inline constexpr double INITIAL_RATING = 1500;               ///< Initial Glicko rating of a new player.
inline constexpr double INITIAL_DEVIATION = 350;             ///< Initial Glicko rating deviation of a new player.
inline constexpr double CONVERGENCE_TOLERANCE = 0.000001;    ///< Tolerance that ends the volatility iteration (epsilon in the paper).
inline constexpr double SCORE_WIN = 1;                       ///< Score of a won game.
inline constexpr double SCORE_DRAW = 0.5;                    ///< Score of a drawn game.
inline constexpr double SCORE_LOSS = 0;                      ///< Score of a lost game.
} // namespace config

/**
 * @brief Exception thrown by the Glicko system.
 *
 * Records the source file and line where it was thrown.
 */
class GlickoException : public std::runtime_error
{
public:
    /**
     * @brief Construct the exception.
     *
     * The location defaults to the place where the exception is constructed.
     * @param[in]   message     Message of the exception.
     * @param[in]   location    Source location where the exception occurred.
     */
    explicit GlickoException(const std::string &message,
                             const std::source_location &location = std::source_location::current()):
        std::runtime_error{message},
        m_FileName{location.file_name()},
        m_Line{static_cast<int>(location.line())}
    {
    }

    /**
     * @brief Get the file name.
     *
     * @return File name where the exception occurred.
     */
    [[nodiscard]] std::string getFileName() const
    {
        return m_FileName;
    }

    /**
     * @brief Get the line number.
     *
     * @return Line where the exception occurred.
     */
    [[nodiscard]] int getLine() const
    {
        return m_Line;
    }

private:
    std::string m_FileName; ///< File name where the exception occurred.
    int         m_Line;     ///< Line where the exception occurred.
};

/**
 * @brief Result of a game.
 */
enum class GameResult
{
    Player1,    ///< Player 1 (or team 1) has won.
    Draw,       ///< Draw.
    Player2     ///< Player 2 (or team 2) has won.
};

/**
 * @brief The Glicko-2 system.
 *
 * Holds the players and the games of the current rating period and computes
 * the new ratings at the end of the period. Ratings are given and returned on
 * the Glicko scale (e.g. 1500 ± 350) and kept internally on the Glicko-2 scale.
 * Not thread-safe.
 *
 * Typical use:
 * @code
 * glicko::Glicko<int> system{0.06, 0.5};
 * system.createPlayer(1);
 * system.createPlayer(2);
 * system.addGame(1, 2, glicko::GameResult::Player1);
 * system.computeRatings();
 * double rating = system.getRating(1);
 * @endcode
 *
 * @tparam  IDTYPE  Type of the player IDs; needs to be copyable, ordered by @c operator< and
 *                  comparable by @c operator==.
 */
template <typename IDTYPE> class Glicko
{
private:
    /// IDs of the players of one team.
    using Team = std::vector<IDTYPE>;

    /**
     * @brief One game of the current rating period.
     *
     * A game between two players is a game between two teams of one player.
     */
    class Game
    {
    public:
        /**
         * @brief Construct a game.
         *
         * @param[in]   team1   IDs of the players of team 1.
         * @param[in]   team2   IDs of the players of team 2.
         * @param[in]   result  Game result.
         */
        Game(Team team1, Team team2, GameResult result):
            m_Team1{std::move(team1)},
            m_Team2{std::move(team2)},
            m_Result{result}
        {
        }

        /**
         * @brief Get team 1.
         *
         * @return IDs of the players of team 1.
         */
        [[nodiscard]] const Team &getTeam1() const
        {
            return m_Team1;
        }

        /**
         * @brief Get team 2.
         *
         * @return IDs of the players of team 2.
         */
        [[nodiscard]] const Team &getTeam2() const
        {
            return m_Team2;
        }

        /**
         * @brief Get the game result.
         *
         * @return Game result.
         */
        [[nodiscard]] GameResult getResult() const
        {
            return m_Result;
        }

    private:
        Team        m_Team1;    ///< IDs of the players of team 1.
        Team        m_Team2;    ///< IDs of the players of team 2.
        GameResult  m_Result;   ///< Game result.
    };

    /**
     * @brief Values of one game seen from one player, as used by the update step.
     */
    struct GameHelper
    {
        double  g;      ///< g(phi_j): weight of the game from the opponent's rating deviation; in a team game times the player's share.
        double  E;      ///< E(mu, mu_j, phi_j): expected score against the opponent.
        double  s;      ///< s_j: actual score against the opponent (1, 0.5 or 0).
    };

    /**
     * @brief Values of one team, as used by the update step.
     */
    struct TeamHelper
    {
        int     size = 0;       ///< Number of players that exist.
        double  rating = 0;     ///< Average rating of these players (Glicko-2 scale).
        double  variance = 0;   ///< Variance of the average, from the rating deviations (Glicko-2 scale).
    };

    /**
     * @brief One player.
     *
     * Holds a rating, a rating deviation and a rating volatility, each as a
     * current and a new value. The new values replace the current ones when
     * adoptNewValues() is called, so that all players of a rating period are
     * computed from the same current values.
     * @attention Rating and deviation are on the Glicko-2 scale.
     */
    class Player
    {
    public:
        /**
         * @brief Construct a player.
         *
         * @param[in]   initialRating       Initial rating (Glicko-2 scale).
         * @param[in]   initialDeviation    Initial rating deviation (Glicko-2 scale).
         * @param[in]   initialVolatility   Initial rating volatility.
         */
        Player(double initialRating, double initialDeviation, double initialVolatility):
            m_Rating{initialRating},
            m_Deviation{initialDeviation},
            m_Volatility{initialVolatility},
            m_NewRating{initialRating},
            m_NewDeviation{initialDeviation},
            m_NewVolatility{initialVolatility}
        {
        }

        /**
         * @brief Get the current rating.
         *
         * @return Current rating (Glicko-2 scale).
         */
        [[nodiscard]] double getRating() const
        {
            return m_Rating;
        }

        /**
         * @brief Get the current rating deviation.
         *
         * @return Current rating deviation (Glicko-2 scale).
         */
        [[nodiscard]] double getDeviation() const
        {
            return m_Deviation;
        }

        /**
         * @brief Get the current rating volatility.
         *
         * @return Current rating volatility.
         */
        [[nodiscard]] double getVolatility() const
        {
            return m_Volatility;
        }

        /**
         * @brief Set the new rating.
         *
         * It becomes current when adoptNewValues() is called.
         * @param[in]   rating      New rating (Glicko-2 scale).
         */
        void setNewRating(double rating)
        {
            m_NewRating = rating;
        }

        /**
         * @brief Set the new rating deviation.
         *
         * It becomes current when adoptNewValues() is called.
         * @param[in]   deviation   New rating deviation (Glicko-2 scale).
         */
        void setNewDeviation(double deviation)
        {
            m_NewDeviation = deviation;
        }

        /**
         * @brief Set the new rating volatility.
         *
         * It becomes current when adoptNewValues() is called.
         * @param[in]   volatility  New rating volatility.
         */
        void setNewVolatility(double volatility)
        {
            m_NewVolatility = volatility;
        }

        /**
         * @brief Make the new values the current ones.
         */
        void adoptNewValues()
        {
            m_Rating = m_NewRating;
            m_Deviation = m_NewDeviation;
            m_Volatility = m_NewVolatility;
        }

        /**
         * @brief Reset the new values to the current ones.
         */
        void discardNewValues()
        {
            m_NewRating = m_Rating;
            m_NewDeviation = m_Deviation;
            m_NewVolatility = m_Volatility;
        }

        /**
         * @brief Check whether all new values are finite numbers.
         *
         * @return False if any new value is infinite or NaN.
         */
        [[nodiscard]] bool hasFiniteNewValues() const
        {
            return std::isfinite(m_NewRating) && std::isfinite(m_NewDeviation) && std::isfinite(m_NewVolatility);
        }

    private:
        double      m_Rating;           ///< Current rating.
        double      m_Deviation;        ///< Current rating deviation.
        double      m_Volatility;       ///< Current rating volatility.
        double      m_NewRating;        ///< New rating.
        double      m_NewDeviation;     ///< New rating deviation.
        double      m_NewVolatility;    ///< New rating volatility.
    };

public:
    /**
     * @brief Construct the system.
     *
     * The paper uses a volatility of 0.06 for unrated players ("this value
     * depends on the particular application") and calls a tau between 0.3 and
     * 1.2 reasonable.
     * @param[in]   initialVolatility   Rating volatility of players created without own values.
     * @param[in]   tau                 System constant tau; constrains the change in volatility over time.
     * @throws glicko::GlickoException if @p initialVolatility or @p tau is not greater than 0.
     */
    Glicko(double initialVolatility, double tau):
        m_DefaultVolatility{initialVolatility},
        m_Tau{tau}
    {
        // negated comparisons, so that NaN is rejected too
        if(!(initialVolatility > 0))
        {
            throw GlickoException{"Volatility must be greater than 0."};
        }
        if(!(tau > 0))
        {
            throw GlickoException{"Tau must be greater than 0."};
        }
    }

    /**
     * @brief Get the library version.
     *
     * @return Version as "major.minor.patch".
     */
    [[nodiscard]] static std::string getVersion()
    {
        return std::string{config::VERSION};
    }

    /**
     * @brief Create a new player with the default values.
     *
     * The player starts with config::INITIAL_RATING, config::INITIAL_DEVIATION
     * and the volatility given to the constructor.
     * @param[in]   playerID    ID of the player.
     * @throws glicko::GlickoException if a player with this ID already exists.
     */
    void createPlayer(const IDTYPE &playerID)
    {
        createPlayer(playerID, config::INITIAL_RATING, config::INITIAL_DEVIATION, m_DefaultVolatility);
    }

    /**
     * @brief Create a new player with the given values.
     *
     * @param[in]   playerID            ID of the player.
     * @param[in]   initialRating       Initial rating (Glicko scale, e.g. 1500).
     * @param[in]   initialDeviation    Initial rating deviation (Glicko scale, e.g. 350).
     * @param[in]   initialVolatility   Initial rating volatility (e.g. 0.06).
     * @throws glicko::GlickoException if a player with this ID already exists, if
     *         @p initialDeviation is negative or if @p initialVolatility is not greater than 0.
     */
    void createPlayer(const IDTYPE &playerID, double initialRating, double initialDeviation, double initialVolatility)
    {
        if(m_Players.contains(playerID))
        {
            throw GlickoException{"Player with this ID already exists."};
        }
        // negated comparisons, so that NaN is rejected too
        if(!(initialDeviation >= 0))
        {
            throw GlickoException{"Rating deviation must not be negative."};
        }
        if(!(initialVolatility > 0))
        {
            throw GlickoException{"Volatility must be greater than 0."};
        }
        m_Players.try_emplace(playerID,
                              (initialRating - config::INITIAL_RATING) / config::GLICKO_CONSTANT,
                              initialDeviation / config::GLICKO_CONSTANT,
                              initialVolatility);
    }

    /**
     * @brief Remove a player.
     *
     * Games of the current rating period against this player are ignored by
     * the next computeRatings(); a team game still counts for the remaining
     * players, as if this player had not played.
     * @param[in]   playerID    ID of the player.
     * @throws glicko::GlickoException if no player with this ID exists.
     */
    void removePlayer(const IDTYPE &playerID)
    {
        m_Players.erase(findPlayer(playerID));
    }

    /**
     * @brief Get the rating of one player.
     *
     * @param[in]   playerID    ID of the player.
     * @return                  Rating (Glicko scale).
     * @throws glicko::GlickoException if no player with this ID exists.
     */
    [[nodiscard]] double getRating(const IDTYPE &playerID) const
    {
        return config::GLICKO_CONSTANT * findPlayer(playerID)->second.getRating() + config::INITIAL_RATING;
    }

    /**
     * @brief Get the rating deviation of one player.
     *
     * @param[in]   playerID    ID of the player.
     * @return                  Rating deviation (Glicko scale).
     * @throws glicko::GlickoException if no player with this ID exists.
     */
    [[nodiscard]] double getDeviation(const IDTYPE &playerID) const
    {
        return config::GLICKO_CONSTANT * findPlayer(playerID)->second.getDeviation();
    }

    /**
     * @brief Get the rating volatility of one player.
     *
     * @param[in]   playerID    ID of the player.
     * @return                  Rating volatility.
     * @throws glicko::GlickoException if no player with this ID exists.
     */
    [[nodiscard]] double getVolatility(const IDTYPE &playerID) const
    {
        return findPlayer(playerID)->second.getVolatility();
    }

    /**
     * @brief Add a game to the current rating period.
     *
     * The players are not checked here: games of unknown players are ignored
     * by computeRatings().
     * @param[in]   playerID1   ID of player 1.
     * @param[in]   playerID2   ID of player 2.
     * @param[in]   result      Game result.
     * @throws glicko::GlickoException if both IDs are the same.
     */
    void addGame(const IDTYPE &playerID1, const IDTYPE &playerID2, GameResult result)
    {
        if(playerID1 == playerID2)
        {
            throw GlickoException{"Both players of a game must differ."};
        }
        m_Games.emplace_back(Team{playerID1}, Team{playerID2}, result);
    }

    /**
     * @brief Add a game between two teams to the current rating period.
     *
     * The strength of a team is the average rating of its players; the larger
     * team has no advantage. A player of a team of n players contributes 1/n
     * to it, so the result changes the own rating less the larger the team is.
     * The rating deviations of all other players, team mates included, make
     * the result count less. Teams of one player give the same result as
     * addGame(). This is an extension of Glicko-2, see README.md.
     *
     * The players are not checked for existence here: computeRatings() treats
     * unknown players as if they had not played, and ignores a game against a
     * team of only unknown players.
     * @param[in]   team1   IDs of the players of team 1.
     * @param[in]   team2   IDs of the players of team 2; may differ in size from team 1.
     * @param[in]   result  Game result.
     * @throws glicko::GlickoException if a team is empty or if a player occurs more than once.
     */
    void addTeamGame(const std::vector<IDTYPE> &team1, const std::vector<IDTYPE> &team2, GameResult result)
    {
        if(team1.empty() || team2.empty())
        {
            throw GlickoException{"A team must have at least one player."};
        }
        std::set<IDTYPE> players{team1.begin(), team1.end()};
        players.insert(team2.begin(), team2.end());
        if(players.size() != team1.size() + team2.size())
        {
            throw GlickoException{"All players of a game must differ."};
        }
        m_Games.emplace_back(team1, team2, result);
    }

    /**
     * @brief Compute the new ratings of all players and end the rating period.
     *
     * Players with games get new ratings, deviations and volatilities (steps 3
     * to 7 of the paper; step 8, the conversion back, is done by the getters).
     * Players without games only get a larger deviation (step 6). All players
     * are computed from the ratings before this call.
     *
     * With a large tau and very improbable results the volatility can grow so
     * far over several periods that the computation yields no finite numbers.
     * Then nothing is changed and the games are kept.
     * @attention The games of the rating period are deleted after a successful computation.
     * @throws glicko::GlickoException if any new value is not a finite number.
     */
    void computeRatings()
    {
        for(auto &[playerID, player] : m_Players)
        {
            const double phi = player.getDeviation();
            const double sigma = player.getVolatility();
            const std::vector<GameHelper> playedGames = createGameHelperList(playerID, phi);
            if(playedGames.empty())
            {
                // no games: only the deviation grows
                player.setNewDeviation(std::sqrt(phi * phi + sigma * sigma));
                continue;
            }
            // steps 3 and 4: estimated variance v and improvement delta
            double v = 0;
            double delta = 0;
            for(const auto &game : playedGames)
            {
                v += game.g * game.g * game.E * (1 - game.E);
                delta += game.g * (game.s - game.E);
            }
            v = 1 / v;
            delta = v * delta;
            // step 5: new volatility by the Illinois algorithm
            const double a = std::log(sigma * sigma);
            double A = a;
            double B = 0;
            if(delta * delta > phi * phi + v)
            {
                B = std::log(delta * delta - phi * phi - v);
            }
            else
            {
                double k = 1;
                while(f(a - k * m_Tau, delta, phi, v, a) < 0)
                {
                    k++;
                }
                B = a - k * m_Tau;
            }
            double fA = f(A, delta, phi, v, a);
            double fB = f(B, delta, phi, v, a);
            while(std::abs(B - A) > config::CONVERGENCE_TOLERANCE)
            {
                const double C = A + (A - B) * fA / (fB - fA);
                const double fC = f(C, delta, phi, v, a);
                if(fC * fB <= 0)
                {
                    A = B;
                    fA = fB;
                }
                else
                {
                    fA = fA / 2;
                }
                B = C;
                fB = fC;
            }
            const double newSigma = std::exp(A / 2);
            // steps 6 and 7: new deviation and rating
            const double phiStarSquare = phi * phi + newSigma * newSigma;
            const double newPhi = 1 / std::sqrt(1 / phiStarSquare + 1 / v);
            const double newMu = player.getRating() + newPhi * newPhi * delta / v;
            player.setNewRating(newMu);
            player.setNewDeviation(newPhi);
            player.setNewVolatility(newSigma);
        }
        if(!std::ranges::all_of(m_Players, [](const auto &entry) { return entry.second.hasFiniteNewValues(); }))
        {
            // leave no stale new values behind for the next computation
            for(auto &[playerID, player] : m_Players)
            {
                player.discardNewValues();
            }
            throw GlickoException{"Rating computation did not yield finite values; ratings are unchanged."};
        }
        for(auto &[playerID, player] : m_Players)
        {
            player.adoptNewValues();
        }
        m_Games.clear();
    }

private:
    /// Map of all players, by ID.
    using PlayerMap = std::map<IDTYPE, Player>;

    PlayerMap           m_Players;              ///< The players.
    std::vector<Game>   m_Games;                ///< The games of the current rating period.
    double              m_DefaultVolatility;    ///< Rating volatility of players created without own values.
    double              m_Tau;                  ///< System constant tau.

    /**
     * @brief Find a player.
     *
     * @param[in]   playerID    ID of the player.
     * @return                  Iterator to the player.
     * @throws glicko::GlickoException if no player with this ID exists.
     */
    [[nodiscard]] typename PlayerMap::const_iterator findPlayer(const IDTYPE &playerID) const
    {
        auto it = m_Players.find(playerID);
        if(it == m_Players.end())
        {
            throw GlickoException{"Player with this ID does not exist."};
        }
        return it;
    }

    /**
     * @brief Get the score of a game for one player.
     *
     * @param[in]   result      Game result.
     * @param[in]   isPlayer1   Whether the player was player 1 (or in team 1) of the game.
     * @return                  config::SCORE_WIN, config::SCORE_DRAW or config::SCORE_LOSS.
     */
    [[nodiscard]] static double score(GameResult result, bool isPlayer1)
    {
        if(result == GameResult::Draw)
        {
            return config::SCORE_DRAW;
        }
        const bool player1Won = (result == GameResult::Player1);
        return (player1Won == isPlayer1) ? config::SCORE_WIN : config::SCORE_LOSS;
    }

    /**
     * @brief Compute the strength of a team.
     *
     * Players that do not exist (any more) are left out.
     * @param[in]   team    IDs of the players.
     * @return              Values of the team; size 0 if none of the players exists.
     */
    [[nodiscard]] TeamHelper createTeamHelper(const Team &team) const
    {
        TeamHelper result;
        for(const IDTYPE &playerID : team)
        {
            const auto it = m_Players.find(playerID);
            if(it != m_Players.end())
            {
                const double phi = it->second.getDeviation();
                result.rating += it->second.getRating();
                result.variance += phi * phi;
                ++result.size;
            }
        }
        if(result.size > 0)
        {
            result.rating /= result.size;
            result.variance /= static_cast<double>(result.size) * result.size;
        }
        return result;
    }

    /**
     * @brief Collect the games of one player for the update step.
     *
     * In a team game the player only knows the own share of the team rating;
     * the deviations of the team mates add to those of the opponents. Games
     * without any existing opponent are skipped.
     * @param[in]   playerID        ID of the player; the player must exist.
     * @param[in]   playerDeviation Current rating deviation of the player (Glicko-2 scale).
     * @return                      One entry per game of the player in the current rating period.
     */
    [[nodiscard]] std::vector<GameHelper> createGameHelperList(const IDTYPE &playerID, double playerDeviation) const
    {
        std::vector<GameHelper> result;
        for(const auto &game : m_Games)
        {
            const bool isPlayer1 = std::ranges::contains(game.getTeam1(), playerID);
            if(!isPlayer1 && !std::ranges::contains(game.getTeam2(), playerID))
            {
                continue;
            }
            const TeamHelper opponents = createTeamHelper(isPlayer1 ? game.getTeam2() : game.getTeam1());
            if(opponents.size == 0)
            {
                continue;
            }
            const TeamHelper ownTeam = createTeamHelper(isPlayer1 ? game.getTeam1() : game.getTeam2());
            const double share = 1.0 / ownTeam.size;
            const double matesVariance = ownTeam.variance - share * share * playerDeviation * playerDeviation;
            // step 3: g(phi_j) and E(mu, mu_j, phi_j)
            const double variance = opponents.variance + matesVariance;
            const double g = 1 / std::sqrt(1 + 3 * variance / (std::numbers::pi * std::numbers::pi));
            const double E = 1 / (1 + std::exp(-g * (ownTeam.rating - opponents.rating)));
            result.push_back({share * g, E, score(game.getResult(), isPlayer1)});
        }
        return result;
    }

    /**
     * @brief Function f(x) of step 5, whose root is the logarithm of the new volatility squared.
     *
     * @param[in]   x       Argument, ln(sigma'^2) candidate.
     * @param[in]   delta   Estimated improvement delta.
     * @param[in]   phi     Current rating deviation of the player.
     * @param[in]   v       Estimated variance v.
     * @param[in]   a       ln(sigma^2) of the current volatility.
     * @return              f(x).
     */
    [[nodiscard]] double f(double x, double delta, double phi, double v, double a) const
    {
        const double ex = std::exp(x);
        const double denominator = phi * phi + v + ex;
        return ex * (delta * delta - phi * phi - v - ex) / (2 * denominator * denominator) - (x - a) / (m_Tau * m_Tau);
    }
};

} // namespace glicko

#endif // GLICKO_GLICKO_H
