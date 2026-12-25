// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_GROUND_RULE_INSTANCE_HPP_
#define TYR_DATALOG_GROUND_RULE_INSTANCE_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/rule_instance.hpp"
#include "tyr/formalism/repository.hpp"

namespace tyr::datalog
{

template<>
class RuleInstance<GroundTag>
{
public:
    explicit RuleInstance(formalism::RuleView<GroundTag> rule) : m_rule(rule) {}

    [[nodiscard]] formalism::RuleView<GroundTag> rule() const noexcept { return m_rule; }

    [[nodiscard]] auto body() const noexcept { return m_rule.body(); }

    template<formalism::FactKind F>
    [[nodiscard]] auto heads(F /*kind*/) const noexcept
    { return m_rule.heads(F {}); }

    template<formalism::FactKind F>
    [[nodiscard]] auto resolve(formalism::AtomView<GroundTag, F> atom) const noexcept
    { return atom.row(); }

    [[nodiscard]] auto resolve(formalism::FunctionTermView<GroundTag, formalism::StaticTag> term) const noexcept { return term; }

    [[nodiscard]] auto resolve(formalism::BooleanOperatorView<GroundTag> constraint) const noexcept { return constraint; }

    /// A ground rule is its own instance: its index keys witnesses and rule costs.
    [[nodiscard]] RuleKey<GroundTag> witness_key() const noexcept { return m_rule.index(); }

    [[nodiscard]] RuleKey<GroundTag> cost_key() const noexcept { return witness_key(); }

private:
    formalism::RuleView<GroundTag> m_rule;
};

}

#endif
