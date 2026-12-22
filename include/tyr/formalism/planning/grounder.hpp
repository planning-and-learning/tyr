// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_GROUNDER_HPP_
#define TYR_FORMALISM_PLANNING_GROUNDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/grounder.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/interning.hpp"
#include "tyr/formalism/planning/action_effects.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_value.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/planning/grounder_decl.hpp"
#include "tyr/formalism/planning/one_of_effect_view.hpp"
#include "tyr/formalism/planning/outcome_view.hpp"
#include "tyr/formalism/planning/probabilistic_effect_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/compat/function_ref.hpp>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <type_traits>
#include <urd/elements/children.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_view.hpp>

/// `ground` of planning's records: facts and conditions as FDR facts, effects, actions and axioms (the shared records'
/// in formalism/grounder.hpp).
namespace tyr::formalism
{

/**
 * ground
 */

urd::data<FDRFact<FluentTag>> ground(AtomView<LiftedTag, FluentTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr);

urd::data<FDRFact<FluentTag>> ground(LiteralView<LiftedTag, FluentTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr);

std::pair<ConjunctiveConditionView<GroundTag>, bool>
ground(ConjunctiveConditionView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr);

/// An atom's fact, none where the atom is unreachable.
using FactOf = boost::compat::function_ref<std::optional<urd::data<FDRFact<FluentTag>>>(AtomView<LiftedTag, FluentTag>)>;

/// Grounds `element` into `out`, with the facts of its atoms per `fact_of`; false if it adds an unreachable atom: it
/// cannot happen then (deleting one does nothing, so that literal is left out).
bool ground_into(ConjunctiveEffectView<LiftedTag> element,
                 GroundingContext<Builder, Repository>& context,
                 FactOf fact_of,
                 urd::builder<ConjunctiveEffect<GroundTag>, Repository>& out);

std::pair<ConjunctiveEffectView<GroundTag>, bool>
ground(ConjunctiveEffectView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr);

std::pair<ConditionalEffectView<GroundTag>, bool>
ground(ConditionalEffectView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr);

std::pair<ActionRowView, bool> ground(ActionVariantView<LiftedTag> action, GroundingContext<Builder, Repository>& context);

std::pair<AxiomRowView, bool> ground(AxiomView<LiftedTag> axiom, GroundingContext<Builder, Repository>& context);

std::pair<AxiomView<GroundTag>, bool>
ground(AxiomView<LiftedTag> element, GroundingContext<Builder, Repository>& context, GrounderCacheEntry<Axiom<LiftedTag>>& cache, FDRContext& fdr);

/// Grounds `bounds` in the context's binding.
inline void ground_duration_bounds(DurationBoundsView<LiftedTag> bounds,
                                   GroundingContext<Builder, Repository>& context,
                                   urd::builder<DurationBounds<GroundTag>, Repository>& out)
{
    const auto ground_list = [&](auto lifted, auto& ground_list_out)
    {
        for (const auto bound : lifted)
            urd::assign(ground_list_out.emplace_back(), ground(bound, context));
    };
    ground_list(bounds.min(), out.min);
    ground_list(bounds.strict_min(), out.strict_min);
    ground_list(bounds.max(), out.max);
    ground_list(bounds.strict_max(), out.strict_max);
}

}

#endif
