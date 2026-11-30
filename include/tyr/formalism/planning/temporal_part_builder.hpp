// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_TEMPORAL_PART_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_TEMPORAL_PART_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/temporal_part_data.hpp"
#include "tyr/formalism/planning/temporal_part_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// The builder of TemporalPart: its record's members, each in its built form (urd::built_t).
template<::tyr::TaskKind T, typename C>
struct builder<::tyr::formalism::TemporalPart<T>, C>
{
    urd::key<::tyr::formalism::TemporalPart<T>> index;
    urd::built_t<urd::flat_vector<::tyr::formalism::FunctionExpression<T>>, C> min_durations;
    urd::built_t<urd::flat_vector<::tyr::formalism::FunctionExpression<T>>, C> strict_min_durations;
    urd::built_t<urd::flat_vector<::tyr::formalism::FunctionExpression<T>>, C> max_durations;
    urd::built_t<urd::flat_vector<::tyr::formalism::FunctionExpression<T>>, C> strict_max_durations;
    urd::built_t<urd::flat_vector<::tyr::formalism::FunctionExpression<T>>, C> end_min_durations;
    urd::built_t<urd::flat_vector<::tyr::formalism::FunctionExpression<T>>, C> end_strict_min_durations;
    urd::built_t<urd::flat_vector<::tyr::formalism::FunctionExpression<T>>, C> end_max_durations;
    urd::built_t<urd::flat_vector<::tyr::formalism::FunctionExpression<T>>, C> end_strict_max_durations;
    urd::built_t<urd::index<::tyr::formalism::ConjunctiveCondition<T>>, C> over_all;
    urd::built_t<urd::index<::tyr::formalism::ConjunctiveCondition<T>>, C> end_condition;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<T>>>, C> end_effects;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::ChoiceEffect<T>>>, C> end_choices;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<T>>>, C> timed_effects;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::ConjunctiveCondition<T>>>, C> timed_effect_start_conditions;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::ConjunctiveCondition<T>>>, C> timed_effect_over_all_conditions;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"min_durations", &builder::min_durations>,
                           urd::field<"strict_min_durations", &builder::strict_min_durations>,
                           urd::field<"max_durations", &builder::max_durations>,
                           urd::field<"strict_max_durations", &builder::strict_max_durations>,
                           urd::field<"end_min_durations", &builder::end_min_durations>,
                           urd::field<"end_strict_min_durations", &builder::end_strict_min_durations>,
                           urd::field<"end_max_durations", &builder::end_max_durations>,
                           urd::field<"end_strict_max_durations", &builder::end_strict_max_durations>,
                           urd::field<"over_all", &builder::over_all>,
                           urd::field<"end_condition", &builder::end_condition>,
                           urd::field<"end_effects", &builder::end_effects>,
                           urd::field<"end_choices", &builder::end_choices>,
                           urd::field<"timed_effects", &builder::timed_effects>,
                           urd::field<"timed_effect_start_conditions", &builder::timed_effect_start_conditions>,
                           urd::field<"timed_effect_over_all_conditions", &builder::timed_effect_over_all_conditions>> {};
    }
};

}  // namespace urd

#endif
