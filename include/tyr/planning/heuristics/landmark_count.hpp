// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_HEURISTICS_LANDMARK_COUNT_HPP_
#define TYR_PLANNING_HEURISTICS_LANDMARK_COUNT_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/heuristics/heuristic.hpp"
#include "tyr/planning/landmarks.hpp"

#include <memory>
#include <optional>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// The number of fact landmarks (compute_fact_landmarks, of the state the search starts in) that a plan still has to make true
/// (Richter & Westphal, JAIR 2010): those that the path to the state has not reached, and those it has reached that do not hold
/// and are needed again, for the goal or directly before a landmark it has not reached.
///
/// It depends on the path (evaluate_from), and inadmissible, since an action can reach several landmarks. A state keeps the
/// first path it was evaluated with. Sequential searches only: it makes no workers.
template<TaskKind Kind>
class LandmarkCountHeuristic : public Heuristic<Kind>
{
public:
    explicit LandmarkCountHeuristic(TaskPtr<Kind> task, bool positive_normal_form = default_positive_normal_form<Kind>);
    /// Finds the landmarks in `program`, which it may share with other heuristics.
    explicit LandmarkCountHeuristic(RPGProgramPtr<Kind> program);

    static LandmarkCountHeuristicPtr<Kind> create(TaskPtr<Kind> task, bool positive_normal_form = default_positive_normal_form<Kind>);
    static LandmarkCountHeuristicPtr<Kind> create(RPGProgramPtr<Kind> program);

    [[nodiscard]] const Task<Kind>* task() const noexcept override;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal) override;

    /// Of `state` (a registered one) as the start of a path: it computes the landmarks from there and forgets all paths.
    ygg::float_t evaluate(const StateBuilderView<Kind>& state) override;

    ygg::float_t evaluate_from(const StateView<Kind>& parent, const StateBuilderView<Kind>& state) override;

    [[nodiscard]] HeuristicPtr<Kind> make_worker() const override;

private:
    using Landmarks = urd::Set<ygg::uint_t, urd::dense>;

    ygg::float_t count(const StateBuilderView<Kind>& state, Landmarks reached);

    RPGProgramPtr<Kind> m_program;
    std::optional<formalism::ConjunctiveConditionView<GroundTag>> m_goal;  ///< set_goal's; none: the task's.
    FactLandmarkGraph m_graph;
    Landmarks m_goal_landmarks;
    urd::Map<urd::index<State<Kind>>, Landmarks> m_reached;
};

}

#endif
