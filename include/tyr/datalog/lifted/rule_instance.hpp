// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_LIFTED_RULE_INSTANCE_HPP_
#define TYR_DATALOG_LIFTED_RULE_INSTANCE_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/rule_instance.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/grounder.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/grounder.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/repository.hpp"

#include <optional>
#include <utility>

namespace tyr::datalog
{

template<>
class RuleInstance<LiftedTag>
{
public:
    RuleInstance(formalism::RuleView<LiftedTag> rule, formalism::GroundingContext<formalism::Builder, formalism::Repository>& grounder) :
        m_rule(rule),
        m_grounder(&grounder)
    {
    }

    formalism::RuleView<LiftedTag> rule() const noexcept { return m_rule; }

    auto body() const noexcept { return rule().body(); }

    template<formalism::FactKind F>
    auto resolve(formalism::AtomView<LiftedTag, F> atom) const
    { return formalism::ground_binding(atom, *m_grounder).first; }

    auto resolve(formalism::BooleanOperatorView<LiftedTag> constraint) const { return formalism::ground(constraint, *m_grounder).first; }

    auto resolve(formalism::FunctionTermView<LiftedTag, formalism::StaticTag> term) const { return formalism::ground(term, *m_grounder).first; }

    /// The instance's (rule, binding) row keys its witnesses; grounded once, on first use.
    RuleKey<LiftedTag> witness_key() const { return cost_key().index(); }

    /// The row as a view: the credit of its actions reads the row's objects.
    formalism::RuleRowView cost_key() const
    {
        if (!m_witness_key)
            m_witness_key = formalism::ground_binding(rule(), *m_grounder).first;
        return *m_witness_key;
    }

    /// The worker's builder: its scratch records (a cost lookup's, say).
    formalism::Builder& builder() const noexcept { return m_grounder->builder(); }

private:
    formalism::RuleView<LiftedTag> m_rule;
    formalism::GroundingContext<formalism::Builder, formalism::Repository>* m_grounder;
    mutable std::optional<formalism::RuleRowView> m_witness_key;
};

}

#endif
