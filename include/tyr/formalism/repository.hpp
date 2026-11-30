// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_REPOSITORY_HPP_
#define TYR_FORMALISM_REPOSITORY_HPP_

#include "tyr/formalism/atom_builder.hpp"
#include "tyr/formalism/atom_data.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_builder.hpp"
#include "tyr/formalism/binary_operator_data.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_builder.hpp"
#include "tyr/formalism/conjunctive_condition_data.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/program_builder.hpp"
#include "tyr/formalism/datalog/program_data.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_builder.hpp"
#include "tyr/formalism/datalog/rule_body_data.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_builder.hpp"
#include "tyr/formalism/datalog/rule_data.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_builder.hpp"
#include "tyr/formalism/function_data.hpp"
#include "tyr/formalism/function_term_builder.hpp"
#include "tyr/formalism/function_term_data.hpp"
#include "tyr/formalism/function_term_value_builder.hpp"
#include "tyr/formalism/function_term_value_data.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_builder.hpp"
#include "tyr/formalism/literal_data.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_builder.hpp"
#include "tyr/formalism/multi_operator_data.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_builder.hpp"
#include "tyr/formalism/numeric_effect_data.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_builder.hpp"
#include "tyr/formalism/object_data.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/parameters_builder.hpp"
#include "tyr/formalism/planning/action_builder.hpp"
#include "tyr/formalism/planning/action_variant_builder.hpp"
#include "tyr/formalism/planning/action_data.hpp"
#include "tyr/formalism/planning/action_variant_data.hpp"
#include "tyr/formalism/planning/action_variant_builder.hpp"
#include "tyr/formalism/planning/action_variant_data.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_builder.hpp"
#include "tyr/formalism/planning/axiom_data.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/binary_constraint_builder.hpp"
#include "tyr/formalism/planning/binary_constraint_data.hpp"
#include "tyr/formalism/planning/binary_constraint_view.hpp"
#include "tyr/formalism/planning/bounded_binary_constraint_builder.hpp"
#include "tyr/formalism/planning/bounded_binary_constraint_data.hpp"
#include "tyr/formalism/planning/bounded_binary_constraint_view.hpp"
#include "tyr/formalism/planning/bounded_constraint_builder.hpp"
#include "tyr/formalism/planning/bounded_constraint_data.hpp"
#include "tyr/formalism/planning/bounded_constraint_view.hpp"
#include "tyr/formalism/planning/one_of_effect_builder.hpp"
#include "tyr/formalism/planning/probabilistic_effect_builder.hpp"
#include "tyr/formalism/planning/one_of_effect_data.hpp"
#include "tyr/formalism/planning/probabilistic_effect_data.hpp"
#include "tyr/formalism/planning/one_of_effect_view.hpp"
#include "tyr/formalism/planning/probabilistic_effect_view.hpp"
#include "tyr/formalism/planning/conditional_effect_builder.hpp"
#include "tyr/formalism/planning/conditional_effect_data.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_builder.hpp"
#include "tyr/formalism/planning/conjunctive_effect_data.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_builder.hpp"
#include "tyr/formalism/planning/domain_data.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/fdr_fact_builder.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_builder.hpp"
#include "tyr/formalism/planning/fdr_variable_data.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/initial_outcome_builder.hpp"
#include "tyr/formalism/planning/initial_outcome_data.hpp"
#include "tyr/formalism/planning/initial_outcome_view.hpp"
#include "tyr/formalism/planning/interval_binary_constraint_builder.hpp"
#include "tyr/formalism/planning/interval_binary_constraint_data.hpp"
#include "tyr/formalism/planning/interval_binary_constraint_view.hpp"
#include "tyr/formalism/planning/interval_constraint_builder.hpp"
#include "tyr/formalism/planning/interval_constraint_data.hpp"
#include "tyr/formalism/planning/interval_constraint_view.hpp"
#include "tyr/formalism/planning/invariant_builder.hpp"
#include "tyr/formalism/planning/invariant_data.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_builder.hpp"
#include "tyr/formalism/planning/metric_data.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/multi_constraint_builder.hpp"
#include "tyr/formalism/planning/multi_constraint_data.hpp"
#include "tyr/formalism/planning/multi_constraint_view.hpp"
#include "tyr/formalism/planning/outcome_builder.hpp"
#include "tyr/formalism/planning/outcome_data.hpp"
#include "tyr/formalism/planning/outcome_view.hpp"
#include "tyr/formalism/planning/preference_constraint_builder.hpp"
#include "tyr/formalism/planning/preference_constraint_data.hpp"
#include "tyr/formalism/planning/preference_constraint_view.hpp"
#include "tyr/formalism/planning/quantified_constraint_builder.hpp"
#include "tyr/formalism/planning/quantified_constraint_data.hpp"
#include "tyr/formalism/planning/quantified_constraint_view.hpp"
#include "tyr/formalism/planning/state_constraint_builder.hpp"
#include "tyr/formalism/planning/state_constraint_data.hpp"
#include "tyr/formalism/planning/state_constraint_view.hpp"
#include "tyr/formalism/planning/task_builder.hpp"
#include "tyr/formalism/planning/task_data.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/planning/durative_action_builder.hpp"
#include "tyr/formalism/planning/durative_action_data.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/timed_literal_builder.hpp"
#include "tyr/formalism/planning/timed_literal_data.hpp"
#include "tyr/formalism/planning/timed_literal_view.hpp"
#include "tyr/formalism/planning/unary_constraint_builder.hpp"
#include "tyr/formalism/planning/unary_constraint_data.hpp"
#include "tyr/formalism/planning/unary_constraint_view.hpp"
#include "tyr/formalism/predicate_builder.hpp"
#include "tyr/formalism/predicate_data.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/preference_builder.hpp"
#include "tyr/formalism/preference_data.hpp"
#include "tyr/formalism/preference_view.hpp"
#include "tyr/formalism/unary_operator_builder.hpp"
#include "tyr/formalism/unary_operator_data.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_builder.hpp"
#include "tyr/formalism/variable_data.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <cassert>
#include <optional>
#include <tuple>
#include <type_traits>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/formalism/builder.hpp>
#include <yggdrasil/formalism/relation_repository.hpp>
#include <yggdrasil/formalism/repository.hpp>
#include <yggdrasil/formalism/repository_instantiations.hpp>
#include <yggdrasil/formalism/row_builder.hpp>
#include <yggdrasil/formalism/row_data.hpp>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/formalism/symbol_repository.hpp>

namespace tyr::formalism
{

using ygg::formalism::checkout;

}

// Its reads, finds and inserts instantiated once, in src/formalism/repository*.cpp (brokkr's include rule I7): a file
// that reads records through the repository completes none of its stores. Its builder's members need no declaration
// here: their definitions (yggdrasil/formalism/builder_impl.hpp) are seen only by the sources that instantiate them.
YGG_FORMALISM_REPOSITORY(extern, tyr::formalism::Repository, 126, 10)

#endif
