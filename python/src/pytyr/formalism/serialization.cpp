// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "module.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/planning/planning_domain.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/python/serialization.hpp>

namespace tyr::formalism
{
void bind_serialization()
{
    using IndexViews = ygg::python::index_views<Repository, SymbolRepositoryTypes>;
    using RowViews = ygg::python::row_views<Repository, RelationRepositoryTypes>;
    // Terms and function expressions are not among them: std::variants (of views and values), serialized where their
    // holders hold them.
    // A label's binding being built (a transition's: built where its record is, in this repository).
    using Others = boost::mp11::mp_list<urd::borrowed_view<ygg::Row<ActionVariant<LiftedTag>>, Repository, urd::builder<ygg::Row<ActionVariant<LiftedTag>>, Repository>>,
                                        FDRFactView<FluentTag>,
                                        PlanningDomain,
                                        PlanningTask<LiftedTag>,
                                        PlanningTask<GroundTag>,
                                        BooleanOperatorKind,
                                        ArithmeticOperatorKind,
                                        NumericEffectOperatorKind,
                                        OptimizationDirection,
                                        RequirementKind>;
    ygg::python::bind_serialization(boost::mp11::mp_append<IndexViews, RowViews, Others> {});
}
}  // namespace tyr::formalism
