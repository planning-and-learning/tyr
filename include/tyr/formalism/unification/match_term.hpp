// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_UNIFICATION_MATCH_TERM_HPP_
#define TYR_FORMALISM_UNIFICATION_MATCH_TERM_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/unification/match_policy.hpp"
#include "tyr/formalism/unification/match_state.hpp"

#include <urd/elements/index.hpp>

namespace tyr::formalism::unification
{

template<typename Policy = DefaultMatchPolicy>
bool match_term(const Term& pattern, const Term& element, TermMatchState& state, const Policy& policy = {})
{
    return std::visit(
        [&]<typename Lhs>(const Lhs& lhs) -> bool
        {
            return std::visit(
                [&]<typename Rhs>(const Rhs& rhs) -> bool
                {
                    if constexpr (std::is_same_v<Lhs, ParameterPosition>)
                    {
                        if constexpr (std::is_same_v<Rhs, ParameterPosition>)
                        {
                            return policy.match_parameter_parameter(lhs, rhs, state);
                        }
                        else if constexpr (std::is_same_v<Rhs, urd::index<Object>>)
                        {
                            return policy.match_parameter_object(lhs, Term(rhs), state);
                        }
                        else
                        {
                            static_assert(false, "Missing case");
                        }
                    }
                    else if constexpr (std::is_same_v<Lhs, urd::index<Object>>)
                    {
                        if constexpr (std::is_same_v<Rhs, ParameterPosition>)
                        {
                            return policy.match_object_parameter(Term(lhs), rhs, state);
                        }
                        else if constexpr (std::is_same_v<Rhs, urd::index<Object>>)
                        {
                            return lhs == rhs;
                        }
                        else
                        {
                            static_assert(false, "Missing case");
                        }
                    }
                    else
                    {
                        static_assert(false, "Missing case");
                    }
                },
                element);
        },
        pattern);
}

}  // namespace tyr::formalism::unification

#endif