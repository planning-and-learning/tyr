// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_OUTCOME_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_OUTCOME_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/conditional_effect_builder.hpp"
#include "tyr/formalism/planning/outcome_data.hpp"
#include "tyr/formalism/planning/outcome_view.hpp"

#include <boost/mp11/list.hpp>
#include <urd/elements/pack.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::formalism
{
/// The counterpart, in a builder read through C, of the choices an action, outcome or durative action of environment E
/// holds (Choice<T, E>, choice_of): a child of its oneof (nondeterministic), of its probabilistic effect (probabilistic),
/// or of either (general: urd::child_variant).
template<TaskKind T, NatureEnvironment E, typename C>
struct choice_child_of;

template<TaskKind T, typename C>
struct choice_child_of<T, NondeterministicTag, C>
{
    using type = urd::child<OneOfEffect<T, NondeterministicTag>, C>;
};

template<TaskKind T, typename C>
struct choice_child_of<T, ProbabilisticTag, C>
{
    using type = urd::child<ProbabilisticEffect<T, ProbabilisticTag>, C>;
};

template<TaskKind T, typename C>
struct choice_child_of<T, GeneralTag, C>
{
    using type = urd::child_variant<boost::mp11::mp_list<OneOfEffect<T, GeneralTag>, ProbabilisticEffect<T, GeneralTag>>, C>;
};

template<TaskKind T, NatureEnvironment E, typename C>
using ChoiceChild = typename choice_child_of<T, E, C>::type;
}  // namespace tyr::formalism

namespace urd
{

/// The builder of Outcome: its record's members, each the counterpart of its record's.
template<::tyr::TaskKind T, ::tyr::NatureEnvironment E, typename C>
struct builder<::tyr::formalism::Outcome<T, E>, C>
{
    urd::key<::tyr::formalism::Outcome<T, E>> index;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::ConditionalEffect<T>, C>>> effects;
    urd::Store<urd::sequence<::tyr::formalism::ChoiceChild<T, E, C>>> choices;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"effects", &builder::effects>,
                           urd::field<"choices", &builder::choices>> {};
    }
};
}  // namespace urd

#endif
