// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_LIFTED_SUCCESSOR_GENERATOR_HPP_
#define TYR_PLANNING_SUCCESSORS_LIFTED_SUCCESSOR_GENERATOR_HPP_

#include "tyr/planning/successors/successor_buffers.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_builder.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/symbolic_cases.hpp"
#include "tyr/planning/successors/schedule_recorder.hpp"
#include "tyr/planning/successors/schedule_program.hpp"
#include "tyr/planning/successors/z3_solver.hpp"
#include "tyr/planning/successors/transition_label.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <type_traits>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/slots/slots.hpp>
#include <urd/store.hpp>
#include <vector>

namespace tyr::planning
{

class ApplicableActionProgram;

template<>
class SuccessorGenerator<LiftedTag>
{
private:
    struct Impl;
    using Source = NodeBuilderView<LiftedTag>;
    using Builder = urd::builder<State<LiftedTag>, StateRepository<LiftedTag>>;
    using BindingData = urd::builder<ygg::Row<formalism::ActionVariant<LiftedTag>>, formalism::Repository>;

    explicit SuccessorGenerator(std::unique_ptr<Impl> impl) noexcept;
    explicit SuccessorGenerator(TaskPtr<LiftedTag> task, ygg::ExecutionContextPtr execution_context);

public:
    /// A generator of `task`'s successors, shared (an environment and a search keep it alive).
    [[nodiscard]] static SuccessorGeneratorPtr<LiftedTag> create(TaskPtr<LiftedTag> task, ygg::ExecutionContextPtr execution_context);
    ~SuccessorGenerator();

    SuccessorGenerator(const SuccessorGenerator&) = delete;
    SuccessorGenerator& operator=(const SuccessorGenerator&) = delete;
    SuccessorGenerator(SuccessorGenerator&&) = delete;
    SuccessorGenerator& operator=(SuccessorGenerator&&) = delete;

    /// Checks full applicability without interning the offered binding. The borrowed object row must resolve to this task's canonical owners.
    /// Foreign states, schemas or objects and wrong arity throw invalid_argument. May be called from a binding callback for the
    /// callback's state; for another state it throws logic_error.
    /// Ground tuples absent from the compiled action set are INAPPLICABLE; lifted domain failures are OUTSIDE_PARAMETER_DOMAIN.
    /// Accepts repository-backed and data-backed action bindings without publishing them.
    template<formalism::ActionRowViewConcept Binding>
    ActionBindingStatus check_action_binding(const Source& node, Binding binding);

    /// Validates a borrowed binding's schema, object ownership and arity (invalid_argument otherwise), without checking
    /// applicability: what interning it takes (insert of a transition, tyr/planning/successors/transition_label.hpp).
    void validate_action_binding(ActionBindingView<LiftedTag> binding);

    // The generator never interns: it enumerates applicable bindings borrowed, and writes successors into builders,
    // neither closed under the axioms nor registered (the environments generate; StateRepository::insert stores).

    formalism::ActionVariantView<GroundTag> ground_action(formalism::ActionRowView binding);

    /// Calls `callback` with each applicable binding `filter` reports (ActionBindingFilter), borrowed: a lifted binding and
    /// its object row are valid only during the callback (a ground one is its ground action's row). Callbacks return true to
    /// continue, false to stop; the result is true iff enumeration was exhausted. Enumeration must not reenter this
    /// generator's enumeration: they share scratch storage, and reentering throws logic_error. Checking, validating,
    /// interning and generating a successor of the borrowed binding (for the callback's state) are supported inside.
    bool for_each_applicable_action_binding(const Source& node,
                                            const ActionBindingFilter<LiftedTag>& filter,
                                            const std::function<bool(ActionBindingView<LiftedTag>)>& callback);

    /// Writes into `out` the deterministic successor of `node` by applying or starting `binding` (an interned or a borrowed
    /// row of this task: one this generator handed out, or one validate_action_binding accepted): its state, neither
    /// closed under the axioms nor registered, its auxiliary value and its exact changes relative to `node`; whether the
    /// transition can happen (false: `out` holds nothing to read). In a temporal task it is the single outcome of the
    /// happening within the state's temporal network (generate_successor of an environment where nature acts gives the
    /// same). Nodes from it, into builders or registered: tyr/planning/environments/successors/successors.hpp.
    template<formalism::ActionRowViewConcept Binding>
    bool generate_successor(const Source& node, Binding binding, const MonitorProgram<LiftedTag>& monitors, SuccessorBuilder<DeterministicTag, LiftedTag>& out);

    /// The deterministic successor of ending the open durative action at position `open` among the node's (false if its
    /// end condition does not hold, or it cannot be scheduled).
    bool generate_end_successor(const Source& node, std::uint32_t open, const MonitorProgram<LiftedTag>& monitors, SuccessorBuilder<DeterministicTag, LiftedTag>& out);

    /// The deterministic successor of the next timed initial literals (false once all happened, or if they cannot be
    /// scheduled).
    bool generate_timed_literal_successor(const Source& node, const MonitorProgram<LiftedTag>& monitors, SuccessorBuilder<DeterministicTag, LiftedTag>& out);

    // Lookup
    // Successors with outcomes, over happenings: applying an instantaneous action binding, starting a durative one, ending an
    // open one, or the next timed initial literals; their times stay flexible within the state's temporal network; no action
    // is grounded. An action with oneof or probabilistic effects has several outcomes, a deterministic one a distribution of
    // one. Each is written into `out` (its earlier contents go): its label's binding as given (an interned row as its key, a
    // borrowed one copied), its outcome states into state builders of `node`'s repository, neither closed under the axioms
    // nor registered (extend, applicable, insert: tyr/planning/environments/successors/successors.hpp). A transition whose effects conflict in some
    // joint outcome, or whose outcomes all fail, has no distributions (it is not applicable).

    template<NatureEnvironment E, formalism::ActionRowViewConcept Binding>
    void generate_successor(const Source& node, Binding binding, const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<E, LiftedTag>, StateRepository<LiftedTag>>& out);

    /// The successor of ending the open durative action at position `open` among the node's (no distributions if its end
    /// condition does not hold, or it cannot be scheduled).
    template<NatureEnvironment E>
    void generate_end_successor(const Source& node, std::uint32_t open, const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<E, LiftedTag>, StateRepository<LiftedTag>>& out);

    /// The successor of the next timed initial literals (no distributions once all happened, or if they cannot be scheduled).
    template<NatureEnvironment E>
    void generate_timed_literal_successor(const Source& node, const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<E, LiftedTag>, StateRepository<LiftedTag>>& out);

    [[nodiscard]] SuccessorGeneratorPtr<LiftedTag> make_worker(ygg::ExecutionContextPtr execution_context) const;

    // Diagnostics
    void print_summary(size_t verbosity) const;

    // Getters
    [[nodiscard]] const ApplicableActionProgram& action_program() const noexcept;
    [[nodiscard]] const TaskPtr<LiftedTag>& task() const noexcept;

    /// Whether the transition that gave a successor of any environment can happen, its states closed under the axioms
    /// (std::logic_error otherwise, where it tracks that: a deterministic one): in a temporal task, whether every open
    /// durative action's over-all condition holds in its state; where nature acts, an outcome in which one fails is
    /// marked failed and dropped, and whether any is left. Otherwise always (where nature acts: whether it has outcomes).
    template<GeneratedSuccessor<LiftedTag> S>
    [[nodiscard]] bool applicable(S& successor, const MonitorProgram<LiftedTag>& monitors);

    /// Whether every open durative action's over-all condition holds in `state`, which is closed under the axioms: what
    /// applicable checks of a successor's states; true where no action is open.
    [[nodiscard]] bool applicable(const StateBuilderView<LiftedTag>& state, const MonitorProgram<LiftedTag>& monitors);

    /// The solver that checks whether a new state's constraints over durations have a schedule (applicable): its timeout,
    /// and how many checks it ran in how long.
    [[nodiscard]] Z3Solver& solver() noexcept;

    /// Records each happening it generates into `recorder` from now on (none: nothing recorded): a plan's replay, to
    /// schedule it (schedule_plan).
    void set_schedule_recorder(ScheduleRecorder* recorder) noexcept;

    /// The case the transitions it generates from now on take (SymbolicCases: the side each condition over a value
    /// that depends on a duration not fixed yet takes, in order; their labels' branch), none holding at first.
    void set_case(std::span<const std::uint8_t> sides);

    /// How many conditions the last transition it generated decided (its case's bits it read): its cases are those whose
    /// bits past these are 0.
    [[nodiscard]] std::size_t case_decisions() const noexcept;


    /// The pool an enumeration of a transition's cases draws its buffers from (for_each_successor): the label's branch
    /// first, then the cases left to try.
    [[nodiscard]] urd::Store<urd::slots<std::vector<std::vector<std::uint8_t>>>>& case_buffers() noexcept;

    /// The buffers its worker draws while it writes successors (a successor's changes, a binding's objects).
    [[nodiscard]] SuccessorBuffers& buffers() noexcept;

private:
    std::unique_ptr<Impl> m_impl;
    urd::Store<urd::slots<std::vector<std::vector<std::uint8_t>>>> m_case_buffers;
};

}

#endif
