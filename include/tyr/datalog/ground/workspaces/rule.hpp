// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_GROUND_WORKSPACES_RULE_HPP_
#define TYR_DATALOG_GROUND_WORKSPACES_RULE_HPP_

#include "tyr/datalog/policies/aggregation.hpp"

#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::datalog
{

struct RuleState
{
    ygg::uint_t unsatisfied_count = 0;
    /// The aggregate (max, sum) of the costs of its fluent conditions committed so far: when the last one is, the cost
    /// the rule fires with, without reading its body.
    Cost support = 0;
    /// The positions of the rule's numeric constraints that hold.
    urd::Store<urd::set<ygg::uint_t>, urd::dense> numeric_constraint_satisfied;
};

/// The states of the ground rules of relation kind R, by rule index (an ygg::Family member).
using RuleStates = urd::Store<urd::sequence<RuleState>>;

}

#endif
