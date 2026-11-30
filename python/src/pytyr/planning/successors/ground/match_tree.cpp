// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "pytyr/planning/successors/ground/match_tree.hpp"

#include "../../ground/module.hpp"
#include "pytyr/formalism/conversions.hpp"
#include "pytyr/module.hpp"

#include <boost/mp11/algorithm.hpp>
#include <tyr/formalism/declarations.hpp>
#include <tyr/formalism/planning/formatter.hpp>
#include <tyr/planning/successors/ground/match_tree/declarations.hpp>
#include <tyr/planning/successors/ground/match_tree/nodes/atom_data.hpp>
#include <tyr/planning/successors/ground/match_tree/nodes/constraint_data.hpp>
#include <tyr/planning/successors/ground/match_tree/nodes/generator_data.hpp>
#include <tyr/planning/successors/ground/match_tree/nodes/negative_fact_data.hpp>
#include <tyr/planning/successors/ground/match_tree/nodes/variable_data.hpp>
#include <tyr/planning/successors/ground/match_tree/repository.hpp>
#include <urd/format.hpp>
#include <urd/python/bindings.hpp>

namespace tyr::planning
{

namespace
{
/// The node records of the match trees over elements Tag (ground actions or axioms).
template<typename Tag>
void bind_match_tree_nodes(nb::module_& m)
{
    boost::mp11::mp_for_each<boost::mp11::mp_transform<boost::mp11::mp_identity, match_tree::NodeTypes<Tag>>>(
        [&]<typename T>(boost::mp11::mp_identity<T> /*kind*/) { urd::python::bind_record<T, match_tree::Repository<Tag>>(m); });
}
}  // namespace

void bind_match_tree(nb::module_& m)
{
    bind_match_tree_nodes<formalism::ActionVariant<GroundTag>>(m);
    bind_match_tree_nodes<formalism::Axiom<GroundTag>>(m);
}

}  // namespace tyr::planning
