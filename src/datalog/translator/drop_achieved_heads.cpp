// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/translator/drop_achieved_heads.hpp"

#include "common.hpp"

namespace tyr::datalog
{
using namespace translator;

namespace
{
template<formalism::FactKind F>
bool is_achieved(RuleView rule, formalism::AtomView<LiftedTag, F> head)
{
    return std::ranges::any_of(rule.body().template literals<F>(),
                               [&](const auto literal) { return literal.polarity() && literal.atom().index() == head.index(); });
}
}

RewrittenProgram drop_achieved_heads(formalism::ProgramView<LiftedTag> program, formalism::Repository& repository)
{
    auto factory = RuleFactory(repository);
    return rewrite_rules(program,
                         repository,
                         [&](RuleView rule, auto&) -> std::optional<RuleView>
                         {
                             auto num_heads = size_t { 0 };
                             auto num_achieved = size_t { 0 };
                             formalism::for_each_head(rule,
                                                      [&](const auto head)
                                                      {
                                                          ++num_heads;
                                                          num_achieved += is_achieved(rule, head);
                                                      });
                             if (num_achieved == 0)
                                 return rule;
                             if (num_achieved == num_heads)
                                 return std::nullopt;
                             return factory.create_rule(rule.body(), rule, [&](const auto head) { return !is_achieved(rule, head); });
                         });
}

}
