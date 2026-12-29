// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STATE_VIEW_CONCEPTS_HPP_
#define TYR_PLANNING_STATES_STATE_VIEW_CONCEPTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/fdr_value.hpp"
#include "tyr/planning/declarations.hpp"

#include <concepts>
#include <ranges>
#include <type_traits>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers_decl.hpp>
#include <urd/elements/index.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{
/**
 * IterableStateConcept
 */

template<class R, class Tag>
concept AtomRangeConcept =
    std::ranges::input_range<R> && std::same_as<std::remove_cvref_t<std::ranges::range_value_t<R>>, urd::index<formalism::Atom<GroundTag, Tag>>>;

template<class R, class Tag>
concept FactRangeConcept = std::ranges::input_range<R> && std::same_as<std::remove_cvref_t<std::ranges::range_value_t<R>>, urd::data<formalism::FDRFact<Tag>>>;

template<class R, class Tag>
concept FunctionTermValueRangeConcept =
    std::ranges::input_range<R>
    && std::same_as<std::remove_cvref_t<std::ranges::range_value_t<R>>, std::pair<urd::index<formalism::FunctionTerm<GroundTag, Tag>>, ygg::float_t>>;

template<typename T>
concept IterableStateConcept = requires(const std::remove_cvref_t<T>& cs) {
    { cs.atom_indices(formalism::StaticTag {}) } -> AtomRangeConcept<formalism::StaticTag>;
    { cs.fluent_fact_index_values() } -> FactRangeConcept<formalism::FluentTag>;
    { cs.atom_indices(formalism::FluentTag {}) } -> AtomRangeConcept<formalism::FluentTag>;
    { cs.fterm_index_values(formalism::StaticTag {}) } -> FunctionTermValueRangeConcept<formalism::StaticTag>;
    { cs.fterm_index_values(formalism::FluentTag {}) } -> FunctionTermValueRangeConcept<formalism::FluentTag>;
};

/**
 * IterableViewStateConcept
 */

template<class R, class Tag>
concept AtomViewRangeConcept =
    std::ranges::input_range<R> && std::same_as<std::remove_cvref_t<std::ranges::range_value_t<R>>, formalism::AtomView<GroundTag, Tag>>;

/// Views of facts, however they hold them (a state's facts are computed on the fly: each view owns its fact).
template<class R, class Tag>
concept FactViewRangeConcept =
    std::ranges::input_range<R> && std::same_as<typename std::remove_cvref_t<std::ranges::range_value_t<R>>::value_type, formalism::FDRFact<Tag>>;

template<class R, class Tag>
concept FunctionTermViewValueRangeConcept =
    std::ranges::input_range<R> && std::same_as<std::remove_cvref_t<std::ranges::range_value_t<R>>, formalism::FunctionTermViewValuePair<GroundTag, Tag>>;

template<typename T>
concept IterableViewStateConcept = requires(const std::remove_cvref_t<T>& cs) {
    { cs.atoms(formalism::StaticTag {}) } -> AtomViewRangeConcept<formalism::StaticTag>;
    { cs.fluent_facts() } -> FactViewRangeConcept<formalism::FluentTag>;
    { cs.atoms(formalism::FluentTag {}) } -> AtomViewRangeConcept<formalism::FluentTag>;
    { cs.fterm_values(formalism::StaticTag {}) } -> FunctionTermViewValueRangeConcept<formalism::StaticTag>;
    { cs.fterm_values(formalism::FluentTag {}) } -> FunctionTermViewValueRangeConcept<formalism::FluentTag>;
};

/// The contents a state and an extended one share, and their task's context. It asks only for members whose types are written out: the range
/// accessors' types are deduced, and asking for them would compile their bodies (and the repository's reads) in every
/// source that names a Node. The state views have them (IterableStateConcept, IterableViewStateConcept), asserted where
/// they are defined (src/planning/states/state.cpp).
template<typename T, typename Kind>
concept StateReadsConcept = TaskKind<Kind>
                            && requires(const std::remove_cvref_t<T>& state,
                                        urd::index<formalism::FDRVariable<formalism::FluentTag>> variable,
                                        urd::index<formalism::FunctionTerm<GroundTag, formalism::StaticTag>> static_fterm,
                                        urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fluent_fterm,
                                        urd::index<formalism::Atom<GroundTag, formalism::StaticTag>> static_atom,
                                        formalism::FDRVariableView<formalism::FluentTag> variable_view,
                                        formalism::FunctionTermView<GroundTag, formalism::StaticTag> static_fterm_view,
                                        formalism::FunctionTermView<GroundTag, formalism::FluentTag> fluent_fterm_view,
                                        formalism::AtomView<GroundTag, formalism::StaticTag> static_atom_view,
                                        formalism::AtomView<GroundTag, formalism::FluentTag> fluent_atom_view) {
                                   { state.context() } -> std::same_as<const StateRepository<Kind>&>;
                                   { state.value(variable) } -> std::same_as<formalism::FDRValue>;
                                   { state.value(static_fterm) } -> std::same_as<ygg::float_t>;
                                   { state.value(fluent_fterm) } -> std::same_as<ygg::float_t>;
                                   { state.test(static_atom) } -> std::same_as<bool>;
                                   { state.value(variable_view) } -> std::same_as<formalism::FDRValue>;
                                   { state.value(static_fterm_view) } -> std::same_as<ygg::float_t>;
                                   { state.value(fluent_fterm_view) } -> std::same_as<ygg::float_t>;
                                   { state.test(static_atom_view) } -> std::same_as<bool>;
                                   { state.test(fluent_atom_view) } -> std::same_as<bool>;
                               };

/// A state, registered or being built, by value or reference; compared and hashed by its identity (urd::Identifiable).
template<typename T, typename Kind>
concept UnextendedStateViewConcept = StateReadsConcept<T, Kind> && urd::Identifiable<std::remove_cvref_t<T>>;

/// An extended state: a state's contents, and its derived atoms.
template<typename T, typename Kind>
concept ExtendedStateViewConcept = StateReadsConcept<T, Kind>
                                   && requires(const std::remove_cvref_t<T>& state,
                                               urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>> derived_atom,
                                               formalism::AtomView<GroundTag, formalism::DerivedTag> derived_atom_view) {
                                          { state.unextended() } -> std::convertible_to<UnextendedStateBuilderView<Kind>>;
                                          { state.test(derived_atom) } -> std::same_as<bool>;
                                          { state.test(derived_atom_view) } -> std::same_as<bool>;
                                      };
}

#endif
