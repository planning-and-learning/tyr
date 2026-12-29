// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SUCCESSOR_GENERATOR_HPP_
#define TYR_PLANNING_SUCCESSORS_SUCCESSOR_GENERATOR_HPP_

#include "tyr/datalog/statistics/program.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_builder.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"
#include "tyr/planning/successors/schedule_recorder.hpp"
#include "tyr/planning/successors/successor_buffers.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <concepts>
#include <cstdint>
#include <fmt/base.h>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <type_traits>
#include <urd/elements/handle_decl.hpp>
#include <urd/repr/slots/slots.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::planning
{

/// `binding` as a row of the task's repository `repository`: a ground one as it is (it names a ground action of the
/// task), a lifted one (borrowed from the successor generator, valid while it lends it) interned through `builder`.
inline formalism::ActionRowView intern(formalism::Repository& /*repository*/, formalism::ActionRowView binding, formalism::Builder& /*builder*/)
{ return binding; }

inline formalism::ActionRowView intern(formalism::Repository& repository, formalism::ActionRowBuilderView binding, formalism::Builder& builder)
{ return repository.insert(binding, builder).first; }

/// What a node's transitions read of it: its state extended (`state`, which the context borrows), and its accumulators.
template<TaskKind Kind>
ExtendedStateContext<Kind> state_context_of(const NodeBuilderView<Kind>& node, const std::type_identity_t<ExtendedStateBuilderView<Kind>>& state)
{ return ExtendedStateContext<Kind>(*node.context().task(), state, node.accumulators()); }

template<TaskKind Kind>
class SuccessorGenerator;

/// The actions of a node's state as a successor generator evaluated them (SuccessorGenerator::applicable_actions): the
/// node, its state extended, the filter it evaluated them with (its action, or all actions), and, in the lifted generator, the facts its
/// applicable-action program derives when they are first enumerated (the applicable bindings), which only this handle
/// reads. The generator's worker holds one evaluation at a time: it is the generator's until the handle goes
/// (a second evaluation while one is held throws std::logic_error). The node and its extended state must
/// outlive it, and not change while it is held.
template<TaskKind Kind>
class ApplicableActions
{
public:
    ApplicableActions(ApplicableActions&& other) noexcept;
    ApplicableActions(const ApplicableActions&) = delete;
    ApplicableActions& operator=(const ApplicableActions&) = delete;
    ApplicableActions& operator=(ApplicableActions&&) = delete;
    ~ApplicableActions();

    [[nodiscard]] const NodeBuilderView<Kind>& node() const noexcept { return m_node; }

    /// The node's state, extended.
    [[nodiscard]] const ExtendedStateBuilderView<Kind>& state() const noexcept { return m_state; }

    [[nodiscard]] const ActionBindingFilter<Kind>& filter() const noexcept { return m_filter; }

private:
    friend class SuccessorGenerator<Kind>;

    using Evaluation = typename SuccessorGenerator<Kind>::Evaluation;

    ApplicableActions(SuccessorGenerator<Kind>& generator,
                      const NodeBuilderView<Kind>& node,
                      const ExtendedStateBuilderView<Kind>& state,
                      ActionBindingFilter<Kind> filter,
                      urd::handle<Evaluation> evaluation) noexcept;

    SuccessorGenerator<Kind>* m_generator;
    NodeBuilderView<Kind> m_node;
    ExtendedStateBuilderView<Kind> m_state;
    ActionBindingFilter<Kind> m_filter;
    /// The generator's evaluation it holds (a slot of its evaluations, given back when it is gone).
    urd::handle<Evaluation> m_evaluation;
};

/// The successor generator of a task of kind Kind: the applicable action bindings of a state, and the successors of
/// applying or starting one, ending an open durative action, or the next timed initial literals. The ground and the
/// lifted generator differ only in how they find applicable bindings and bind effects (their Impl); everything else is
/// one definition (successor_generator_impl.hpp, transitions.hpp).
template<TaskKind Kind>
class SuccessorGenerator
{
private:
    struct Impl;
    /// What applicable_actions computes for a node, held by its ApplicableActions (several may be alive at once).
    struct Evaluation;
    using Source = NodeBuilderView<Kind>;
    using State = ExtendedStateBuilderView<Kind>;
    using Builder = UnextendedStateBuilder<Kind>;

    explicit SuccessorGenerator(std::unique_ptr<Impl> impl) noexcept;
    explicit SuccessorGenerator(TaskPtr<Kind> task);

public:
    /// A generator of `task`'s successors, shared (an environment and a search keep it alive). The ground generator
    /// finds applicable actions without Datalog.
    [[nodiscard]] static SuccessorGeneratorPtr<Kind> create(TaskPtr<Kind> task);
    ~SuccessorGenerator();

    SuccessorGenerator(const SuccessorGenerator&) = delete;
    SuccessorGenerator& operator=(const SuccessorGenerator&) = delete;
    SuccessorGenerator(SuccessorGenerator&&) = delete;
    SuccessorGenerator& operator=(SuccessorGenerator&&) = delete;

    // A node's state is given extended (`state`: AxiomEvaluator::extend): conditions read derived atoms.

    /// Evaluates the actions of `node`'s state that `filter` names (its action, or all; its accept and stop apply when
    /// they are enumerated): what enumerating, checking and applying them read. A foreign state or schema throws
    /// invalid_argument; an evaluation while this generator holds another throws logic_error.
    [[nodiscard]] ApplicableActions<Kind> applicable_actions(const Source& node, const State& state, ActionBindingFilter<Kind> filter = {});

    /// Checks full applicability in the state of `actions` without interning the offered binding. The borrowed object row
    /// must resolve to this task's canonical owners. Foreign schemas or objects, wrong arity, a schema `actions` were not
    /// evaluated for, and `actions` of another generator throw invalid_argument. Ground tuples absent from the compiled
    /// action set are INAPPLICABLE; lifted domain failures are OUTSIDE_PARAMETER_DOMAIN. Accepts repository-backed and
    /// data-backed action bindings without publishing them.
    template<formalism::ActionRowViewConcept Binding>
    ActionBindingStatus check_action_binding(const ApplicableActions<Kind>& actions, Binding binding);

    // The generator never interns: it enumerates applicable bindings borrowed, and writes successors into builders,
    // not registered (the environments generate; StateRepository::insert stores).

    /// Calls `callback` with each binding of `actions` whose action's condition holds and their filter lets through
    /// (whether its effects are valid, neither conflicting nor undefined, is decided once, where its successor is
    /// generated: generate_successor returns false otherwise), borrowed: a lifted binding and its object row are valid only
    /// during the callback (a ground one is its ground action's row). Callbacks return true to continue, false to stop; the
    /// result is true iff enumeration was exhausted. Checking, interning and generating a successor of the borrowed binding
    /// (with `actions`) are supported inside.
    bool for_each_applicable_action_binding(const ApplicableActions<Kind>& actions, const std::function<bool(ActionBindingView<Kind>)>& callback);

    /// Writes into `out`, a successor of `repository` (its parts drawn from that repository's builders, never from the
    /// node's), the deterministic successor of the node of `actions` by applying or starting `binding` (an interned or a
    /// borrowed row of this task, of a schema `actions` were evaluated for): its label, and its state, not
    /// registered, with its exact changes relative to the node's;
    /// whether the transition can happen (false: `out` holds nothing to read). In a temporal task it is the single outcome
    /// of the happening within the state's temporal network (generate_successor of an environment where nature acts gives
    /// the same). Nodes from it, into builders or registered: tyr/planning/environments/successors/successors.hpp.
    template<formalism::ActionRowViewConcept Binding>
    bool generate_successor(const ApplicableActions<Kind>& actions,
                            Binding binding,
                            const StateRepository<Kind>& repository,
                            SuccessorBuilder<DeterministicTag, Kind>& out);

    /// As generate_successor, its happening's temporal network recorded into `recorder` (a plan's schedule: schedule_plan).
    template<formalism::ActionRowViewConcept Binding>
    bool generate_successor(const ApplicableActions<Kind>& actions,
                            Binding binding,
                            const StateRepository<Kind>& repository,
                            SuccessorBuilder<DeterministicTag, Kind>& out,
                            ScheduleRecorder& recorder);

    /// The deterministic successor of ending the open durative action at position `open` among the node's (false if its
    /// end condition does not hold, or it cannot be scheduled).
    bool generate_end_successor(const Source& node,
                                const State& state,
                                std::uint32_t open,
                                const StateRepository<Kind>& repository,
                                SuccessorBuilder<DeterministicTag, Kind>& out);

    /// As generate_end_successor, recorded into `recorder`.
    bool generate_end_successor(const Source& node,
                                const State& state,
                                std::uint32_t open,
                                const StateRepository<Kind>& repository,
                                SuccessorBuilder<DeterministicTag, Kind>& out,
                                ScheduleRecorder& recorder);

    /// The deterministic successor of the next timed initial literals (false once all happened, or if they cannot be
    /// scheduled).
    bool generate_timed_literal_successor(const Source& node,
                                          const State& state,
                                          const StateRepository<Kind>& repository,
                                          SuccessorBuilder<DeterministicTag, Kind>& out);

    /// As generate_timed_literal_successor, recorded into `recorder`.
    bool generate_timed_literal_successor(const Source& node,
                                          const State& state,
                                          const StateRepository<Kind>& repository,
                                          SuccessorBuilder<DeterministicTag, Kind>& out,
                                          ScheduleRecorder& recorder);

    /// The deterministic successor of the task's initial outcomes from `node`, the initial node (one outcome: a task with
    /// probabilistic initial effects is not deterministic, std::logic_error).
    bool generate_initial_successor(const Source& node, const StateRepository<Kind>& repository, SuccessorBuilder<DeterministicTag, Kind>& out);

    // Successors with outcomes, over happenings: applying an instantaneous action binding, starting a durative one, ending
    // an open one, or the next timed initial literals; their times stay flexible within the state's temporal network. An
    // action with oneof or probabilistic effects has several outcomes, a deterministic one a distribution of one. Each is
    // written into `out`, a successor of `repository` (its earlier contents go; its parts drawn from that repository's
    // builders, never from the node's): its label's binding as given (an interned row as its key, a borrowed one copied),
    // its outcome states into state builders of `repository`, not registered (find, applicable,
    // insert: tyr/planning/environments/successors/successors.hpp). A transition whose
    // effects conflict in some joint outcome, or whose outcomes all fail, has no distributions (it is not applicable).

    template<NatureEnvironment E, formalism::ActionRowViewConcept Binding>
    void generate_successor(const ApplicableActions<Kind>& actions, Binding binding, const StateRepository<Kind>& repository, SuccessorBuilder<E, Kind>& out);

    /// The successor of ending the open durative action at position `open` among the node's (no distributions if its end
    /// condition does not hold, or it cannot be scheduled).
    template<NatureEnvironment E>
    void
    generate_end_successor(const Source& node, const State& state, std::uint32_t open, const StateRepository<Kind>& repository, SuccessorBuilder<E, Kind>& out);

    /// The successor of the next timed initial literals (no distributions once all happened, or if they cannot be
    /// scheduled).
    template<NatureEnvironment E>
    void generate_timed_literal_successor(const Source& node, const State& state, const StateRepository<Kind>& repository, SuccessorBuilder<E, Kind>& out);

    /// The successor of the task's initial outcomes from `node`, the initial node (PPDDL's probabilistic initial effects:
    /// an outcome per joint pick of the effects' outcomes, its probability their product). Not checked here that `node` is
    /// the initial node (that needs the axiom evaluator): the environment's successor checks it.
    template<NatureEnvironment E>
    void generate_initial_successor(const Source& node, const StateRepository<Kind>& repository, SuccessorBuilder<E, Kind>& out);

    [[nodiscard]] SuccessorGeneratorPtr<Kind> make_worker() const;

    /// The statistics of the Datalog program it finds the applicable actions by (a lifted one's; a ground one keeps none).
    [[nodiscard]] std::optional<datalog::ProgramSummary> statistics() const;
    /// Adds the statistics of `worker`, made by make_worker of this generator, to its statistics.
    void absorb_statistics(const SuccessorGenerator& worker);

    [[nodiscard]] const TaskPtr<Kind>& task() const noexcept;

    /// Whether the transition that gave a successor of any environment can happen, its states read through `repository` and
    /// extended by `axiom_evaluator`: in a temporal task, whether every open durative action's over-all condition
    /// holds in its state; where nature acts, an outcome in which one fails is marked failed and dropped, and whether any
    /// is left. Otherwise always (where nature acts: whether it has outcomes).
    template<GeneratedSuccessor<Kind> S>
    [[nodiscard]] bool applicable(S& successor, const StateRepository<Kind>& repository, AxiomEvaluator<Kind>& axiom_evaluator);

    /// Whether every open durative action's over-all condition holds in `state`: what applicable
    /// checks of a successor's states; true where no action is open.
    [[nodiscard]] bool applicable(const SharedUnextendedStateBuilderView<Kind>& state, AxiomEvaluator<Kind>& axiom_evaluator);

private:
    friend class ApplicableActions<Kind>;

    /// The node of `actions` after checking they are this generator's and cover `binding`'s schema (invalid_argument).
    template<formalism::ActionRowViewConcept Binding>
    const Source& node_of(const ApplicableActions<Kind>& actions, Binding binding) const;

    /// node_of, with `actions`' evaluation the one transitions read.
    template<formalism::ActionRowViewConcept Binding>
    const Source& select(const ApplicableActions<Kind>& actions, Binding binding);

    /// The deterministic transitions, recording into `recording` (a ScheduleRecorder, or nothing).
    template<typename Recording, formalism::ActionRowViewConcept Binding>
    bool write_successor(const ApplicableActions<Kind>& actions,
                         Binding binding,
                         const StateRepository<Kind>& repository,
                         SuccessorBuilder<DeterministicTag, Kind>& out,
                         Recording& recording);

    template<typename Recording>
    bool write_end_successor(const Source& node,
                             const State& state,
                             std::uint32_t open,
                             const StateRepository<Kind>& repository,
                             SuccessorBuilder<DeterministicTag, Kind>& out,
                             Recording& recording);

    template<typename Recording>
    bool write_timed_literal_successor(const Source& node,
                                       const State& state,
                                       const StateRepository<Kind>& repository,
                                       SuccessorBuilder<DeterministicTag, Kind>& out,
                                       Recording& recording);

    std::unique_ptr<Impl> m_impl;
};

}

/// The statistics of its Datalog program.
template<::tyr::TaskKind Kind>
struct fmt::formatter<tyr::planning::SuccessorGenerator<Kind>, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::planning::SuccessorGenerator<Kind>& value, fmt::format_context& ctx) const;
};

#endif
